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

#include "shader.h"
#include "list.h"
#include "log.h"
#include "partoska.h"
#include "pktypes.h"
#include "plat.h"
#include "report.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* The longest script the server takes, in bytes. */
#define SCRIPT_MAX (65536)
#define ESC_MAX (1024)
#define READ_CHUNK (4096)

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Private
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Reads a script file whole; NULL (with an error printed) when it cannot
 * be read, is empty or is longer than the server takes. */
static PKChar *
pkcReadScript (const PKChar *path)
{
  PKCFile *file = pkcFileOpen (path, PK_FALSE);
  if (!file)
    {
      PKC_ERROR ("Cannot read %s", path);
      return NULL;
    }

  // One byte past the limit tells a script too long from one just fitting.
  PKChar *code = pkcMemZalloc (SCRIPT_MAX + 2);
  PKSize length = 0;
  while (code && length <= SCRIPT_MAX)
    {
      PKSize want = SCRIPT_MAX + 1 - length;
      PKSize got = pkcFileRead (file, code + length,
                                want < READ_CHUNK ? want : READ_CHUNK);
      if (!got)
        {
          break;
        }
      length += got;
    }
  PKBool failed = pkcFileFailed (file);
  pkcFileClose (file);

  if (!code)
    {
      PKC_ERROR ("Out of memory");
      return NULL;
    }
  if (failed)
    {
      PKC_ERROR ("Cannot read %s", path);
    }
  else if (length > SCRIPT_MAX)
    {
      PKC_ERROR ("The script is longer than %u bytes", (PKDword)SCRIPT_MAX);
    }
  else if (!length)
    {
      PKC_ERROR ("The script is empty");
    }
  else
    {
      return code;
    }
  pkcMemFree (code);

  return NULL;
}

/* Prints a JSON string value, escaped, without a line break: unlike
 * pkcJsonEsc(), this escapes line breaks and other control characters,
 * which a script is full of. */
static PKVoid
pkcPrintJsonText (const PKChar *text)
{
  PKChar out[ESC_MAX];
  PKSize n = 0;
  for (const PKChar *c = text; *c; ++c)
    {
      // Room for the longest escape (\u00XX) and the terminator.
      if (n + 7 >= sizeof (out))
        {
          out[n] = '\0';
          pkcInfo ("%s", out);
          n = 0;
        }
      PKByte b = (PKByte)*c;
      switch (b)
        {
        case '"':
        case '\\':
          out[n++] = '\\';
          out[n++] = (PKChar)b;
          break;
        case '\n':
          out[n++] = '\\';
          out[n++] = 'n';
          break;
        case '\r':
          out[n++] = '\\';
          out[n++] = 'r';
          break;
        case '\t':
          out[n++] = '\\';
          out[n++] = 't';
          break;
        default:
          if (b < 0x20)
            {
              n += (PKSize)pkcStrFmt (out + n, sizeof (out) - n, "\\u%04x",
                                      (PKDword)b);
            }
          else
            {
              out[n++] = (PKChar)b;
            }
          break;
        }
    }
  out[n] = '\0';
  pkcInfo ("%s", out);
}

/* Prints the script itself, with exactly one line break at its end. */
static PKVoid
pkcPrintScript (const PKChar *code)
{
  PKSize length = pkcStrLen (code);
  while (length && (code[length - 1] == '\n' || code[length - 1] == '\r'))
    {
      --length;
    }
  PKC_INFO ("%.*s", (PKInt)length, code);
}

static PKVoid
pkcPrintShader (const PKShader *shader, PKCArgFmt fmt)
{
  PKChar esc[ESC_MAX];
  switch (fmt)
    {
    case PKC_FMTJSON:
      PKC_INFO ("{");
      PKC_INFO ("  \"enabled\": %s,", shader->enabled ? "true" : "false");
      if (shader->code)
        {
          PKC_INFO ("  \"shader\": {");
          pkcJsonEsc (esc, sizeof (esc), shader->id);
          PKC_INFO ("    \"id\": \"%s\",", esc);
          PKC_INFO ("    \"version\": %d,", shader->version);
          pkcJsonEsc (esc, sizeof (esc), shader->created);
          PKC_INFO ("    \"created\": \"%s\",", esc);
          pkcInfo ("    \"code\": \"");
          pkcPrintJsonText (shader->code);
          PKC_INFO ("\"");
          PKC_INFO ("  },");
        }
      else
        {
          PKC_INFO ("  \"shader\": null,");
        }
      PKC_INFO ("  \"progress\": {");
      PKC_INFO ("    \"photos\": %d,", shader->photos);
      PKC_INFO ("    \"shaded\": %d,", shader->shaded);
      PKC_INFO ("    \"failed\": %d,", shader->failed);
      PKC_INFO ("    \"stopped\": %s", shader->stopped ? "true" : "false");
      PKC_INFO ("  },");
      if (!shader->errorCount)
        {
          PKC_INFO ("  \"errors\": []");
        }
      else
        {
          PKC_INFO ("  \"errors\": [");
          for (PKSize i = 0; i < shader->errorCount; ++i)
            {
              const PKShaderError *error = &shader->errors[i];
              PKChar line[16];
              if (error->line >= 0)
                {
                  pkcStrFmt (line, sizeof (line), "%d", error->line);
                }
              else
                {
                  pkcStrFmt (line, sizeof (line), "null");
                }
              pkcJsonEsc (esc, sizeof (esc), error->code);
              pkcInfo ("    { \"code\": \"%s\", ", esc);
              pkcInfo ("\"message\": \"");
              pkcPrintJsonText (error->message);
              PKC_INFO ("\", \"line\": %s, \"photos\": %d }%s", line,
                        error->photos, i + 1 < shader->errorCount ? "," : "");
            }
          PKC_INFO ("  ]");
        }
      PKC_INFO ("}");
      break;
    case PKC_FMTCSV:
      PKC_INFO ("enabled,version,photos,shaded,failed,stopped,errors");
      pkcInfo ("%s,%d,%d,%d,%d,%s,%u\n", shader->enabled ? "true" : "false",
               shader->version, shader->photos, shader->shaded, shader->failed,
               shader->stopped ? "true" : "false",
               (PKDword)shader->errorCount);
      break;
    case PKC_FMTONE:
      if (shader->code)
        {
          pkcPrintScript (shader->code);
        }
      break;
    default:
      PKC_INFO ("Look:     %s", shader->enabled ? "on" : "off");
      if (shader->code)
        {
          PKC_INFO ("Script:   API v%d, saved %s", shader->version,
                    shader->created[0] ? shader->created : "(unknown)");
        }
      else
        {
          PKC_INFO ("Script:   none");
        }
      if (shader->enabled && shader->code)
        {
          PKC_INFO ("Progress: %d of %d photo(s) rendered, %d failed",
                    shader->shaded, shader->photos, shader->failed);
        }
      if (shader->stopped)
        {
          PKC_INFO ("Stopped:  the script failed on %d photo(s) and rendered "
                    "none; save a fixed script to try again",
                    shader->failed);
        }
      for (PKSize i = 0; i < shader->errorCount; ++i)
        {
          const PKShaderError *error = &shader->errors[i];
          if (error->line >= 0)
            {
              PKC_INFO ("Error:    %d photo(s): line %d: %s", error->photos,
                        error->line, error->message);
            }
          else
            {
              PKC_INFO ("Error:    %d photo(s): %s", error->photos,
                        error->message);
            }
        }
      break;
    }
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Public
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

PKInt
pkcShader (PKClient *client, const PKChar *event, const PKChar *file,
           PKInt enabled, PKCArgFmt fmt)
{
  if (!client || !event)
    {
      PKC_ERROR ("Client, and/or event are invalid");
      return PK_EARG;
    }

  PKChar *code = NULL;
  if (file && !(code = pkcReadScript (file)))
    {
      return PK_EARG;
    }

  PKShader shader;
  PKInt result;
  if (code || enabled >= 0)
    {
      result = pkEventShaderSet (client, event, code, enabled, &shader);
      if (result != PK_OK)
        {
          pkcReport (client, "Failed to change the photo look");
        }
    }
  else
    {
      result = pkEventShader (client, event, &shader);
      if (result != PK_OK)
        {
          pkcReport (client, "Failed to fetch the photo look");
        }
    }
  pkcMemFree (code);
  if (result != PK_OK)
    {
      return pkError (client)->status;
    }

  pkcPrintShader (&shader, fmt);
  pkShaderFree (&shader);

  return PK_OK;
}
