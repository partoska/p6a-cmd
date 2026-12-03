/*
 * Command Line Interface for Partoska.com media sharing service.
 * Copyright (C) 2026 Fabrika Charvat s.r.o. All rights reserved.
 * Developed by Partoska Laboratory team, <https://lab.partoska.com>
 *
 * MIT License
 *
 * Permission is hereby granted, free of charge, to any person obtaining a copy
 * of this software and associated documentation files (the "Software"), to
 * deal in the Software without restriction, including without limitation the
 * rights to use, copy, modify, merge, publish, distribute, sublicense, and/or
 * sell copies of the Software, and to permit persons to whom the Software is
 * furnished to do so, subject to the following conditions:
 *
 * The above copyright notice and this permission notice shall be included in
 * all copies or substantial portions of the Software.
 *
 * THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
 * IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
 * FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
 * AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
 * LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING
 * FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS
 * IN THE SOFTWARE.
 *
 * You can contact the author(s) via email at ask <at> partoska.com.
 */

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Includes
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include "diag.h"
#include "ini.h"
#include "log.h"
#include "pktypes.h"
#include "plat.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* The file in the working directory, and its sections. */
#define PKC_DIAG_FILE "diag.ini"
#define PKC_DIAG_INSTALL "install"
#define PKC_DIAG_FAILURE "failure"

/* A UUID as text, with its NUL. */
#define PKC_DIAG_UUID_MAX (37)

/* Values of the command shorter than this stay in a message. */
#define PKC_DIAG_ARG_MIN (3)

/* Most values taken out of a message. */
#define PKC_DIAG_NEEDLE_MAX (32)

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Types
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* A JSON text written as it goes; failed when it no longer fits. */
typedef struct PKCJson
{
  PKChar data[8192];
  PKSize length;
  PKBool first;  /* Nothing in the object yet, so no comma. */
  PKBool failed; /* Did not fit. */
} PKCJson;

/* The last failed command, from diag.ini. */
typedef struct PKCDiagFailure
{
  PKBool known;
  PKChar command[32];
  PKChar status[16];
  PKLong code;
  PKChar message[PK_ERROR_MAX];
  PKTime at;
} PKCDiagFailure;

/* What goes into a report. */
typedef struct PKCDiagReport
{
  PKChar id[PKC_DIAG_UUID_MAX];
  PKChar install[PKC_DIAG_UUID_MAX];
  PKBool account;
  PKChar os[32];
  PKChar release[64];
  PKChar arch[16];
  PKProbe probe;
  PKBool reached;
  PKChar error[PK_ERROR_MAX];
  PKTime now;
  const PKChar *login; /* none, valid, refused, or NULL when unknown. */
  PKCDiagFailure failure;
} PKCDiagReport;

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - JSON
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static PKVoid
pkcJsonRaw (PKCJson *json, const PKChar *text)
{
  PKSize length = pkcStrLen (text);
  if (json->failed || json->length + length >= sizeof (json->data))
    {
      json->failed = PK_TRUE;
      return;
    }

  for (PKSize i = 0; i < length; ++i)
    {
      json->data[json->length++] = text[i];
    }
  json->data[json->length] = '\0';
}

/* Starts a member of an object, or an item when key is NULL. */
static PKVoid
pkcJsonKey (PKCJson *json, const PKChar *key)
{
  if (!json->first)
    {
      pkcJsonRaw (json, ",");
    }
  json->first = PK_FALSE;
  if (key)
    {
      pkcJsonRaw (json, "\"");
      pkcJsonRaw (json, key);
      pkcJsonRaw (json, "\":");
    }
}

static PKVoid
pkcJsonOpen (PKCJson *json, const PKChar *key)
{
  pkcJsonKey (json, key);
  pkcJsonRaw (json, "{");
  json->first = PK_TRUE;
}

static PKVoid
pkcJsonClose (PKCJson *json)
{
  pkcJsonRaw (json, "}");
  json->first = PK_FALSE;
}

/* A string, escaped, or null for NULL. */
static PKVoid
pkcJsonText (PKCJson *json, const PKChar *key, const PKChar *value)
{
  pkcJsonKey (json, key);
  if (!value)
    {
      pkcJsonRaw (json, "null");
      return;
    }

  pkcJsonRaw (json, "\"");
  for (const PKChar *c = value; *c; ++c)
    {
      PKChar escaped[8];
      if (*c == '"' || *c == '\\')
        {
          pkcStrFmt (escaped, sizeof (escaped), "\\%c", *c);
        }
      else if ((PKByte)*c < 0x20)
        {
          pkcStrFmt (escaped, sizeof (escaped), "\\u%04x", (PKInt)(PKByte)*c);
        }
      else
        {
          pkcStrFmt (escaped, sizeof (escaped), "%c", *c);
        }
      pkcJsonRaw (json, escaped);
    }
  pkcJsonRaw (json, "\"");
}

static PKVoid
pkcJsonNum (PKCJson *json, const PKChar *key, PKLong value)
{
  PKChar text[32];
  pkcStrFmt (text, sizeof (text), "%ld", value);
  pkcJsonKey (json, key);
  pkcJsonRaw (json, text);
}

static PKVoid
pkcJsonBool (PKCJson *json, const PKChar *key, PKBool value)
{
  pkcJsonKey (json, key);
  pkcJsonRaw (json, value ? "true" : "false");
}

static PKVoid
pkcJsonNull (PKCJson *json, const PKChar *key)
{
  pkcJsonKey (json, key);
  pkcJsonRaw (json, "null");
}

/* A time as local ISO 8601, or null when unknown. */
static PKVoid
pkcJsonTime (PKCJson *json, const PKChar *key, PKTime time)
{
  PKChar text[40];
  pkcJsonText (json, key,
               time > 0 && pkcTimeFmtIso (text, sizeof (text), time) ? text
                                                                     : NULL);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Private
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static const PKChar *
pkcDiagStatusName (PKStatus status)
{
  static const PKChar *const names[]
      = { "ok", "arg", "mem", "fs", "net", "http", "auth", "data", "stopped" };
  PKSize index = (PKSize)(-(PKInt)status);
  return status <= 0 && index < PK_COUNTOF (names) ? names[index] : "unknown";
}

static PKVoid
pkcDiagPath (const PKClient *client, PKChar *path, PKSize size)
{
  pkcStrFmt (path, size, "%s/%s", pkDir (client), PKC_DIAG_FILE);
}

/* Loads diag.ini, or starts an empty one when it is missing or broken. */
static PKCIni *
pkcDiagLoad (const PKClient *client)
{
  PKChar path[2048];
  pkcDiagPath (client, path, sizeof (path));
  PKCIni *ini = pkcIniInit ();
  if (ini && pkcIsFile (path) && pkcIniLoad (ini, path) != PK_OK)
    {
      pkcIniDestroy (ini);
      ini = pkcIniInit ();
    }

  return ini;
}

static PKBool
pkcDiagSave (const PKClient *client, const PKCIni *ini)
{
  PKChar path[2048];
  pkcDiagPath (client, path, sizeof (path));
  if (pkcIniSave (ini, path) != PK_OK)
    {
      PKC_DEBUG ("Cannot save %s", path);
      return PK_FALSE;
    }

  return PK_TRUE;
}

/* A random UUID (version 4). */
static PKBool
pkcDiagUuid (PKChar id[PKC_DIAG_UUID_MAX])
{
  PKByte b[16];
  if (!pkcRandom (b, sizeof (b)))
    {
      return PK_FALSE;
    }
  b[6] = (PKByte)((b[6] & 0x0F) | 0x40);
  b[8] = (PKByte)((b[8] & 0x3F) | 0x80);

  pkcStrFmt (id, PKC_DIAG_UUID_MAX,
             "%02x%02x%02x%02x-%02x%02x-%02x%02x-%02x%02x-"
             "%02x%02x%02x%02x%02x%02x",
             b[0], b[1], b[2], b[3], b[4], b[5], b[6], b[7], b[8], b[9], b[10],
             b[11], b[12], b[13], b[14], b[15]);
  return PK_TRUE;
}

static PKBool
pkcDiagUuidValid (const PKChar *id)
{
  if (!id || pkcStrLen (id) != PKC_DIAG_UUID_MAX - 1)
    {
      return PK_FALSE;
    }
  for (PKSize i = 0; id[i]; ++i)
    {
      PKBool dash = i == 8 || i == 13 || i == 18 || i == 23;
      PKBool hex
          = (id[i] >= '0' && id[i] <= '9') || (id[i] >= 'a' && id[i] <= 'f');
      if (dash ? id[i] != '-' : !hex)
        {
          return PK_FALSE;
        }
    }

  return PK_TRUE;
}

/* The random id of this installation, made on first use. */
static PKBool
pkcDiagInstall (const PKClient *client, PKCIni *ini,
                PKChar id[PKC_DIAG_UUID_MAX])
{
  const PKChar *known = pkcIniGet (ini, PKC_DIAG_INSTALL, "id");
  if (pkcDiagUuidValid (known))
    {
      pkcStrFmt (id, PKC_DIAG_UUID_MAX, "%s", known);
      return PK_TRUE;
    }

  if (!pkcDiagUuid (id))
    {
      return PK_FALSE;
    }
  // Without diag.ini, every report has an id of its own.
  if (pkcIniSet (ini, PKC_DIAG_INSTALL, "id", id) == PK_OK)
    {
      pkcDiagSave (client, ini);
    }

  return PK_TRUE;
}

static PKLong
pkcDiagNumber (const PKChar *text)
{
  PKLong value = 0;
  PKBool negative = text && *text == '-';
  for (const PKChar *c = text + (negative ? 1 : 0);
       text && *c >= '0' && *c <= '9'; ++c)
    {
      value = value * 10 + (*c - '0');
    }

  return negative ? -value : value;
}

/* Seconds since the epoch as decimal text, in full where time_t has 64
 * bits and long has not. */
static PKVoid
pkcDiagTimeText (PKChar *dst, PKSize size, PKTime time)
{
  PKChar digits[32];
  PKSize count = 0;
  time = time > 0 ? time : 0;
  do
    {
      digits[count++] = (PKChar)('0' + (PKInt)(time % 10));
      time /= 10;
    }
  while (time > 0 && count < sizeof (digits));

  PKSize j = 0;
  while (count > 0 && j + 1 < size)
    {
      dst[j++] = digits[--count];
    }
  dst[j] = '\0';
}

static PKVoid
pkcDiagLoadFailure (const PKCIni *ini, PKCDiagFailure *failure)
{
  const PKChar *command = pkcIniGet (ini, PKC_DIAG_FAILURE, "command");
  const PKChar *status = pkcIniGet (ini, PKC_DIAG_FAILURE, "status");
  const PKChar *message = pkcIniGet (ini, PKC_DIAG_FAILURE, "message");
  const PKChar *at = pkcIniGet (ini, PKC_DIAG_FAILURE, "at");
  if (!command || !status)
    {
      return;
    }

  failure->known = PK_TRUE;
  pkcStrFmt (failure->command, sizeof (failure->command), "%s", command);
  pkcStrFmt (failure->status, sizeof (failure->status), "%s", status);
  pkcStrFmt (failure->message, sizeof (failure->message), "%s",
             message ? message : "");
  failure->code = pkcDiagNumber (pkcIniGet (ini, PKC_DIAG_FAILURE, "code"));
  // Seconds since the epoch; 64 bits where time_t has them.
  PKTime time = 0;
  for (const PKChar *c = at; c && *c >= '0' && *c <= '9'; ++c)
    {
      time = time * 10 + (*c - '0');
    }
  failure->at = time;
}

/* Copies src to dst, each needle replaced with its mark; the needles are
 * tried in order, so give the longer ones first. */
static PKVoid
pkcDiagReplace (PKChar *dst, PKSize size, const PKChar *src,
                const PKChar *const *needles, const PKChar *const *marks,
                PKSize count)
{
  PKSize j = 0;
  for (PKSize i = 0; src[i] && j + 1 < size;)
    {
      PKSize found = count;
      for (PKSize k = 0; k < count && found == count; ++k)
        {
          PKSize length = pkcStrLen (needles[k]);
          found
              = length && pkcStrEqN (src + i, needles[k], length) ? k : count;
        }
      if (found == count)
        {
          // A line break would end the value in diag.ini.
          PKChar c = src[i++];
          dst[j++] = (PKByte)c < 0x20 ? ' ' : c;
          continue;
        }

      for (const PKChar *m = marks[found]; *m && j + 1 < size; ++m)
        {
          dst[j++] = *m;
        }
      i += pkcStrLen (needles[found]);
    }
  dst[j] = '\0';
}

/* Takes the values given to the command and the home directory out of a
 * message: names of events, files and folders, invites. */
static PKVoid
pkcDiagRedact (PKChar *dst, PKSize size, const PKChar *src, PKInt argc,
               PKChar **argv)
{
  const PKChar *needles[PKC_DIAG_NEEDLE_MAX + 1];
  const PKChar *marks[PKC_DIAG_NEEDLE_MAX + 1];
  PKSize count = 0;
  for (PKInt i = 2; i < argc && count < PKC_DIAG_NEEDLE_MAX; ++i)
    {
      // Values only: "x", "--name=x"; not the options themselves.
      const PKChar *value = argv[i];
      if (value[0] == '-')
        {
          value = value[1] == '-' ? pkcStrFindAny (value, "=") : NULL;
          value = value ? value + 1 : NULL;
        }
      if (value && pkcStrLen (value) >= PKC_DIAG_ARG_MIN)
        {
          needles[count] = value;
          marks[count++] = "<arg>";
        }
    }

  // Longest first, so that a value holding another goes whole.
  for (PKSize i = 1; i < count; ++i)
    {
      for (PKSize k = i;
           k > 0 && pkcStrLen (needles[k]) > pkcStrLen (needles[k - 1]); --k)
        {
          const PKChar *needle = needles[k];
          needles[k] = needles[k - 1];
          needles[k - 1] = needle;
        }
    }

  // After the values, which may hold it.
  const PKChar *home = pkcHomeDir ();
  if (home && pkcStrLen (home) > 1)
    {
      needles[count] = home;
      marks[count++] = "~";
    }

  pkcDiagReplace (dst, size, src, needles, marks, count);
}

/* Finds out what goes into a report. */
static PKStatus
pkcDiagCollect (PKClient *client, PKBool account, PKCDiagReport *report)
{
  PKCIni *ini = pkcDiagLoad (client);
  if (!ini)
    {
      PKC_ERROR ("Out of memory");
      return PK_EMEM;
    }
  PKBool ok = pkcDiagUuid (report->id)
              && pkcDiagInstall (client, ini, report->install);
  pkcDiagLoadFailure (ini, &report->failure);
  pkcIniDestroy (ini);
  if (!ok)
    {
      PKC_ERROR ("Cannot make an id for the report");
      return PK_EFS;
    }

  pkcSystem (report->os, sizeof (report->os), report->release,
             sizeof (report->release), report->arch, sizeof (report->arch));

  PKStatus status = pkDiagProbe (client, &report->probe);
  report->now = pkcTimeNow ();
  report->reached = status == PK_OK;
  if (status == PK_ESTOPPED)
    {
      return status;
    }
  if (!report->reached)
    {
      pkcStrFmt (report->error, sizeof (report->error), "%s",
                 pkError (client)->message);
    }

  // Whether the login works takes a call that needs it.
  report->login = NULL;
  if (!pkLoginValid (client))
    {
      report->login = "none";
    }
  else if (report->reached)
    {
      PKEventList list = { 0 };
      status = pkEventList (client, NULL, &list);
      pkEventListFree (&list);
      report->login = status == PK_OK      ? "valid"
                      : status == PK_EAUTH ? "refused"
                                           : NULL;
      if (status == PK_ESTOPPED)
        {
          return status;
        }
    }

  report->account
      = account && report->login && pkcStrEq (report->login, "valid");
  if (account && !report->account)
    {
      PKC_WARN ("%s; the report goes without your account",
                !report->login                     ? "Cannot check the login"
                : pkcStrEq (report->login, "none") ? "Not logged in"
                                                   : "The login was refused");
    }

  return PK_OK;
}

static PKStatus
pkcDiagBuild (const PKCDiagReport *report, PKCJson *json)
{
  json->length = 0;
  json->data[0] = '\0';
  json->first = PK_TRUE;
  json->failed = PK_FALSE;

  const PKProbe *probe = &report->probe;
  pkcJsonOpen (json, NULL);
  pkcJsonNum (json, "schema", 1);
  pkcJsonText (json, "id", report->id);
  pkcJsonText (json, "level", report->account ? "account" : "anonymous");
  pkcJsonText (json, "install", report->install);

  pkcJsonOpen (json, "product");
  pkcJsonText (json, "name", "p6a");
  pkcJsonText (json, "version", PK_VERSION_STRING);
  pkcJsonText (json, "build", pkcBuildArch ());
  pkcJsonClose (json);

  pkcJsonOpen (json, "system");
  pkcJsonText (json, "os", report->os[0] ? report->os : NULL);
  pkcJsonText (json, "release", report->release[0] ? report->release : NULL);
  pkcJsonText (json, "arch", report->arch[0] ? report->arch : NULL);
  pkcJsonClose (json);

  pkcJsonOpen (json, "libraries");
  pkcJsonText (json, "curl", probe->curl[0] ? probe->curl : NULL);
  pkcJsonText (json, "tls", probe->ssl[0] ? probe->ssl : NULL);
  pkcJsonClose (json);

  pkcJsonOpen (json, "clock");
  pkcJsonTime (json, "now", report->now);
  if (probe->date > 0)
    {
      pkcJsonNum (json, "skew", (PKLong)(probe->date - report->now));
    }
  else
    {
      pkcJsonNull (json, "skew");
    }
  pkcJsonClose (json);

  pkcJsonOpen (json, "network");
  pkcJsonBool (json, "proxy", probe->proxy);
  pkcJsonOpen (json, "reach");
  pkcJsonBool (json, "dns", probe->dns);
  pkcJsonBool (json, "tls", probe->tls);
  pkcJsonBool (json, "api", probe->api);
  pkcJsonClose (json);
  pkcJsonText (json, "error", report->reached ? NULL : report->error);
  pkcJsonClose (json);

  pkcJsonText (json, "login", report->login);

  const PKCDiagFailure *failure = &report->failure;
  if (failure->known)
    {
      pkcJsonOpen (json, "failure");
      pkcJsonText (json, "command", failure->command);
      pkcJsonText (json, "status", failure->status);
      pkcJsonNum (json, "code", failure->code);
      pkcJsonText (json, "message",
                   failure->message[0] ? failure->message : NULL);
      pkcJsonTime (json, "at", failure->at);
      pkcJsonClose (json);
    }
  else
    {
      pkcJsonNull (json, "failure");
    }
  pkcJsonClose (json);

  if (json->failed)
    {
      PKC_ERROR ("The report is too long");
      return PK_EMEM;
    }

  return PK_OK;
}

/* What the user can tell from the report, before its reference. */
static PKVoid
pkcDiagSummary (const PKCDiagReport *report)
{
  const PKProbe *probe = &report->probe;
  PKC_INFO ("p6a:        %s (%s) on %s %s (%s)", PK_VERSION_STRING,
            pkcBuildArch (), report->os, report->release, report->arch);
  PKC_INFO ("Libraries:  curl %s%s%s", probe->curl, probe->ssl[0] ? ", " : "",
            probe->ssl);
  if (report->reached)
    {
      PKC_INFO ("Partoska:   reached%s",
                probe->proxy ? " through a proxy" : "");
    }
  else
    {
      PKC_INFO ("Partoska:   %s%s (%s)",
                !probe->dns   ? "host name not found"
                : !probe->tls ? "no connection"
                              : "no answer",
                probe->proxy ? " through a proxy" : "", report->error);
    }

  if (probe->date > 0)
    {
      PKLong skew = (PKLong)(probe->date - report->now);
      PKLong behind = skew < 0 ? -skew : skew;
      if (behind < 5)
        {
          PKC_INFO ("Clock:      in step with Partoska");
        }
      else
        {
          PKC_INFO ("Clock:      %ld s %s Partoska", behind,
                    skew > 0 ? "behind" : "ahead of");
        }
    }

  PKC_INFO ("Login:      %s", !report->login ? "unknown"
                              : pkcStrEq (report->login, "none")
                                  ? "not logged in"
                                  : report->login);

  const PKCDiagFailure *failure = &report->failure;
  if (failure->known)
    {
      PKChar at[40];
      PKC_INFO ("Last error: %s, %s%s%s", failure->command,
                pkcTimeFmtIso (at, sizeof (at), failure->at) ? at : "?",
                failure->message[0] ? ": " : "", failure->message);
    }
  else
    {
      PKC_INFO ("Last error: none");
    }
}

static PKVoid
pkcDiagPrint (const PKChar *reference, PKBool account, PKCArgFmt fmt)
{
  const PKChar *level = account ? "account" : "anonymous";
  switch (fmt)
    {
    case PKC_FMTJSON:
      PKC_INFO ("{\"reference\":\"%s\",\"level\":\"%s\"}", reference, level);
      break;
    case PKC_FMTCSV:
      PKC_INFO ("reference,level");
      PKC_INFO ("%s,%s", reference, level);
      break;
    case PKC_FMTONE:
      PKC_INFO ("%s", reference);
      break;
    default:
      PKC_INFO ("");
      PKC_INFO ("Report %s sent%s.", reference,
                account ? " with your account" : ", anonymous");
      PKC_INFO ("Quote %s when you contact Partoska support.", reference);
      break;
    }
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Public
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

PKVoid
pkcDiagRecord (const PKClient *client, PKStatus status, PKInt argc,
               PKChar **argv)
{
  if (status == PK_OK || status == PK_ESTOPPED || argc < 2)
    {
      return;
    }

  // The client's error is this failure's only when it has its status; the
  // tool fails on its own too.
  const PKError *error = pkError (client);
  PKBool own = error->status == status;
  PKChar message[PK_ERROR_MAX];
  pkcDiagRedact (message, sizeof (message), own ? error->message : "", argc,
                 argv);
  PKChar code[32];
  pkcStrFmt (code, sizeof (code), "%ld", own ? error->code : 0L);
  PKChar at[32];
  pkcDiagTimeText (at, sizeof (at), pkcTimeNow ());

  PKCIni *ini = pkcDiagLoad (client);
  PKBool ok = ini
              && pkcIniSet (ini, PKC_DIAG_FAILURE, "command", argv[1]) == PK_OK
              && pkcIniSet (ini, PKC_DIAG_FAILURE, "status",
                            pkcDiagStatusName (status))
                     == PK_OK
              && pkcIniSet (ini, PKC_DIAG_FAILURE, "code", code) == PK_OK
              && pkcIniSet (ini, PKC_DIAG_FAILURE, "message", message) == PK_OK
              && pkcIniSet (ini, PKC_DIAG_FAILURE, "at", at) == PK_OK;
  if (ok)
    {
      pkcDiagSave (client, ini);
    }
  pkcIniDestroy (ini);
}

PKInt
pkcDiag (PKClient *client, PKBool account, PKBool dryRun, PKCArgFmt fmt)
{
  PKCDiagReport *report = pkcMemZalloc (sizeof (*report));
  PKCJson *json = pkcMemZalloc (sizeof (*json));
  PKStatus status = report && json ? PK_OK : PK_EMEM;
  if (status == PK_EMEM)
    {
      PKC_ERROR ("Out of memory");
    }
  if (status == PK_OK)
    {
      status = pkcDiagCollect (client, account, report);
    }
  if (status == PK_OK)
    {
      status = pkcDiagBuild (report, json);
    }
  if (status == PK_OK && dryRun)
    {
      PKC_INFO ("%s", json->data);
    }
  else if (status == PK_OK)
    {
      if (fmt == PKC_FMTPLAIN)
        {
          pkcDiagSummary (report);
        }

      PKChar reference[32];
      status = pkDiagSend (client, json->data, report->account, reference,
                           sizeof (reference));

      // The login is what does not work: the report goes all the same,
      // without it, and tells so.
      if (status == PK_EAUTH && report->account)
        {
          PKC_WARN ("%s; sending the report without your account",
                    pkError (client)->message);
          report->account = PK_FALSE;
          report->login = "refused";
          status = pkcDiagBuild (report, json);
          if (status == PK_OK)
            {
              status = pkDiagSend (client, json->data, PK_FALSE, reference,
                                   sizeof (reference));
            }
        }

      if (status == PK_OK)
        {
          pkcDiagPrint (reference, report->account, fmt);
        }
      else if (status != PK_ESTOPPED && pkError (client)->status == status)
        {
          PKC_ERROR ("%s", pkError (client)->message);
          PKC_ERROR ("Run 'p6a diag -n' and send what it prints to Partoska "
                     "support instead.");
        }
    }

  pkcMemFree (json);
  pkcMemFree (report);

  return status;
}
