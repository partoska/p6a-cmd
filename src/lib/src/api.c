/*
 * Partoska Library - Client library for Partoska.com media sharing service.
 * Copyright (C) 2026 Fabrika Charvat s.r.o.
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

#include "http.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#define PATH_MAX_API (1536)

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Private
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Formats an API path, refusing to truncate it. */
static PKStatus pkPath (PKClient *client, PKChar *path, PKSize size,
                        const PKChar *fmt, ...) PK_PRINTF (4, 5);

static PKStatus
pkPath (PKClient *client, PKChar *path, PKSize size, const PKChar *fmt, ...)
{
  PKVaList args;
  PK_VA_START (args, fmt);
  PKInt length = pkStrFmtV (path, size, fmt, args);
  PK_VA_END (args);
  if (length < 0 || (PKSize)length >= size)
    {
      return pkFail (client, PK_EARG, 0, "Request path too long");
    }

  return PK_OK;
}

/* Name of a media size in the API's size parameter, or NULL. */
static const PKChar *
pkMediaSizeName (PKMediaSize size)
{
  static const PKChar *const names[] = { "original", "preview", "thumbnail" };
  return (PKInt)size >= 0 && (PKSize)size < PK_COUNTOF (names) ? names[size]
                                                               : NULL;
}

/* Appends "&name=value" (or "?name=value" first) with value
 * percent-encoded (RFC 3986), refusing to truncate. */
static PKStatus
pkQuery (PKClient *client, PKChar *path, PKSize size, const PKChar *name,
         const PKChar *value)
{
  static const PKChar hex[] = "0123456789ABCDEF";
  PKSize n = pkStrLen (path);
  PKInt length = pkStrFmt (path + n, size - n,
                           "%c%s=", pkStrFind (path, '?') ? '&' : '?', name);
  if (length < 0 || (PKSize)length >= size - n)
    {
      return pkFail (client, PK_EARG, 0, "Request path too long");
    }

  n += (PKSize)length;
  for (const PKChar *c = value; *c; ++c)
    {
      PKByte b = (PKByte)*c;
      PKBool plain = (b >= 'A' && b <= 'Z') || (b >= 'a' && b <= 'z')
                     || (b >= '0' && b <= '9') || b == '-' || b == '.'
                     || b == '_' || b == '~';
      if (n + (plain ? 1 : 3) >= size)
        {
          return pkFail (client, PK_EARG, 0, "Request path too long");
        }
      if (plain)
        {
          path[n++] = (PKChar)b;
        }
      else
        {
          path[n++] = '%';
          path[n++] = hex[b >> 4];
          path[n++] = hex[b & 0x0F];
        }
    }
  path[n] = '\0';

  return PK_OK;
}

/* Starts the JSON object of a request; pkCall() ends and releases it. */
static PKStatus
pkBody (PKClient *client, JNWriter **body)
{
  *body = jnWriterInit (NULL, NULL, 0);
  if (jnWriteObject (*body) != JN_OK)
    {
      jnWriterDestroy (*body);
      *body = NULL;
      return pkFailMem (client);
    }

  return PK_OK;
}

/* Adds a string member, unless it is NULL. */
static PKVoid
pkBodyText (JNWriter *body, const PKChar *name, const PKChar *value)
{
  if (value)
    {
      jnWriteName (body, name);
      jnWriteString (body, value);
    }
}

/* Adds a boolean member, unless it is negative. */
static PKVoid
pkBodyBool (JNWriter *body, const PKChar *name, PKInt value)
{
  if (value >= 0)
    {
      jnWriteName (body, name);
      jnWriteBool (body, value != 0);
    }
}

/*
 * Calls a JSON endpoint of the API: sends the object started with pkBody()
 * (when not NULL) and releases it, requires the expected status and parses
 * the answer into *json (when not NULL).
 */
static PKStatus
pkCall (PKClient *client, const PKChar *method, const PKChar *path,
        JNWriter *body, PKLong expected, JNJson **json)
{
  PKRequest request = { 0 };
  request.method = method;
  request.url = path;
  request.api = PK_TRUE;
  if (body)
    {
      jnWriteEnd (body);
      JNStatus written = jnWriterFinish (body);
      if (written != JN_OK)
        {
          jnWriterDestroy (body);
          return written == JN_EMEM
                     ? pkFailMem (client)
                     : pkFail (client, PK_EARG, 0, "Text is not valid UTF-8");
        }

      request.type = "application/json";
      request.body = jnWriterText (body, &request.length);
    }

  PKResponse response;
  PKStatus status = pkRequest (client, &request, &response);
  jnWriterDestroy (body);
  if (status == PK_OK)
    {
      status = pkExpect (client, &response, expected);
    }
  if (status == PK_OK && json)
    {
      status = pkResponseJson (client, &response, json);
    }
  pkResponseFree (&response);

  return status;
}

/* Downloads from the API into a file, removed again on failure. */
static PKStatus
pkFetch (PKClient *client, const PKChar *path, const PKChar *file)
{
  if (!file)
    {
      return pkFail (client, PK_EARG, 0, "No destination file");
    }

  PKFile *stream = pkFileOpen (file, PK_TRUE);
  if (!stream)
    {
      return pkFail (client, PK_EFS, pkSysError (), "Cannot write %s: %s",
                     file, pkSysErrorText (pkSysError ()));
    }

  PKRequest request = { 0 };
  request.url = path;
  request.api = PK_TRUE;
  request.file = stream;

  PKResponse response;
  PKStatus status = pkRequest (client, &request, &response);
  pkFileClose (stream);
  if (status == PK_OK)
    {
      status = pkExpect (client, &response, 200);
    }
  pkResponseFree (&response);
  if (status != PK_OK)
    {
      pkFileRemove (file);
    }

  return status;
}

/* Copies a string member of a JSON object, empty when there is none. */
static PKBool
pkJsonText (const JNValue *json, const PKChar *name, PKChar *out, PKSize size)
{
  const PKChar *value = pkJsonString (json, name);
  pkStrFmt (out, size, "%s", value ? value : "");

  return value != NULL;
}

/* Copies a string member of a response, or fails and leaves out alone. */
static PKStatus
pkJsonCopy (PKClient *client, const JNJson *json, const PKChar *name,
            PKChar *out, PKSize size)
{
  const PKChar *value = pkJsonString (jnRoot (json), name);
  if (!value || !size)
    {
      return pkFail (client, PK_EDATA, 0, "Response without '%s'", name);
    }

  pkStrFmt (out, size, "%s", value);

  return PK_OK;
}

static PKBool
pkParseEvent (const JNValue *json, PKEvent *event)
{
  pkJsonText (json, "created", event->created, sizeof (event->created));
  pkJsonText (json, "expires", event->expires, sizeof (event->expires));

  // Newer servers only; contributor access is unknown on older ones.
  event->contributor = PK_FALSE;
  pkJsonBool (json, "isContributor", &event->contributor);

  return pkJsonText (json, "id", event->id, sizeof (event->id))
         && pkJsonText (json, "name", event->name, sizeof (event->name))
         && pkJsonText (json, "from", event->from, sizeof (event->from))
         && pkJsonText (json, "to", event->to, sizeof (event->to))
         && pkJsonBool (json, "owner", &event->owner)
         && pkJsonInt (json, "guests", &event->guests)
         && pkJsonInt (json, "media", &event->media)
         && pkJsonBool (json, "favorite", &event->favorite)
         && pkJsonBool (json, "public", &event->pub)
         && pkJsonBool (json, "moderated", &event->moderated);
}

static PKBool
pkParseMedia (const JNValue *json, PKMedia *media)
{
  pkJsonText (json, "taken", media->taken, sizeof (media->taken));

  return pkJsonText (json, "id", media->id, sizeof (media->id))
         && pkJsonText (json, "type", media->type, sizeof (media->type))
         && pkJsonText (json, "uploaded", media->uploaded,
                        sizeof (media->uploaded))
         && pkJsonBool (json, "owner", &media->owner)
         && pkJsonBool (json, "favorite", &media->favorite)
         && pkJsonInt (json, "favorites", &media->favorites)
         && pkJsonBool (json, "approved", &media->approved);
}

/* Copies an array of strings, a member of a response, into a list. */
static PKStatus
pkJsonStrings (PKClient *client, const JNJson *json, const PKChar *name,
               PKStringList *list)
{
  *list = (PKStringList){ 0 };

  const JNValue *items = jnGet (jnRoot (json), name);
  if (jnType (items) != JN_TARRAY)
    {
      return pkFail (client, PK_EDATA, 0, "Response without '%s'", name);
    }

  PKSize count = jnCount (items);
  list->items = pkMemZallocArray (count ? count : 1, sizeof (PKChar *));
  if (!list->items)
    {
      return pkFailMem (client);
    }

  for (PKSize i = 0; i < count; ++i)
    {
      JNSize size;
      const PKChar *text = jnString (jnAt (items, i), &size);
      if (!text)
        {
          pkStringListFree (list);
          return pkFail (client, PK_EDATA, 0, "Malformed '%s'", name);
        }
      PKChar *copy = pkStrDup (text, pkStrLen (text));
      if (!copy)
        {
          pkStringListFree (list);
          return pkFailMem (client);
        }
      list->items[list->count++] = copy;
    }

  return PK_OK;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Public
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

PKStatus
pkEventList (PKClient *client, const PKChar *query, PKEventList *list)
{
  *list = (PKEventList){ 0 };

  PKChar path[PATH_MAX_API] = "/event";
  PKStatus status
      = query ? pkQuery (client, path, sizeof (path), "q", query) : PK_OK;
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "GET", path, NULL, 200, &json);
    }
  if (status != PK_OK)
    {
      return status;
    }

  const JNValue *items = jnGet (jnRoot (json), "items");
  if (jnType (items) != JN_TARRAY)
    {
      jnDestroy (json);
      return pkFail (client, PK_EDATA, 0, "Response without 'items'");
    }

  PKSize count = jnCount (items);
  list->events = pkMemZallocArray (count, sizeof (PKEvent));
  if (!list->events)
    {
      jnDestroy (json);
      return pkFailMem (client);
    }

  for (PKSize i = 0; i < count; ++i)
    {
      if (!pkParseEvent (jnAt (items, i), &list->events[i]))
        {
          status = pkFail (client, PK_EDATA, 0, "Malformed event at index %lu",
                           (unsigned long)i);
          break;
        }
      ++list->count;
    }

  jnDestroy (json);
  if (status != PK_OK)
    {
      pkEventListFree (list);
    }

  return status;
}

PKVoid
pkEventListFree (PKEventList *list)
{
  pkMemFree (list->events);
  list->events = NULL;
  list->count = 0;
}

PKStatus
pkEventCreate (PKClient *client, const PKChar *name, PKEvent *event)
{
  if (!name || !event)
    {
      return pkFail (client, PK_EARG, 0, "No event name");
    }

  JNWriter *body;
  JNJson *json = NULL;
  PKStatus status = pkBody (client, &body);
  if (status == PK_OK)
    {
      pkBodyText (body, "name", name);
      status = pkCall (client, "POST", "/event", body, 201, &json);
    }
  if (status == PK_OK && !pkParseEvent (jnRoot (json), event))
    {
      status = pkFail (client, PK_EDATA, 0, "Malformed event");
    }
  jnDestroy (json);

  return status;
}

PKStatus
pkEventUpdate (PKClient *client, const PKChar *event, const PKChar *name,
               const PKChar *from, const PKChar *to, PKInt pub, PKInt favorite,
               PKInt moderated)
{
  PKChar path[PATH_MAX_API];
  PKStatus status
      = event ? pkPath (client, path, sizeof (path), "/event/%s", event)
              : pkFail (client, PK_EARG, 0, "No event");
  if (status != PK_OK)
    {
      return status;
    }

  JNWriter *body;
  status = pkBody (client, &body);
  if (status != PK_OK)
    {
      return status;
    }

  pkBodyText (body, "name", name);
  pkBodyText (body, "from", from);
  pkBodyText (body, "to", to);
  pkBodyBool (body, "public", pub);
  pkBodyBool (body, "favorite", favorite);
  pkBodyBool (body, "moderated", moderated);

  return pkCall (client, "PATCH", path, body, 200, NULL);
}

PKStatus
pkEventJoin (PKClient *client, const PKChar *invite, PKEvent *event,
             PKChar *url, PKSize size)
{
  if (!invite || !event)
    {
      return pkFail (client, PK_EARG, 0, "No invite");
    }
  *event = (PKEvent){ 0 };

  JNWriter *body;
  JNJson *json = NULL;
  PKStatus status = pkBody (client, &body);
  if (status == PK_OK)
    {
      pkBodyText (body, "invite", invite);
      status = pkCall (client, "POST", "/event/join", body, 200, &json);
    }
  if (status == PK_EHTTP)
    {
      PKLong code = pkError (client)->code;
      if (code == 400)
        {
          status
              = pkFail (client, PK_EHTTP, code, "Not an invite code or link");
        }
      else if (code == 404)
        {
          status = pkFail (client, PK_EHTTP, code,
                           "Invite not found or revoked, or the event is "
                           "inactive");
        }
      else if (code == 403)
        {
          status = pkFail (client, PK_EHTTP, code,
                           "Not allowed to join the event");
        }
    }
  if (status == PK_OK && !pkParseEvent (jnRoot (json), event))
    {
      status = pkFail (client, PK_EDATA, 0, "Malformed event");
    }
  if (status == PK_OK && url)
    {
      status = pkJsonCopy (client, json, "url", url, size);
    }
  jnDestroy (json);

  return status;
}

PKStatus
pkEventTrusted (PKClient *client, const PKChar *event, PKStringList *list)
{
  *list = (PKStringList){ 0 };

  PKChar path[PATH_MAX_API];
  PKStatus status = event ? pkPath (client, path, sizeof (path),
                                    "/event/%s/trusted", event)
                          : pkFail (client, PK_EARG, 0, "No event");
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "GET", path, NULL, 200, &json);
    }
  // The list envelope always holds the whole list (hasMore is false).
  if (status == PK_OK)
    {
      status = pkJsonStrings (client, json, "items", list);
    }
  jnDestroy (json);

  return status;
}

/* Changes the trusted list: POST (add) or DELETE (remove) on
 * /event/{id}/trusted with {"guests":[…]}; the answer is the resulting
 * list. */
static PKStatus
pkTrustedWrite (PKClient *client, const PKChar *method, const PKChar *event,
                const PKChar *const *entries, PKSize count, PKStringList *list)
{
  PKStringList dummy;
  list = list ? list : &dummy;
  *list = (PKStringList){ 0 };

  PKChar path[PATH_MAX_API];
  PKStatus status
      = event && (entries || !count)
            ? pkPath (client, path, sizeof (path), "/event/%s/trusted", event)
            : pkFail (client, PK_EARG, 0, "No event or entries");
  if (status != PK_OK)
    {
      return status;
    }

  JNWriter *body;
  JNJson *json = NULL;
  status = pkBody (client, &body);
  if (status == PK_OK)
    {
      jnWriteName (body, "guests");
      jnWriteArray (body);
      for (PKSize i = 0; i < count; ++i)
        {
          jnWriteString (body, entries[i]);
        }
      jnWriteEnd (body);
      status = pkCall (client, method, path, body, 200, &json);
    }
  if (status == PK_EHTTP && pkError (client)->code == 400)
    {
      status = pkFail (client, PK_EHTTP, 400,
                       "Invalid email or domain, or more than 200 entries");
    }
  if (status == PK_OK)
    {
      status = pkJsonStrings (client, json, "items", list);
    }
  jnDestroy (json);
  if (list == &dummy)
    {
      pkStringListFree (&dummy);
    }

  return status;
}

PKStatus
pkEventTrustedAdd (PKClient *client, const PKChar *event,
                   const PKChar *const *entries, PKSize count,
                   PKStringList *list)
{
  return pkTrustedWrite (client, "POST", event, entries, count, list);
}

PKStatus
pkEventTrustedRemove (PKClient *client, const PKChar *event,
                      const PKChar *const *entries, PKSize count,
                      PKStringList *list)
{
  return pkTrustedWrite (client, "DELETE", event, entries, count, list);
}

PKVoid
pkStringListFree (PKStringList *list)
{
  for (PKSize i = 0; list->items && i < list->count; ++i)
    {
      pkMemFree (list->items[i]);
    }
  pkMemFree (list->items);
  list->items = NULL;
  list->count = 0;
}

/* Reads a look as GET and PUT on /event/{id}/shader give it. */
static PKStatus
pkParseShader (PKClient *client, const JNValue *json, PKShader *shader)
{
  const JNValue *progress = jnGet (json, "progress");
  const JNValue *errors = jnGet (json, "errors");
  const JNValue *script = jnGet (json, "shader");
  if (!pkJsonBool (json, "enabled", &shader->enabled)
      || jnType (progress) != JN_TOBJECT || jnType (errors) != JN_TARRAY
      || (jnType (script) != JN_TNULL && jnType (script) != JN_TOBJECT))
    {
      return pkFail (client, PK_EDATA, 0, "Malformed look");
    }

  // What is missing stays zero.
  pkJsonInt (progress, "photos", &shader->photos);
  pkJsonInt (progress, "shaded", &shader->shaded);
  pkJsonInt (progress, "failed", &shader->failed);
  pkJsonBool (progress, "stopped", &shader->stopped);

  if (jnType (script) == JN_TOBJECT)
    {
      const PKChar *code = pkJsonString (script, "code");
      if (!code || !pkJsonText (script, "id", shader->id, sizeof (shader->id)))
        {
          return pkFail (client, PK_EDATA, 0, "Malformed look");
        }
      pkJsonText (script, "created", shader->created,
                  sizeof (shader->created));
      pkJsonInt (script, "version", &shader->version);
      shader->code = pkStrDup (code, pkStrLen (code));
      if (!shader->code)
        {
          return pkFailMem (client);
        }
    }

  PKSize count = jnCount (errors);
  shader->errors
      = pkMemZallocArray (count ? count : 1, sizeof (PKShaderError));
  if (!shader->errors)
    {
      return pkFailMem (client);
    }
  for (PKSize i = 0; i < count; ++i)
    {
      const JNValue *item = jnAt (errors, i);
      PKShaderError *error = &shader->errors[shader->errorCount++];
      pkJsonText (item, "code", error->code, sizeof (error->code));
      pkJsonText (item, "message", error->message, sizeof (error->message));
      error->line = -1;
      pkJsonInt (item, "line", &error->line);
      pkJsonInt (item, "photos", &error->photos);
    }

  return PK_OK;
}

PKStatus
pkEventShader (PKClient *client, const PKChar *event, PKShader *shader)
{
  *shader = (PKShader){ 0 };

  PKChar path[PATH_MAX_API];
  PKStatus status
      = event ? pkPath (client, path, sizeof (path), "/event/%s/shader", event)
              : pkFail (client, PK_EARG, 0, "No event");
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "GET", path, NULL, 200, &json);
    }
  if (status == PK_OK)
    {
      status = pkParseShader (client, jnRoot (json), shader);
    }
  jnDestroy (json);
  if (status != PK_OK)
    {
      pkShaderFree (shader);
    }

  return status;
}

PKStatus
pkEventShaderSet (PKClient *client, const PKChar *event, const PKChar *code,
                  PKInt enabled, PKShader *shader)
{
  PKShader dummy;
  shader = shader ? shader : &dummy;
  *shader = (PKShader){ 0 };

  PKChar path[PATH_MAX_API];
  PKStatus status
      = event && (code || enabled >= 0)
            ? pkPath (client, path, sizeof (path), "/event/%s/shader", event)
            : pkFail (client, PK_EARG, 0, "No event, or nothing to change");
  if (status != PK_OK)
    {
      return status;
    }

  JNWriter *body;
  JNJson *json = NULL;
  status = pkBody (client, &body);
  if (status == PK_OK)
    {
      pkBodyText (body, "code", code);
      pkBodyBool (body, "enabled", enabled);
      status = pkCall (client, "PUT", path, body, 200, &json);
    }
  if (status == PK_OK)
    {
      status = pkParseShader (client, jnRoot (json), shader);
    }
  jnDestroy (json);
  if (status != PK_OK || shader == &dummy)
    {
      pkShaderFree (shader);
    }

  return status;
}

PKVoid
pkShaderFree (PKShader *shader)
{
  pkMemFree (shader->code);
  pkMemFree (shader->errors);
  *shader = (PKShader){ 0 };
}

PKStatus
pkEventLink (PKClient *client, const PKChar *event, PKChar *link, PKSize size)
{
  PKChar path[PATH_MAX_API];
  PKStatus status
      = event ? pkPath (client, path, sizeof (path), "/event/%s/link", event)
              : pkFail (client, PK_EARG, 0, "No event");
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "GET", path, NULL, 200, &json);
    }
  if (status == PK_OK)
    {
      status = pkJsonCopy (client, json, "link", link, size);
    }
  jnDestroy (json);

  return status;
}

PKStatus
pkEventQr (PKClient *client, const PKChar *event, const PKChar *path,
           PKBool svg)
{
  PKChar url[PATH_MAX_API];
  PKStatus status
      = event ? pkPath (client, url, sizeof (url), "/event/%s/qr", event)
              : pkFail (client, PK_EARG, 0, "No event");
  if (status == PK_OK && svg)
    {
      status = pkQuery (client, url, sizeof (url), "format", "svg");
    }

  return status == PK_OK ? pkFetch (client, url, path) : status;
}

PKStatus
pkEventCard (PKClient *client, const PKChar *event, const PKChar *path,
             const PKChar *design, const PKChar *locale, const PKChar *layout,
             const PKChar *paper, PKBool jpg, PKBool nobg)
{
  PKChar url[PATH_MAX_API];
  PKStatus status
      = event && design
            ? pkPath (client, url, sizeof (url), "/event/%s/card", event)
            : pkFail (client, PK_EARG, 0, "No event or design");
  if (status == PK_OK)
    {
      status = pkQuery (client, url, sizeof (url), "design", design);
    }
  if (status == PK_OK && locale)
    {
      status = pkQuery (client, url, sizeof (url), "locale", locale);
    }
  if (status == PK_OK && layout)
    {
      status = pkQuery (client, url, sizeof (url), "layout", layout);
    }
  if (status == PK_OK && paper)
    {
      status = pkQuery (client, url, sizeof (url), "paper", paper);
    }
  if (status == PK_OK && jpg)
    {
      status = pkQuery (client, url, sizeof (url), "format", "jpg");
    }
  if (status == PK_OK && nobg)
    {
      status = pkQuery (client, url, sizeof (url), "background", "false");
    }

  return status == PK_OK ? pkFetch (client, url, path) : status;
}

PKStatus
pkMediaList (PKClient *client, const PKChar *event, PKMediaList *list)
{
  *list = (PKMediaList){ 0 };

  PKChar path[PATH_MAX_API];
  PKStatus status
      = event ? pkPath (client, path, sizeof (path), "/event/%s/media", event)
              : pkFail (client, PK_EARG, 0, "No event");
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "GET", path, NULL, 200, &json);
    }
  if (status != PK_OK)
    {
      return status;
    }

  const JNValue *items = jnGet (jnRoot (json), "items");
  if (jnType (items) != JN_TARRAY)
    {
      jnDestroy (json);
      return pkFail (client, PK_EDATA, 0, "Response without 'items'");
    }

  PKSize count = jnCount (items);
  list->media = pkMemZallocArray (count, sizeof (PKMedia));
  if (!list->media)
    {
      jnDestroy (json);
      return pkFailMem (client);
    }

  for (PKSize i = 0; i < count; ++i)
    {
      if (!pkParseMedia (jnAt (items, i), &list->media[i]))
        {
          status = pkFail (client, PK_EDATA, 0, "Malformed media at index %lu",
                           (unsigned long)i);
          break;
        }
      ++list->count;
    }

  jnDestroy (json);
  if (status != PK_OK)
    {
      pkMediaListFree (list);
    }

  return status;
}

PKVoid
pkMediaListFree (PKMediaList *list)
{
  pkMemFree (list->media);
  list->media = NULL;
  list->count = 0;
}

PKStatus
pkMediaDownload (PKClient *client, const PKChar *event, const PKChar *media,
                 const PKChar *path)
{
  return pkMediaDownloadSize (client, event, media, PK_MEDIA_ORIGINAL, path);
}

PKStatus
pkMediaDownloadSize (PKClient *client, const PKChar *event,
                     const PKChar *media, PKMediaSize size, const PKChar *path)
{
  const PKChar *name = pkMediaSizeName (size);
  PKChar url[PATH_MAX_API];
  PKStatus status
      = !event || !media ? pkFail (client, PK_EARG, 0, "No event or media")
        : !name
            ? pkFail (client, PK_EARG, 0, "Unknown media size %d", (PKInt)size)
            : pkPath (client, url, sizeof (url), "/event/%s/media/%s", event,
                      media);

  // The original is the API's default; asked for without a size.
  if (status == PK_OK && size != PK_MEDIA_ORIGINAL)
    {
      status = pkQuery (client, url, sizeof (url), "size", name);
    }

  return status == PK_OK ? pkFetch (client, url, path) : status;
}

PKStatus
pkMediaUpdate (PKClient *client, const PKChar *event, const PKChar *media,
               PKInt favorite)
{
  PKChar path[PATH_MAX_API];
  PKStatus status = event && media
                        ? pkPath (client, path, sizeof (path),
                                  "/event/%s/media/%s", event, media)
                        : pkFail (client, PK_EARG, 0, "No event or media");
  if (status != PK_OK)
    {
      return status;
    }

  JNWriter *body;
  status = pkBody (client, &body);
  if (status != PK_OK)
    {
      return status;
    }

  pkBodyBool (body, "favorite", favorite);

  return pkCall (client, "PATCH", path, body, 200, NULL);
}

PKStatus
pkMediaApprove (PKClient *client, const PKChar *event, const PKChar *media,
                PKBool approved)
{
  PKChar path[PATH_MAX_API];
  PKStatus status = event && media
                        ? pkPath (client, path, sizeof (path),
                                  "/event/%s/media/%s/approve", event, media)
                        : pkFail (client, PK_EARG, 0, "No event or media");
  if (status != PK_OK)
    {
      return status;
    }

  status
      = pkCall (client, approved ? "POST" : "DELETE", path, NULL, 200, NULL);
  if (status == PK_EHTTP && !approved && pkError (client)->code == 422)
    {
      status = pkFail (client, PK_EHTTP, 422,
                       "Event is not moderated, so approval cannot be "
                       "revoked");
    }

  return status;
}

PKStatus
pkUploadStart (PKClient *client, const PKChar *event, const PKChar *type,
               PKLong length, PKChar *session, PKSize size, PKInt *chunk,
               PKInt *total)
{
  PKChar path[PATH_MAX_API];
  PKStatus status = event && type
                        ? pkPath (client, path, sizeof (path),
                                  "/event/%s/media/upload", event)
                        : pkFail (client, PK_EARG, 0, "No event or type");
  if (status != PK_OK)
    {
      return status;
    }

  JNWriter *body;
  JNJson *json = NULL;
  status = pkBody (client, &body);
  if (status == PK_OK)
    {
      pkBodyText (body, "type", type);
      jnWriteName (body, "size");
      jnWriteInt (body, length);
      status = pkCall (client, "POST", path, body, 200, &json);
    }
  if (status == PK_OK)
    {
      status = pkJsonCopy (client, json, "session", session, size);
    }
  if (status == PK_OK)
    {
      PKInt bytes, chunks;
      if (!pkJsonInt (jnRoot (json), "size", &bytes)
          || !pkJsonInt (jnRoot (json), "total", &chunks) || bytes <= 0
          || chunks < 0)
        {
          status = pkFail (client, PK_EDATA, 0,
                           "Malformed upload session response");
        }
      else
        {
          *chunk = bytes;
          *total = chunks;
        }
    }
  jnDestroy (json);

  return status;
}

PKStatus
pkUploadChunk (PKClient *client, const PKChar *event, const PKChar *session,
               PKInt index, const PKByte *data, PKSize length)
{
  PKChar path[PATH_MAX_API];
  PKStatus status
      = event && session && data
            ? pkPath (client, path, sizeof (path),
                      "/event/%s/media/upload/%s/chunk/%d", event, session,
                      index)
            : pkFail (client, PK_EARG, 0, "No event, session or data");
  if (status != PK_OK)
    {
      return status;
    }

  PKRequest request = { 0 };
  request.method = "PUT";
  request.url = path;
  request.api = PK_TRUE;
  request.type = "application/octet-stream";
  request.body = data;
  request.length = length;

  PKResponse response;
  status = pkRequest (client, &request, &response);
  if (status == PK_OK)
    {
      status = pkExpect (client, &response, 200);
    }
  pkResponseFree (&response);

  return status;
}

PKStatus
pkUploadComplete (PKClient *client, const PKChar *event, const PKChar *session,
                  PKChar *id, PKSize size)
{
  PKChar path[PATH_MAX_API];
  PKStatus status
      = event && session
            ? pkPath (client, path, sizeof (path),
                      "/event/%s/media/upload/%s/complete", event, session)
            : pkFail (client, PK_EARG, 0, "No event or session");
  JNJson *json = NULL;
  if (status == PK_OK)
    {
      status = pkCall (client, "POST", path, NULL, 200, &json);
    }
  if (status == PK_OK)
    {
      status = pkJsonCopy (client, json, "id", id, size);
    }
  jnDestroy (json);

  return status;
}

PKVoid
pkUploadCancel (PKClient *client, const PKChar *event, const PKChar *session)
{
  // The failure that led here stays the one reported.
  PKError error = client->error;

  PKChar path[PATH_MAX_API];
  PKStatus status = event && session
                        ? pkPath (client, path, sizeof (path),
                                  "/event/%s/media/upload/%s", event, session)
                        : pkFail (client, PK_EARG, 0, "No event or session");
  if (status == PK_OK)
    {
      status = pkCall (client, "DELETE", path, NULL, 200, NULL);
    }
  if (status != PK_OK)
    {
      pkLog (client, PK_LOG_WARNING, "Cannot cancel the upload: %s",
             client->error.message);
    }

  client->error = error;
}

PKStatus
pkDiagSend (PKClient *client, const PKChar *report, PKBool account,
            PKChar *reference, PKSize size)
{
  if (!report || !reference || size == 0)
    {
      return pkFail (client, PK_EARG, 0, "No report");
    }
  reference[0] = '\0';

  PKRequest request = { 0 };
  request.method = "POST";
  request.url = "/diag";
  request.api = PK_TRUE;
  request.anonymous = !account;
  request.type = "application/json";
  request.body = report;
  request.length = pkStrLen (report);

  PKResponse response;
  PKStatus status = pkRequest (client, &request, &response);
  if (status != PK_OK)
    {
      return pkErrorContext (client, "Cannot send the report");
    }

  // 201 for a new report, 200 for one sent before.
  JNJson *json = NULL;
  status = pkExpect (client, &response, response.status == 200 ? 200 : 201);
  if (status == PK_OK)
    {
      status = pkResponseJson (client, &response, &json);
    }
  if (status == PK_OK)
    {
      status = pkJsonCopy (client, json, "reference", reference, size);
    }
  jnDestroy (json);
  pkResponseFree (&response);

  return status == PK_OK ? PK_OK
                         : pkErrorContext (client, "Cannot send the report");
}

PKStatus
pkDiagProbe (PKClient *client, PKProbe *probe)
{
  if (!probe)
    {
      return pkFail (client, PK_EARG, 0, "No probe");
    }
  *probe = (PKProbe){ 0 };
  pkHttpVersions (probe->curl, sizeof (probe->curl), probe->ssl,
                  sizeof (probe->ssl));

  // libcurl takes these, in either case but for HTTP_PROXY.
  static const PKChar *const proxies[]
      = { "https_proxy", "HTTPS_PROXY", "all_proxy", "ALL_PROXY" };
  for (PKSize i = 0; i < PK_COUNTOF (proxies) && !probe->proxy; ++i)
    {
      PKChar *value = pkEnvGet (proxies[i]);
      probe->proxy = value && value[0];
      pkMemFree (value);
    }

  // Without the login: whether it works is another question.
  PKRequest request = { 0 };
  request.url = "/status";
  request.api = PK_TRUE;
  request.anonymous = PK_TRUE;

  PKResponse response;
  PKStatus status = pkRequest (client, &request, &response);
  probe->dns = response.resolved;
  probe->tls = response.secure;
  probe->http = response.status;
  probe->date = response.date;
  if (status == PK_OK)
    {
      status = pkExpect (client, &response, 200);
    }
  probe->api = status == PK_OK;
  pkResponseFree (&response);

  return status == PK_OK ? PK_OK
                         : pkErrorContext (client, "Cannot reach Partoska");
}
