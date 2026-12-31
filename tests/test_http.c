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
#include "test_runner.h"
#include <stdio.h>
#include <string.h>

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Helpers
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* A response with a body, which stays the caller's. */
static PKResponse
respond (PKLong status, PKChar *body)
{
  PKResponse response = { 0 };
  response.status = status;
  response.data = body;
  response.size = body ? strlen (body) : 0;

  return response;
}

/* Parses a body, returning the status. */
static PKStatus
parse (PKClient *client, PKChar *body, JNJson **json)
{
  PKResponse response = respond (200, body);
  return pkResponseJson (client, &response, json);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Tests - Responses
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static PKVoid
testParseObject (void)
{
  PKClient *client = pkInit ();
  JNJson *json = NULL;
  PKChar body[] = " {\"id\": \"\\u017dofie\", \"items\": [1, 2]}\n";

  PK_ASSERT_EQ (parse (client, body, &json), PK_OK);
  PK_ASSERT_STR_EQ (pkJsonString (jnRoot (json), "id"), "\xc5\xbdofie");
  PK_ASSERT_EQ (jnCount (jnGet (jnRoot (json), "items")), 2u);
  jnDestroy (json);
  pkDestroy (client);
}

static PKVoid
testParseMalformed (void)
{
  PKClient *client = pkInit ();
  PKChar bodies[][32]
      = { "",     "null",          "[]",         "{",
          "{} x", "<html></html>", "{\"a\":01}", "{\"a\":\"\xff\"}" };

  for (PKSize i = 0; i < PK_COUNTOF (bodies); ++i)
    {
      JNJson *json = NULL;
      PK_ASSERT_EQ (parse (client, bodies[i], &json), PK_EDATA);
      PK_ASSERT (json == NULL);
      PK_ASSERT_STR_EQ (pkError (client)->message, "Malformed response");
    }

  // An answer without a body
  JNJson *json = NULL;
  PK_ASSERT_EQ (parse (client, NULL, &json), PK_EDATA);
  PK_ASSERT (json == NULL);
  pkDestroy (client);
}

static PKVoid
testExpect (void)
{
  PKClient *client = pkInit ();
  PKChar quoted[] = "{\"error\": \"no\", \"message\": \"Not yours\"}";
  PKChar second[] = "{\"message\": 5, \"title\": \"Gone\"}";
  PKChar html[] = "<html></html>";

  PKResponse response = respond (403, quoted);
  PK_ASSERT_EQ (pkExpect (client, &response, 403), PK_OK);
  PK_ASSERT_EQ (pkExpect (client, &response, 200), PK_EHTTP);
  PK_ASSERT_EQ (pkError (client)->code, 403);
  PK_ASSERT_STR_EQ (pkError (client)->message,
                    "Request failed with HTTP 403: Not yours");

  response = respond (404, second);
  PK_ASSERT_EQ (pkExpect (client, &response, 200), PK_EHTTP);
  PK_ASSERT_STR_EQ (pkError (client)->message,
                    "Request failed with HTTP 404: Gone");

  response = respond (401, html);
  PK_ASSERT_EQ (pkExpect (client, &response, 200), PK_EAUTH);
  PK_ASSERT_STR_EQ (pkError (client)->message, "Request failed with HTTP 401");
  pkDestroy (client);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Tests - Members
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static PKVoid
testMemberInt (void)
{
  PKClient *client = pkInit ();
  JNJson *json = NULL;
  PKChar body[] = "{\"a\": 12, \"b\": -1.9, \"c\": 3e9, \"d\": -3e9,"
                  " \"e\": \"12\", \"f\": null}";
  PK_ASSERT_EQ (parse (client, body, &json), PK_OK);
  const JNValue *root = jnRoot (json);

  PKInt value = 7;
  PK_ASSERT (pkJsonInt (root, "a", &value));
  PK_ASSERT_EQ (value, 12);
  PK_ASSERT (pkJsonInt (root, "b", &value));
  PK_ASSERT_EQ (value, -1);
  PK_ASSERT (pkJsonInt (root, "c", &value));
  PK_ASSERT_EQ (value, 2147483647);
  PK_ASSERT (pkJsonInt (root, "d", &value));
  PK_ASSERT_EQ (value, -2147483647 - 1);

  // Not a number: the value stays
  value = 7;
  PK_ASSERT (!pkJsonInt (root, "e", &value));
  PK_ASSERT (!pkJsonInt (root, "f", &value));
  PK_ASSERT (!pkJsonInt (root, "missing", &value));
  PK_ASSERT_EQ (value, 7);
  jnDestroy (json);
  pkDestroy (client);
}

static PKVoid
testMemberOthers (void)
{
  PKClient *client = pkInit ();
  JNJson *json = NULL;
  PKChar body[] = "{\"on\": true, \"one\": 1, \"text\": \"\"}";
  PK_ASSERT_EQ (parse (client, body, &json), PK_OK);
  const JNValue *root = jnRoot (json);

  PKBool value = PK_FALSE;
  PK_ASSERT (pkJsonBool (root, "on", &value));
  PK_ASSERT (value);
  PK_ASSERT (!pkJsonBool (root, "one", &value));
  PK_ASSERT (!pkJsonBool (root, "missing", &value));
  PK_ASSERT (value);

  PK_ASSERT_STR_EQ (pkJsonString (root, "text"), "");
  PK_ASSERT (pkJsonString (root, "one") == NULL);
  PK_ASSERT (pkJsonString (root, "missing") == NULL);
  PK_ASSERT (pkJsonString (NULL, "text") == NULL);
  jnDestroy (json);
  pkDestroy (client);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Main
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

int
main (void)
{
  PK_SUITE ("http - responses");
  PK_RUN (testParseObject);
  PK_RUN (testParseMalformed);
  PK_RUN (testExpect);

  PK_SUITE ("http - members");
  PK_RUN (testMemberInt);
  PK_RUN (testMemberOthers);

  PK_SUMMARY ();
}
