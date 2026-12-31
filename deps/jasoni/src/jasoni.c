/*
 * Jasoni Library - Small, minimal JSON reader and writer.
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

#include "jasoni.h"
#include "plat.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#define JN_CHUNK (4096)
#define JN_INDENT_MAX (16)
#define JN_DOUBLE_MAX (1.7976931348623157e308)

/* Objects with more members than this get an index sorted by name, so
 * neither looking up nor checking for repeated names is quadratic. */
#define JN_LINEAR_MAX (8)

/* A double is decided by at most 768 significant digits; of those beyond
 * it matters only whether one is not zero. Not more, because the C library
 * of Windows reads no further. */
#define JN_DIGITS_MAX (768)

/* An exponent this large is out of reach of any text's digits. */
#define JN_EXPONENT_MAX ((JNInt64)1000000000000000)

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Types - Private
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

struct JNValue
{
  union
  {
    const JNChar *text;   /* String, decoded, or number as written. */
    const JNValue *items; /* Array or object; see jnOrder(). */
  } data;
  const JNChar *name; /* Name of a member of an object, else NULL. */
  JNDword size;       /* Bytes, items, or the truth of a bool. */
  JNDword nameSize;
  JNByte type;
  JNBool nul; /* The string has a NUL inside. */
  JNBool nameNul;
};

/* Memory for the items of arrays and objects; the bytes follow. */
typedef struct JNBlock JNBlock;

struct JNBlock
{
  JNBlock *next;
  JNSize used;
  JNSize size;
};

/* An array or object being parsed. Its items wait on the document's stack,
 * from base on, until all are known. */
typedef struct JNFrame
{
  JNSize base;
  JNSize start; /* Offset of its bracket. */
  const JNChar *name;
  JNDword nameSize;
  JNBool nameNul;
  JNBool object;
} JNFrame;

struct JNJson
{
  JNDword flags;
  JNSize depthMax;
  JNSize sizeMax;
  JNValue root;
  JNChar *text; /* Strings and numbers, each with a NUL. */
  JNSize textCapacity;
  JNBlock *blocks;
  JNValue *stack;
  JNSize stackCapacity;
  JNFrame *frames;
  JNSize frameCapacity;
  JNError error;
};

typedef struct JNParser
{
  JNJson *json;
  const JNChar *text;
  JNSize size;
  JNSize at;
  JNChar *out; /* Next free byte of json->text. */
  JNSize count;
  JNSize depth;
} JNParser;

/* What the parser takes next. */
typedef enum JNExpect
{
  JN_XVALUE,
  JN_XITEM, /* First item, or the end of the array. */
  JN_XNAME,
  JN_XMEMBER, /* First name, or the end of the object. */
  JN_XNEXT    /* Comma or the end. */
} JNExpect;

/* A file being read by jnLoad(), with the errno of a failed read. */
typedef struct JNFileReader
{
  JNFile *file;
  JNInt code;
} JNFileReader;

/* A number taken apart: sign, digits with one point at most, exponent. */
typedef struct JNParts
{
  const JNChar *digits;
  JNSize size;
  JNInt64 exponent;
  JNBool negative;
} JNParts;

/* What a writer has open; bits of a byte. */
typedef enum JNOpen
{
  JN_OARRAY = 0,
  JN_OOBJECT = 1 << 0,
  JN_OFILLED = 1 << 1
} JNOpen;

struct JNWriter
{
  JNWriteFn write;
  JNVoid *user;
  JNDword indent;
  JNStatus status;
  JNBool named; /* A name waits for its value. */
  JNBool done;  /* The outermost value is complete. */
  JNChar *text;
  JNSize size;
  JNSize capacity;
  JNByte *open;
  JNSize depth;
  JNSize openCapacity;
};

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Errors
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static JNStatus
jnSucceed (JNJson *json)
{
  json->error.status = JN_OK;
  json->error.line = 0;
  json->error.column = 0;
  json->error.code = 0;
  json->error.message[0] = '\0';

  return JN_OK;
}

static JNStatus jnFail (JNJson *json, JNStatus status, const JNChar *fmt, ...)
    JN_PRINTF (3, 4);

static JNStatus
jnFail (JNJson *json, JNStatus status, const JNChar *fmt, ...)
{
  jnSucceed (json);
  json->error.status = status;

  JNVaList args;
  JN_VA_START (args, fmt);
  jnStrFormatV (json->error.message, sizeof (json->error.message), fmt, args);
  JN_VA_END (args);

  return status;
}

static JNStatus
jnFailMem (JNJson *json)
{
  return jnFail (json, JN_EMEM, "out of memory");
}

/* Records a failure at an offset of the text, as line and column. */
static JNStatus jnFailAt (JNParser *parser, JNStatus status, JNSize at,
                          const JNChar *fmt, ...) JN_PRINTF (4, 5);

static JNStatus
jnFailAt (JNParser *parser, JNStatus status, JNSize at, const JNChar *fmt, ...)
{
  JNChar text[JN_ERROR_MAX / 2];
  JNVaList args;
  JN_VA_START (args, fmt);
  jnStrFormatV (text, sizeof (text), fmt, args);
  JN_VA_END (args);

  JNSize line = 1;
  JNSize start = 0;
  for (JNSize i = 0; i < at; ++i)
    {
      if (parser->text[i] == '\n'
          || (parser->text[i] == '\r'
              && (i + 1 >= parser->size || parser->text[i + 1] != '\n')))
        {
          ++line;
          start = i + 1;
        }
    }

  // %zu is unknown to the msvcrt of MinGW, so the numbers go as %lu
  JNSize column = at - start + 1;
  jnFail (parser->json, status, "line %lu, column %lu: %s", (JNULong)line,
          (JNULong)column, text);
  parser->json->error.line = line;
  parser->json->error.column = column;

  return status;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Memory
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Makes room for at least needed items, doubling the capacity. */
static JNBool
jnGrow (JNVoid **items, JNSize *capacity, JNSize needed, JNSize size)
{
  if (needed <= *capacity)
    {
      return JN_TRUE;
    }

  JNSize maximum = (JNSize)-1 / size;
  JNSize next = *capacity ? *capacity : 8;
  while (next < needed)
    {
      if (next > maximum / 2)
        {
          return JN_FALSE;
        }
      next *= 2;
    }
  if (next > maximum)
    {
      return JN_FALSE;
    }

  JNVoid *grown = jnMemRealloc (*items, next * size);
  if (!grown)
    {
      return JN_FALSE;
    }

  *items = grown;
  *capacity = next;

  return JN_TRUE;
}

static JNVoid
jnBlocksFree (JNBlock *block)
{
  while (block)
    {
      JNBlock *next = block->next;
      jnMemFree (block);
      block = next;
    }
}

static JNBlock *
jnBlockAdd (JNJson *json, JNSize size)
{
  if (size > (JNSize)-1 - sizeof (JNBlock))
    {
      return NULL;
    }

  JNBlock *block = jnMemRealloc (NULL, sizeof (JNBlock) + size);
  if (block)
    {
      block->next = json->blocks;
      block->used = 0;
      block->size = size;
      json->blocks = block;
    }

  return block;
}

/* Empties the document. Memory that grew in pieces becomes one block, so a
 * stream of similar messages soon needs no more allocations. */
static JNVoid
jnClear (JNJson *json)
{
  json->root.type = JN_TNONE;

  JNSize total = 0;
  for (JNBlock *block = json->blocks; block; block = block->next)
    {
      total += block->size;
    }

  if (json->blocks && json->blocks->next)
    {
      jnBlocksFree (json->blocks);
      json->blocks = NULL;
      // Failing is fine: the parser asks again for what it needs
      jnBlockAdd (json, total);
    }
  if (json->blocks)
    {
      json->blocks->used = 0;
    }
}

/* Gets memory that lives as long as the parsed text. */
static JNVoid *
jnTake (JNJson *json, JNSize size)
{
  // Blocks hold pointers and smaller types only
  JNSize padding
      = (sizeof (JNVoid *) - size % sizeof (JNVoid *)) % sizeof (JNVoid *);
  if (size > (JNSize)-1 - padding)
    {
      return NULL;
    }
  size += padding;

  JNBlock *block = json->blocks;
  if (!block || block->size - block->used < size)
    {
      JNSize next = block ? block->size : JN_CHUNK / 2;
      next = next > (JNSize)-1 / 4 ? next : next * 2;
      block = jnBlockAdd (json, next > size ? next : size);
      if (!block)
        {
          return NULL;
        }
    }

  JNVoid *memory = (JNByte *)(block + 1) + block->used;
  block->used += size;

  return memory;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Text
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

static JNBool
jnDigit (JNChar c)
{
  return c >= '0' && c <= '9';
}

/* Measures the UTF-8 character at the start of a text: 1 to 4 bytes, or 0
 * when it is cut off, overlong, a surrogate or beyond U+10FFFF. */
static JNSize
jnUtf8 (const JNChar *text, JNSize size)
{
  const JNByte *s = (const JNByte *)text;
  JNByte low = 0x80;
  JNByte high = 0xBF;
  JNSize length;

  if (s[0] < 0x80)
    {
      return 1;
    }
  if (s[0] >= 0xC2 && s[0] <= 0xDF)
    {
      length = 2;
    }
  else if (s[0] >= 0xE0 && s[0] <= 0xEF)
    {
      length = 3;
      low = s[0] == 0xE0 ? 0xA0 : low;
      high = s[0] == 0xED ? 0x9F : high;
    }
  else if (s[0] >= 0xF0 && s[0] <= 0xF4)
    {
      length = 4;
      low = s[0] == 0xF0 ? 0x90 : low;
      high = s[0] == 0xF4 ? 0x8F : high;
    }
  else
    {
      return 0;
    }

  if (size < length || s[1] < low || s[1] > high)
    {
      return 0;
    }
  for (JNSize i = 2; i < length; ++i)
    {
      if (s[i] < 0x80 || s[i] > 0xBF)
        {
          return 0;
        }
    }

  return length;
}

/* Reads the four digits of a \u escape. */
static JNBool
jnHex (const JNChar *text, JNSize size, JNDword *out)
{
  JNDword value = 0;
  if (size < 4)
    {
      return JN_FALSE;
    }

  for (JNSize i = 0; i < 4; ++i)
    {
      JNChar c = text[i];
      JNInt digit;
      if (jnDigit (c))
        {
          digit = c - '0';
        }
      else if (c >= 'a' && c <= 'f')
        {
          digit = c - 'a' + 10;
        }
      else if (c >= 'A' && c <= 'F')
        {
          digit = c - 'A' + 10;
        }
      else
        {
          return JN_FALSE;
        }
      value = value * 16 + (JNDword)digit;
    }
  *out = value;

  return JN_TRUE;
}

/* Stores a character as UTF-8 and returns its length. */
static JNSize
jnEncode (JNChar *out, JNDword c)
{
  JNByte *s = (JNByte *)out;
  if (c < 0x80)
    {
      s[0] = (JNByte)c;
      return 1;
    }
  if (c < 0x800)
    {
      s[0] = (JNByte)(0xC0 | (c >> 6));
      s[1] = (JNByte)(0x80 | (c & 0x3F));
      return 2;
    }
  if (c < 0x10000)
    {
      s[0] = (JNByte)(0xE0 | (c >> 12));
      s[1] = (JNByte)(0x80 | ((c >> 6) & 0x3F));
      s[2] = (JNByte)(0x80 | (c & 0x3F));
      return 3;
    }

  s[0] = (JNByte)(0xF0 | (c >> 18));
  s[1] = (JNByte)(0x80 | ((c >> 12) & 0x3F));
  s[2] = (JNByte)(0x80 | ((c >> 6) & 0x3F));
  s[3] = (JNByte)(0x80 | (c & 0x3F));

  return 4;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Objects
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Compares names by bytes, a shorter one before its continuations. */
static JNInt
jnNameCompare (const JNChar *a, JNSize aSize, const JNChar *b, JNSize bSize)
{
  JNInt order = jnMemCompare (a, b, aSize < bSize ? aSize : bSize);

  return order ? order : (aSize > bSize) - (aSize < bSize);
}

/* Tells whether member a goes before member b in the index: by name, then
 * as written. */
static JNBool
jnBefore (const JNValue *items, JNDword a, JNDword b)
{
  JNInt order = jnNameCompare (items[a].name, items[a].nameSize, items[b].name,
                               items[b].nameSize);

  return order ? order < 0 : a < b;
}

static JNVoid
jnSift (const JNValue *items, JNDword *order, JNSize root, JNSize count)
{
  for (;;)
    {
      JNSize child = root * 2 + 1;
      if (child >= count)
        {
          return;
        }
      if (child + 1 < count
          && jnBefore (items, order[child], order[child + 1]))
        {
          ++child;
        }
      if (!jnBefore (items, order[root], order[child]))
        {
          return;
        }

      JNDword swap = order[root];
      order[root] = order[child];
      order[child] = swap;
      root = child;
    }
}

/* Sorts the index of an object. A heap sort: no input makes it slow, and it
 * needs neither memory nor recursion. */
static JNVoid
jnSort (const JNValue *items, JNDword *order, JNSize count)
{
  for (JNSize i = 0; i < count; ++i)
    {
      order[i] = (JNDword)i;
    }
  for (JNSize i = count / 2; i > 0; --i)
    {
      jnSift (items, order, i - 1, count);
    }
  for (JNSize i = count; i > 1; --i)
    {
      JNDword swap = order[0];
      order[0] = order[i - 1];
      order[i - 1] = swap;
      jnSift (items, order, 0, i - 1);
    }
}

/* Gets the index of an object with more than JN_LINEAR_MAX members, which
 * lies behind them. */
static const JNDword *
jnOrder (const JNValue *object)
{
  return (const JNDword *)(object->data.items + object->size);
}

/* Finds the first member whose name was there before; count when none. */
static JNSize
jnRepeated (const JNValue *object)
{
  const JNValue *items = object->data.items;
  JNSize count = object->size;
  JNSize found = count;

  if (count <= JN_LINEAR_MAX)
    {
      for (JNSize i = 1; i < count; ++i)
        {
          for (JNSize j = 0; j < i; ++j)
            {
              if (jnNameCompare (items[i].name, items[i].nameSize,
                                 items[j].name, items[j].nameSize)
                  == 0)
                {
                  return i;
                }
            }
        }
      return count;
    }

  const JNDword *order = jnOrder (object);
  for (JNSize i = 1; i < count; ++i)
    {
      const JNValue *a = &items[order[i - 1]];
      const JNValue *b = &items[order[i]];
      if (order[i] < found
          && jnNameCompare (a->name, a->nameSize, b->name, b->nameSize) == 0)
        {
          found = order[i];
        }
    }

  return found;
}

/* Finds the name of a member (not the first) in the text of an object that
 * was parsed already. */
static JNSize
jnNameOffset (const JNParser *parser, JNSize start, JNSize member)
{
  JNSize depth = 0;
  JNSize at = start + 1;
  for (; member || parser->text[at] != '"'; ++at)
    {
      JNChar c = parser->text[at];
      if (c == '"')
        {
          for (++at; parser->text[at] != '"'; ++at)
            {
              at += parser->text[at] == '\\';
            }
        }
      else if (c == '{' || c == '[')
        {
          ++depth;
        }
      else if (c == '}' || c == ']')
        {
          --depth;
        }
      else if (c == ',' && !depth)
        {
          --member;
        }
    }

  return at;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Parser
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Adds a finished value to the innermost array or object. */
static JNStatus
jnPush (JNParser *parser, JNValue value)
{
  JNJson *json = parser->json;
  value.name = NULL;
  value.nameSize = 0;
  value.nameNul = JN_FALSE;

  if (!parser->depth)
    {
      json->root = value;
      return JN_OK;
    }

  const JNFrame *frame = &json->frames[parser->depth - 1];
  if (frame->object)
    {
      value.name = frame->name;
      value.nameSize = frame->nameSize;
      value.nameNul = frame->nameNul;
    }

  if (!jnGrow ((JNVoid **)&json->stack, &json->stackCapacity,
               parser->count + 1, sizeof (*json->stack)))
    {
      return jnFailMem (json);
    }
  json->stack[parser->count++] = value;

  return JN_OK;
}

static JNStatus
jnOpen (JNParser *parser, JNBool object)
{
  JNJson *json = parser->json;
  if (parser->depth >= json->depthMax)
    {
      return jnFailAt (parser, JN_ELIMIT, parser->at,
                       "nested deeper than %lu levels",
                       (JNULong)json->depthMax);
    }
  if (!jnGrow ((JNVoid **)&json->frames, &json->frameCapacity,
               parser->depth + 1, sizeof (*json->frames)))
    {
      return jnFailMem (json);
    }

  JNFrame *frame = &json->frames[parser->depth++];
  frame->base = parser->count;
  frame->start = parser->at++;
  frame->name = NULL;
  frame->nameSize = 0;
  frame->nameNul = JN_FALSE;
  frame->object = object;

  return JN_OK;
}

/* Ends the innermost array or object: its items move from the stack to
 * their final place, one behind the other. */
static JNStatus
jnClose (JNParser *parser)
{
  JNJson *json = parser->json;
  const JNFrame *frame = &json->frames[parser->depth - 1];
  JNSize count = parser->count - frame->base;
  JNBool sorted = frame->object && count > JN_LINEAR_MAX;
  JNSize each = sizeof (JNValue) + (sorted ? sizeof (JNDword) : 0);

  JNValue value;
  value.data.items = NULL;
  value.size = (JNDword)count;
  value.type = frame->object ? JN_TOBJECT : JN_TARRAY;
  value.nul = JN_FALSE;

  if (count)
    {
      JNValue *items
          = count > (JNSize)-1 / each ? NULL : jnTake (json, count * each);
      if (!items)
        {
          return jnFailMem (json);
        }
      jnMemCopy (items, json->stack + frame->base, count * sizeof (*items));
      value.data.items = items;
      if (sorted)
        {
          jnSort (items, (JNDword *)(items + count), count);
        }
    }

  if (frame->object && !(json->flags & JN_FDUPLICATE))
    {
      JNSize member = jnRepeated (&value);
      if (member < count)
        {
          return jnFailAt (parser, JN_EDUPLICATE,
                           jnNameOffset (parser, frame->start, member),
                           "name used before in this object");
        }
    }

  parser->count = frame->base;
  --parser->depth;
  ++parser->at;

  return jnPush (parser, value);
}

/* Decodes the escape after a backslash. */
static JNStatus
jnParseEscape (JNParser *parser, JNBool *nul)
{
  JNSize start = parser->at - 1;
  JNChar c = parser->at < parser->size ? parser->text[parser->at++] : '\0';
  switch (c)
    {
    case '"':
    case '\\':
    case '/':
      *parser->out++ = c;
      return JN_OK;
    case 'b':
      *parser->out++ = '\b';
      return JN_OK;
    case 'f':
      *parser->out++ = '\f';
      return JN_OK;
    case 'n':
      *parser->out++ = '\n';
      return JN_OK;
    case 'r':
      *parser->out++ = '\r';
      return JN_OK;
    case 't':
      *parser->out++ = '\t';
      return JN_OK;
    case 'u':
      break;
    default:
      return jnFailAt (parser, JN_ESYNTAX, start, "unknown escape");
    }

  JNDword code;
  if (!jnHex (parser->text + parser->at, parser->size - parser->at, &code))
    {
      return jnFailAt (parser, JN_ESYNTAX, start,
                       "expected four hexadecimal digits after \\u");
    }
  parser->at += 4;

  if (code >= 0xD800 && code <= 0xDFFF)
    {
      JNDword second = 0;
      if (code >= 0xDC00 || parser->size - parser->at < 6
          || parser->text[parser->at] != '\\'
          || parser->text[parser->at + 1] != 'u'
          || !jnHex (parser->text + parser->at + 2, 4, &second)
          || second < 0xDC00 || second > 0xDFFF)
        {
          return jnFailAt (parser, JN_ESYNTAX, start,
                           "half of a surrogate pair");
        }
      parser->at += 6;
      code = 0x10000 + ((code - 0xD800) << 10) + (second - 0xDC00);
    }

  *nul = *nul || !code;
  parser->out += jnEncode (parser->out, code);

  return JN_OK;
}

/* Decodes the string at the current quote. It takes no more room than in
 * the text: the NUL fits into the space of the quotes. */
static JNStatus
jnParseString (JNParser *parser, const JNChar **text, JNDword *size,
               JNBool *nul)
{
  JNSize start = parser->at++;
  JNChar *first = parser->out;
  *nul = JN_FALSE;

  for (;;)
    {
      if (parser->at >= parser->size)
        {
          return jnFailAt (parser, JN_ESYNTAX, start, "string without an end");
        }

      const JNChar *source = parser->text + parser->at;
      if (*source == '"')
        {
          break;
        }
      if (*source == '\\')
        {
          ++parser->at;
          JNStatus status = jnParseEscape (parser, nul);
          if (status != JN_OK)
            {
              return status;
            }
          continue;
        }
      if ((JNByte)*source < 0x20)
        {
          return jnFailAt (parser, JN_ESYNTAX, parser->at,
                           "control character in a string, expected \\u%04x",
                           (JNDword)(JNByte)*source);
        }

      JNSize length = jnUtf8 (source, parser->size - parser->at);
      if (!length)
        {
          return jnFailAt (parser, JN_ESYNTAX, parser->at, "not valid UTF-8");
        }
      parser->at += length;
      for (; length; --length)
        {
          *parser->out++ = *source++;
        }
    }

  ++parser->at;
  *text = first;
  *size = (JNDword)(parser->out - first);
  *parser->out++ = '\0';

  return JN_OK;
}

/* Measures the number at the start of a text; 0 when there is none, with
 * the reason. Stops where the number ends or goes wrong. */
static JNSize
jnMeasure (const JNChar *text, JNSize size, JNSize *at, const JNChar **reason)
{
  JNSize i = size && text[0] == '-';
  *reason = "expected a digit";

  if (i < size && text[i] == '0')
    {
      ++i;
      if (i < size && jnDigit (text[i]))
        {
          *at = i - 1;
          *reason = "a number cannot start with 0";
          return 0;
        }
    }
  else
    {
      JNSize first = i;
      while (i < size && jnDigit (text[i]))
        {
          ++i;
        }
      if (i == first)
        {
          *at = i;
          return 0;
        }
    }

  if (i < size && text[i] == '.')
    {
      JNSize first = ++i;
      while (i < size && jnDigit (text[i]))
        {
          ++i;
        }
      if (i == first)
        {
          *at = i;
          return 0;
        }
    }

  if (i < size && (text[i] == 'e' || text[i] == 'E'))
    {
      ++i;
      i += i < size && (text[i] == '+' || text[i] == '-');
      JNSize first = i;
      while (i < size && jnDigit (text[i]))
        {
          ++i;
        }
      if (i == first)
        {
          *at = i;
          return 0;
        }
    }

  return i;
}

/* Copies the number at the current position. What follows it, a comma, a
 * bracket or the end of the text, makes room for its NUL. */
static JNStatus
jnParseNumber (JNParser *parser, JNValue *value)
{
  const JNChar *source = parser->text + parser->at;
  const JNChar *reason;
  JNSize bad = 0;
  JNSize size = jnMeasure (source, parser->size - parser->at, &bad, &reason);
  if (!size)
    {
      return jnFailAt (parser, JN_ESYNTAX, parser->at + bad, "%s", reason);
    }

  jnMemCopy (parser->out, source, size);
  parser->out[size] = '\0';
  value->type = JN_TNUMBER;
  value->data.text = parser->out;
  value->size = (JNDword)size;
  parser->out += size + 1;
  parser->at += size;

  return JN_OK;
}

static JNBool
jnParseWord (JNParser *parser, const JNChar *word)
{
  JNSize size = jnStrLen (word);
  if (parser->size - parser->at < size
      || jnMemCompare (parser->text + parser->at, word, size) != 0)
    {
      return JN_FALSE;
    }
  parser->at += size;

  return JN_TRUE;
}

/* Parses a value other than an array or object. */
static JNStatus
jnParseScalar (JNParser *parser)
{
  JNValue value;
  value.data.text = NULL;
  value.size = 0;
  value.nul = JN_FALSE;

  JNChar c = parser->text[parser->at];
  JNStatus status = JN_OK;
  if (c == '"')
    {
      value.type = JN_TSTRING;
      status
          = jnParseString (parser, &value.data.text, &value.size, &value.nul);
    }
  else if (c == '-' || jnDigit (c))
    {
      status = jnParseNumber (parser, &value);
    }
  else if (jnParseWord (parser, "null"))
    {
      value.type = JN_TNULL;
    }
  else if (jnParseWord (parser, "true"))
    {
      value.type = JN_TBOOL;
      value.size = 1;
    }
  else if (jnParseWord (parser, "false"))
    {
      value.type = JN_TBOOL;
    }
  else
    {
      return jnFailAt (parser, JN_ESYNTAX, parser->at, "expected a value");
    }

  return status == JN_OK ? jnPush (parser, value) : status;
}

/* Parses a member's name with its colon. */
static JNStatus
jnParseName (JNParser *parser)
{
  JNFrame *frame = &parser->json->frames[parser->depth - 1];
  JNStatus status = jnParseString (parser, &frame->name, &frame->nameSize,
                                   &frame->nameNul);
  if (status != JN_OK)
    {
      return status;
    }

  while (parser->at < parser->size
         && (parser->text[parser->at] == ' '
             || parser->text[parser->at] == '\t'
             || parser->text[parser->at] == '\n'
             || parser->text[parser->at] == '\r'))
    {
      ++parser->at;
    }
  if (parser->at >= parser->size || parser->text[parser->at] != ':')
    {
      return jnFailAt (parser, JN_ESYNTAX, parser->at, "expected ':'");
    }
  ++parser->at;

  return JN_OK;
}

/* Parses the whole text without recursion, so its nesting costs no stack. */
static JNStatus
jnParseText (JNParser *parser)
{
  JNExpect expect = JN_XVALUE;
  for (;;)
    {
      JNChar c = '\0';
      for (; parser->at < parser->size; ++parser->at)
        {
          c = parser->text[parser->at];
          if (c != ' ' && c != '\t' && c != '\n' && c != '\r')
            {
              break;
            }
        }

      JNBool object
          = parser->depth && parser->json->frames[parser->depth - 1].object;
      if (parser->at >= parser->size)
        {
          if (expect == JN_XNEXT && !parser->depth)
            {
              return JN_OK;
            }
          return jnFailAt (parser, JN_ESYNTAX, parser->at,
                           parser->size ? "the text ends too early"
                                        : "the text is empty");
        }

      JNStatus status;
      if ((expect == JN_XITEM && c == ']')
          || (expect == JN_XMEMBER && c == '}')
          || (expect == JN_XNEXT && parser->depth
              && c == (object ? '}' : ']')))
        {
          status = jnClose (parser);
          expect = JN_XNEXT;
        }
      else if (expect == JN_XNEXT)
        {
          if (!parser->depth)
            {
              return jnFailAt (parser, JN_ESYNTAX, parser->at,
                               "text after the end of the value");
            }
          if (c != ',')
            {
              return jnFailAt (parser, JN_ESYNTAX, parser->at,
                               "expected ',' or '%c'", object ? '}' : ']');
            }
          ++parser->at;
          status = JN_OK;
          expect = object ? JN_XNAME : JN_XVALUE;
        }
      else if (expect == JN_XNAME || expect == JN_XMEMBER)
        {
          if (c != '"')
            {
              return jnFailAt (parser, JN_ESYNTAX, parser->at,
                               "expected a name in double quotes");
            }
          status = jnParseName (parser);
          expect = JN_XVALUE;
        }
      else if (c == '{' || c == '[')
        {
          status = jnOpen (parser, c == '{');
          expect = c == '{' ? JN_XMEMBER : JN_XITEM;
        }
      else
        {
          status = jnParseScalar (parser);
          expect = JN_XNEXT;
        }

      if (status != JN_OK)
        {
          return status;
        }
    }
}

/* Reads a stream to its end into a new buffer. */
static JNStatus
jnSlurp (JNJson *json, JNReadFn read, JNVoid *user, JNChar **text,
         JNSize *size)
{
  JNSize capacity = 0;
  for (;;)
    {
      if (*size > json->sizeMax)
        {
          return jnFail (json, JN_ELIMIT, "text longer than %lu bytes",
                         (JNULong)json->sizeMax);
        }
      if (!jnGrow ((JNVoid **)text, &capacity, *size + JN_CHUNK, 1))
        {
          return jnFailMem (json);
        }

      JNSize wanted = capacity - *size;
      JNSize got = read (user, *text + *size, wanted);
      if (got == JN_READ_ERROR || got > wanted)
        {
          return jnFail (json, JN_EIO, "read failed");
        }
      if (!got)
        {
          return JN_OK;
        }
      *size += got;
    }
}

static JNSize
jnFileReadIn (JNVoid *user, JNChar *data, JNSize size)
{
  JNFileReader *reader = user;
  JNSize got = jnFileRead (reader->file, data, size);
  if (got < size && jnFileFailed (reader->file))
    {
      reader->code = jnSysError ();
      return JN_READ_ERROR;
    }

  return got;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Document
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

JNJson *
jnInit (JNDword flags)
{
  if (flags & ~(JNDword)JN_FDUPLICATE)
    {
      return NULL;
    }

  JNJson *json = jnMemZalloc (sizeof (*json));
  if (json)
    {
      json->flags = flags;
      json->depthMax = JN_DEPTH_DEFAULT;
      json->sizeMax = JN_SIZE_DEFAULT;
    }

  return json;
}

JNVoid
jnDestroy (JNJson *json)
{
  if (!json)
    {
      return;
    }

  jnBlocksFree (json->blocks);
  jnMemFree (json->text);
  jnMemFree (json->stack);
  jnMemFree (json->frames);
  jnMemFree (json);
}

const JNError *
jnError (const JNJson *json)
{
  static const JNError none = { JN_EARG, 0, 0, 0, "no document" };

  return json ? &json->error : &none;
}

const JNChar *
jnStatusText (JNStatus status)
{
  switch (status)
    {
    case JN_OK:
      return "success";
    case JN_EARG:
      return "invalid argument";
    case JN_EMEM:
      return "out of memory";
    case JN_EIO:
      return "input or output failed";
    case JN_ESYNTAX:
      return "not valid JSON";
    case JN_EDUPLICATE:
      return "repeated name";
    case JN_ELIMIT:
      return "limit exceeded";
    case JN_ETYPE:
      return "value missing or of another type";
    case JN_ERANGE:
      return "number does not fit";
    }

  return "unknown status";
}

JNStatus
jnSetLimits (JNJson *json, JNSize depth, JNSize size)
{
  if (!json)
    {
      return JN_EARG;
    }
  if (!depth || depth > JN_DEPTH_MAX || !size || size > JN_SIZE_MAX)
    {
      return jnFail (json, JN_EARG, "limit out of range");
    }

  json->depthMax = depth;
  json->sizeMax = size;

  return jnSucceed (json);
}

JNStatus
jnParse (JNJson *json, const JNChar *text, JNSize size)
{
  if (!json)
    {
      return JN_EARG;
    }

  jnClear (json);
  if (!text && size)
    {
      return jnFail (json, JN_EARG, "no text");
    }
  if (size > json->sizeMax)
    {
      return jnFail (json, JN_ELIMIT, "text longer than %lu bytes",
                     (JNULong)json->sizeMax);
    }

  // Decoded, no string or number needs more room than in the text
  if (size + 1 > json->textCapacity)
    {
      JNChar *grown = jnMemRealloc (json->text, size + 1);
      if (!grown)
        {
          return jnFailMem (json);
        }
      json->text = grown;
      json->textCapacity = size + 1;
    }

  JNParser parser = { json, text, size, 0, json->text, 0, 0 };
  JNStatus status = jnParseText (&parser);
  if (status != JN_OK)
    {
      json->root.type = JN_TNONE;
      return status;
    }

  return jnSucceed (json);
}

JNStatus
jnRead (JNJson *json, JNReadFn read, JNVoid *user)
{
  if (!json)
    {
      return JN_EARG;
    }

  jnClear (json);
  if (!read)
    {
      return jnFail (json, JN_EARG, "no read function");
    }

  JNChar *text = NULL;
  JNSize size = 0;
  JNStatus status = jnSlurp (json, read, user, &text, &size);
  if (status == JN_OK)
    {
      status = jnParse (json, text, size);
    }
  jnMemFree (text);

  return status;
}

JNStatus
jnLoad (JNJson *json, const JNChar *path)
{
  if (!json)
    {
      return JN_EARG;
    }

  jnClear (json);
  if (!path)
    {
      return jnFail (json, JN_EARG, "no path");
    }

  JNFileReader reader = { jnFileOpen (path, JN_FALSE), 0 };
  JNStatus status = JN_EIO;
  if (!reader.file)
    {
      reader.code = jnSysError ();
    }
  else
    {
      status = jnRead (json, jnFileReadIn, &reader);
      jnFileClose (reader.file);
    }

  if (status == JN_EIO)
    {
      jnFail (json, JN_EIO, "%s: %s", path, jnSysErrorText (reader.code));
      json->error.code = reader.code;
    }

  return status;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Values
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Hands out a text; one with a NUL inside only together with its size. */
static const JNChar *
jnText (const JNChar *text, JNDword length, JNBool nul, JNSize *size)
{
  if (size)
    {
      *size = length;
    }

  return nul && !size ? NULL : text;
}

const JNValue *
jnRoot (const JNJson *json)
{
  return json && json->root.type != JN_TNONE ? &json->root : NULL;
}

JNType
jnType (const JNValue *value)
{
  return value ? (JNType)value->type : JN_TNONE;
}

JNSize
jnCount (const JNValue *value)
{
  return jnType (value) == JN_TARRAY || jnType (value) == JN_TOBJECT
             ? value->size
             : 0;
}

const JNValue *
jnAt (const JNValue *value, JNSize index)
{
  return index < jnCount (value) ? &value->data.items[index] : NULL;
}

const JNValue *
jnGet (const JNValue *value, const JNChar *name)
{
  if (jnType (value) != JN_TOBJECT || !name)
    {
      return NULL;
    }

  const JNValue *items = value->data.items;
  JNSize size = jnStrLen (name);
  if (value->size <= JN_LINEAR_MAX)
    {
      for (JNSize i = value->size; i > 0; --i)
        {
          const JNValue *item = &items[i - 1];
          if (jnNameCompare (item->name, item->nameSize, name, size) == 0)
            {
              return item;
            }
        }
      return NULL;
    }

  // The last entry that does not sort after the name
  const JNDword *order = jnOrder (value);
  JNSize low = 0;
  JNSize high = value->size;
  while (low < high)
    {
      JNSize middle = low + (high - low) / 2;
      const JNValue *item = &items[order[middle]];
      if (jnNameCompare (item->name, item->nameSize, name, size) <= 0)
        {
          low = middle + 1;
        }
      else
        {
          high = middle;
        }
    }
  if (!low)
    {
      return NULL;
    }

  const JNValue *item = &items[order[low - 1]];

  return jnNameCompare (item->name, item->nameSize, name, size) == 0 ? item
                                                                     : NULL;
}

const JNChar *
jnName (const JNValue *value, JNSize index, JNSize *size)
{
  if (size)
    {
      *size = 0;
    }
  if (jnType (value) != JN_TOBJECT || index >= value->size)
    {
      return NULL;
    }

  const JNValue *item = &value->data.items[index];

  return jnText (item->name, item->nameSize, item->nameNul, size);
}

const JNChar *
jnString (const JNValue *value, JNSize *size)
{
  if (size)
    {
      *size = 0;
    }

  return jnType (value) == JN_TSTRING
             ? jnText (value->data.text, value->size, value->nul, size)
             : NULL;
}

const JNChar *
jnNumber (const JNValue *value)
{
  return jnType (value) == JN_TNUMBER ? value->data.text : NULL;
}

JNStatus
jnBool (const JNValue *value, JNBool *out)
{
  if (!out)
    {
      return JN_EARG;
    }
  if (jnType (value) != JN_TBOOL)
    {
      return JN_ETYPE;
    }
  *out = value->size != 0;

  return JN_OK;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Numbers
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Takes apart a number, or a string that is one. */
static JNBool
jnSplit (const JNValue *value, JNBool strings, JNParts *parts)
{
  JNSize bad;
  const JNChar *reason;
  if (jnType (value) != JN_TNUMBER
      && !(strings && jnType (value) == JN_TSTRING
           && jnMeasure (value->data.text, value->size, &bad, &reason)
                  == value->size
           && value->size))
    {
      return JN_FALSE;
    }

  const JNChar *text = value->data.text;
  parts->negative = *text == '-';
  parts->digits = text + parts->negative;
  parts->exponent = 0;

  const JNChar *end = parts->digits;
  while (jnDigit (*end) || *end == '.')
    {
      ++end;
    }
  parts->size = (JNSize)(end - parts->digits);

  if (*end)
    {
      JNBool negative = *++end == '-';
      end += *end == '-' || *end == '+';
      for (; *end && parts->exponent < JN_EXPONENT_MAX; ++end)
        {
          parts->exponent = parts->exponent * 10 + (*end - '0');
        }
      parts->exponent = negative ? -parts->exponent : parts->exponent;
    }

  return JN_TRUE;
}

/* Gets a number times ten to the power of decimals, when that is whole. */
static JNStatus
jnScale (const JNParts *parts, JNDword decimals, JNInt64 *out)
{
  // The number is its digits, read as one integer, times ten to this
  JNInt64 shift = parts->exponent + (JNInt64)decimals;
  JNBool fraction = JN_FALSE;
  JNBool zero = JN_TRUE;
  for (JNSize i = 0; i < parts->size; ++i)
    {
      shift -= fraction;
      fraction = fraction || parts->digits[i] == '.';
      zero = zero && (parts->digits[i] == '0' || parts->digits[i] == '.');
    }
  if (zero)
    {
      *out = 0;
      return JN_OK;
    }

  // Digits right of the last place have to be zeros
  JNSize size = parts->size;
  for (; shift < 0 && size; --size)
    {
      if (parts->digits[size - 1] == '.')
        {
          continue;
        }
      if (parts->digits[size - 1] != '0')
        {
          return JN_ERANGE;
        }
      ++shift;
    }

  // Negative while adding up, as there is one more negative number
  JNInt64 result = 0;
  JNSize i = 0;
  while (i < size || shift > 0)
    {
      JNInt digit = 0;
      if (i < size)
        {
          JNChar c = parts->digits[i++];
          if (c == '.')
            {
              continue;
            }
          digit = c - '0';
        }
      else
        {
          --shift;
        }

      if (result < (INT64_MIN + digit) / 10)
        {
          return JN_ERANGE;
        }
      result = result * 10 - digit;
    }

  if (!parts->negative)
    {
      if (result == INT64_MIN)
        {
          return JN_ERANGE;
        }
      result = -result;
    }
  *out = result;

  return JN_OK;
}

/* Gets the nearest double. The digits go to the C library as one integer
 * with an exponent, because its decimal point depends on the locale. */
static JNDouble
jnNearest (const JNParts *parts)
{
  JNChar text[JN_DIGITS_MAX + 32];
  JNSize size = 0;
  JNInt64 exponent = parts->exponent;
  JNBool fraction = JN_FALSE;
  JNBool rest = JN_FALSE;

  text[size++] = parts->negative ? '-' : '+';
  for (JNSize i = 0; i < parts->size; ++i)
    {
      JNChar c = parts->digits[i];
      if (c == '.')
        {
          fraction = JN_TRUE;
        }
      else if (size > JN_DIGITS_MAX)
        {
          rest = rest || c != '0';
          exponent += !fraction;
        }
      else
        {
          if (size > 1 || c != '0')
            {
              text[size++] = c;
            }
          exponent -= fraction;
        }
    }
  /* A number half way between two doubles has 0 or 5 as its last digit here.
   * Raised by one, it is on the same side as with all its digits. */
  if (rest && (text[size - 1] == '0' || text[size - 1] == '5'))
    {
      ++text[size - 1];
    }
  if (size == 1)
    {
      text[size++] = '0';
      exponent = 0;
    }

  exponent = exponent > 99999 ? 99999 : exponent;
  exponent = exponent < -99999 ? -99999 : exponent;
  jnStrFormat (text + size, sizeof (text) - size, "e%d", (JNInt)exponent);

  return jnStrToDouble (text);
}

JNStatus
jnInt (const JNValue *value, JNInt64 *out)
{
  JNParts parts;
  if (!out)
    {
      return JN_EARG;
    }

  return jnSplit (value, JN_FALSE, &parts) ? jnScale (&parts, 0, out)
                                           : JN_ETYPE;
}

JNStatus
jnDecimal (const JNValue *value, JNDword decimals, JNInt64 *out)
{
  JNParts parts;
  if (!out || decimals > JN_DECIMALS_MAX)
    {
      return JN_EARG;
    }

  return jnSplit (value, JN_TRUE, &parts) ? jnScale (&parts, decimals, out)
                                          : JN_ETYPE;
}

JNStatus
jnDouble (const JNValue *value, JNDouble *out)
{
  JNParts parts;
  if (!out)
    {
      return JN_EARG;
    }
  if (!jnSplit (value, JN_TRUE, &parts))
    {
      return JN_ETYPE;
    }

  JNDouble result = jnNearest (&parts);
  if (result > JN_DOUBLE_MAX || result < -JN_DOUBLE_MAX)
    {
      return JN_ERANGE;
    }
  *out = result;

  return JN_OK;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Writer
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/* Notes the first error of a writer; all calls end with its status. */
static JNStatus
jnWriterFail (JNWriter *writer, JNStatus status)
{
  if (writer->status == JN_OK)
    {
      writer->status = status;
    }

  return writer->status;
}

/* Hands the collected text to the write function. */
static JNVoid
jnFlush (JNWriter *writer)
{
  if (!writer->write || !writer->size || writer->status != JN_OK)
    {
      return;
    }
  if (writer->write (writer->user, writer->text, writer->size) != writer->size)
    {
      jnWriterFail (writer, JN_EIO);
    }
  writer->size = 0;
}

/* Adds text as it is. */
static JNVoid
jnPut (JNWriter *writer, const JNChar *text, JNSize size)
{
  if (writer->status != JN_OK)
    {
      return;
    }
  // One byte stays free for the NUL of jnWriterText()
  if (size >= (JNSize)-1 - writer->size
      || !jnGrow ((JNVoid **)&writer->text, &writer->capacity,
                  writer->size + size + 1, 1))
    {
      jnWriterFail (writer, JN_EMEM);
      return;
    }

  jnMemCopy (writer->text + writer->size, text, size);
  writer->size += size;
  if (writer->size >= JN_CHUNK)
    {
      jnFlush (writer);
    }
}

/* Starts a line at the current level, when the text has lines at all. */
static JNVoid
jnBreak (JNWriter *writer)
{
  static const JNChar spaces[] = "                ";
  if (!writer->indent)
    {
      return;
    }

  jnPut (writer, "\n", 1);
  for (JNSize i = 0; i < writer->depth; ++i)
    {
      jnPut (writer, spaces, writer->indent);
    }
}

/* Puts what goes before an item or a name. */
static JNVoid
jnSeparate (JNWriter *writer)
{
  JNByte *open = &writer->open[writer->depth - 1];
  if (*open & JN_OFILLED)
    {
      jnPut (writer, ",", 1);
    }
  *open |= JN_OFILLED;
  jnBreak (writer);
}

/* Checks that a value may come now, and puts what goes before it. */
static JNStatus
jnBegin (JNWriter *writer)
{
  if (!writer)
    {
      return JN_EARG;
    }
  if (writer->status != JN_OK)
    {
      return writer->status;
    }

  if (!writer->depth)
    {
      if (writer->done)
        {
          return jnWriterFail (writer, JN_EARG);
        }
      writer->done = JN_TRUE;
    }
  else if (writer->open[writer->depth - 1] & JN_OOBJECT)
    {
      if (!writer->named)
        {
          return jnWriterFail (writer, JN_EARG);
        }
      writer->named = JN_FALSE;
    }
  else
    {
      jnSeparate (writer);
    }

  return writer->status;
}

/* Puts a string in quotes with its escapes. */
static JNVoid
jnQuote (JNWriter *writer, const JNChar *text, JNSize size)
{
  if (!size)
    {
      jnPut (writer, "\"\"", 2); // The text may be NULL.
      return;
    }

  jnPut (writer, "\"", 1);
  JNSize start = 0;
  JNSize at = 0;
  while (at < size)
    {
      JNByte c = (JNByte)text[at];
      if (c >= 0x20 && c != '"' && c != '\\')
        {
          JNSize length = jnUtf8 (text + at, size - at);
          if (!length)
            {
              jnWriterFail (writer, JN_ESYNTAX);
              return;
            }
          at += length;
          continue;
        }

      JNChar escape[8];
      const JNChar *letter = "\"\"\\\\\bb\ff\nn\rr\tt";
      while (*letter && (JNByte)*letter != c)
        {
          letter += 2;
        }
      if (*letter)
        {
          escape[0] = '\\';
          escape[1] = letter[1];
          escape[2] = '\0';
        }
      else
        {
          jnStrFormat (escape, sizeof (escape), "\\u%04x", (JNDword)c);
        }

      jnPut (writer, text + start, at - start);
      jnPut (writer, escape, jnStrLen (escape));
      start = ++at;
    }
  jnPut (writer, text + start, size - start);
  jnPut (writer, "\"", 1);
}

static JNStatus
jnWriteText (JNWriter *writer, const JNChar *text, JNSize size)
{
  if (jnBegin (writer) == JN_OK)
    {
      jnPut (writer, text, size);
    }

  return writer ? writer->status : JN_EARG;
}

static JNStatus
jnWriteOpen (JNWriter *writer, JNOpen open)
{
  JNStatus status = jnBegin (writer);
  if (status != JN_OK)
    {
      return status;
    }
  if (!jnGrow ((JNVoid **)&writer->open, &writer->openCapacity,
               writer->depth + 1, 1))
    {
      return jnWriterFail (writer, JN_EMEM);
    }

  writer->open[writer->depth++] = (JNByte)open;
  jnPut (writer, open == JN_OOBJECT ? "{" : "[", 1);

  return writer->status;
}

JNWriter *
jnWriterInit (JNWriteFn write, JNVoid *user, JNDword indent)
{
  JNWriter *writer = jnMemZalloc (sizeof (*writer));
  if (writer)
    {
      writer->write = write;
      writer->user = user;
      writer->indent = indent < JN_INDENT_MAX ? indent : JN_INDENT_MAX;
    }

  return writer;
}

JNVoid
jnWriterDestroy (JNWriter *writer)
{
  if (!writer)
    {
      return;
    }

  jnMemFree (writer->text);
  jnMemFree (writer->open);
  jnMemFree (writer);
}

JNStatus
jnWriterFinish (JNWriter *writer)
{
  if (!writer)
    {
      return JN_EARG;
    }
  if (writer->status == JN_OK && (writer->depth || !writer->done))
    {
      return JN_EARG;
    }
  jnFlush (writer);

  return writer->status;
}

const JNChar *
jnWriterText (const JNWriter *writer, JNSize *size)
{
  if (size)
    {
      *size = 0;
    }
  if (!writer || writer->write || writer->status != JN_OK || writer->depth
      || !writer->done)
    {
      return NULL;
    }

  if (size)
    {
      *size = writer->size;
    }
  writer->text[writer->size] = '\0';

  return writer->text;
}

JNVoid
jnWriterReset (JNWriter *writer)
{
  if (!writer)
    {
      return;
    }

  writer->status = JN_OK;
  writer->named = JN_FALSE;
  writer->done = JN_FALSE;
  writer->size = 0;
  writer->depth = 0;
}

JNStatus
jnWriteObject (JNWriter *writer)
{
  return jnWriteOpen (writer, JN_OOBJECT);
}

JNStatus
jnWriteArray (JNWriter *writer)
{
  return jnWriteOpen (writer, JN_OARRAY);
}

JNStatus
jnWriteEnd (JNWriter *writer)
{
  if (!writer)
    {
      return JN_EARG;
    }
  if (writer->status != JN_OK)
    {
      return writer->status;
    }
  if (!writer->depth || writer->named)
    {
      return jnWriterFail (writer, JN_EARG);
    }

  JNByte open = writer->open[--writer->depth];
  if (open & JN_OFILLED)
    {
      jnBreak (writer);
    }
  jnPut (writer, open & JN_OOBJECT ? "}" : "]", 1);

  return writer->status;
}

/* Writes a member's name of a given size. */
static JNStatus
jnWriteMember (JNWriter *writer, const JNChar *name, JNSize size)
{
  if (writer->status != JN_OK)
    {
      return writer->status;
    }
  if (!writer->depth || !(writer->open[writer->depth - 1] & JN_OOBJECT)
      || writer->named)
    {
      return jnWriterFail (writer, JN_EARG);
    }

  jnSeparate (writer);
  jnQuote (writer, name, size);
  jnPut (writer, ": ", writer->indent ? 2 : 1);
  writer->named = JN_TRUE;

  return writer->status;
}

JNStatus
jnWriteName (JNWriter *writer, const JNChar *name)
{
  if (!writer)
    {
      return JN_EARG;
    }

  return name ? jnWriteMember (writer, name, jnStrLen (name))
              : jnWriterFail (writer, JN_EARG);
}

JNStatus
jnWriteBytes (JNWriter *writer, const JNChar *text, JNSize size)
{
  if (writer && !text && size)
    {
      return jnWriterFail (writer, JN_EARG);
    }
  if (jnBegin (writer) == JN_OK)
    {
      jnQuote (writer, text, size);
    }

  return writer ? writer->status : JN_EARG;
}

JNStatus
jnWriteString (JNWriter *writer, const JNChar *text)
{
  // Without a text the size alone makes it fail
  return jnWriteBytes (writer, text, text ? jnStrLen (text) : 1);
}

JNStatus
jnWriteNull (JNWriter *writer)
{
  return jnWriteText (writer, "null", 4);
}

JNStatus
jnWriteBool (JNWriter *writer, JNBool value)
{
  return jnWriteText (writer, value ? "true" : "false", value ? 4 : 5);
}

JNStatus
jnWriteInt (JNWriter *writer, JNInt64 value)
{
  return jnWriteDecimal (writer, value, 0);
}

JNStatus
jnWriteDecimal (JNWriter *writer, JNInt64 value, JNDword decimals)
{
  if (writer && decimals > JN_DECIMALS_MAX)
    {
      return jnWriterFail (writer, JN_EARG);
    }

  // From the last digit to the first; at most a sign, 19 digits and a point
  JNChar text[24];
  JNSize at = sizeof (text);
  JNBool negative = value < 0;
  JNDword places = 0;
  do
    {
      if (places && places == decimals)
        {
          text[--at] = '.';
        }
      JNInt digit = (JNInt)(value % 10);
      text[--at] = (JNChar)('0' + (digit < 0 ? -digit : digit));
      value /= 10;
      ++places;
    }
  while (value || places <= decimals);
  if (negative)
    {
      text[--at] = '-';
    }

  return jnWriteText (writer, text + at, sizeof (text) - at);
}

JNStatus
jnWriteDouble (JNWriter *writer, JNDouble value)
{
  if (!writer)
    {
      return JN_EARG;
    }
  // Also catches NaN, which compares false with everything
  if (!(value <= JN_DOUBLE_MAX && value >= -JN_DOUBLE_MAX))
    {
      return jnWriterFail (writer, JN_ERANGE);
    }

  // As few digits as read back equal, 17 always do. Only digits and the
  // exponent are used, because the decimal point depends on the locale.
  JNChar digits[JN_DECIMALS_MAX + 8];
  JNSize count = 0;
  JNInt exponent = 0;
  JNBool negative = JN_FALSE;
  for (JNInt precision = 0; precision < 17; ++precision)
    {
      JNChar text[64];
      jnStrFormat (text, sizeof (text), "%.*e", precision, value);

      const JNChar *c = text;
      negative = *c == '-';
      for (count = 0; *c != 'e'; ++c)
        {
          if (jnDigit (*c))
            {
              digits[count++] = *c;
            }
        }
      JNBool small = *++c == '-';
      for (exponent = 0; *++c;)
        {
          exponent = exponent * 10 + (*c - '0');
        }
      exponent = small ? -exponent : exponent;

      JNParts parts
          = { digits, count, exponent - (JNInt)(count - 1), negative };
      digits[count] = '\0';
      if (jnNearest (&parts) == value)
        {
          break;
        }
    }

  // Plain up to 21 digits, with an exponent beyond
  JNChar text[64];
  JNSize size = 0;
  JNInt last = (JNInt)count;
  JNInt point = exponent + 1;
  JNBool plain = point > -6 && point <= 21;
  if (negative)
    {
      text[size++] = '-';
    }
  if (!plain)
    {
      point = 1;
    }
  for (JNInt i = point < 1 ? point - 1 : 0; i < last || i < point; ++i)
    {
      if (i == point)
        {
          text[size++] = '.';
        }
      text[size++] = i >= 0 && i < last ? digits[i] : '0';
    }
  if (!plain)
    {
      size += (JNSize)jnStrFormat (text + size, sizeof (text) - size, "e%d",
                                   exponent);
    }

  return jnWriteText (writer, text, size);
}

JNStatus
jnWriteValue (JNWriter *writer, const JNValue *value)
{
  if (!writer)
    {
      return JN_EARG;
    }

  switch (jnType (value))
    {
    case JN_TNULL:
      return jnWriteNull (writer);
    case JN_TBOOL:
      return jnWriteBool (writer, value->size != 0);
    case JN_TNUMBER:
      return jnWriteText (writer, value->data.text, value->size);
    case JN_TSTRING:
      return jnWriteBytes (writer, value->data.text, value->size);
    case JN_TARRAY:
    case JN_TOBJECT:
      break;
    default:
      return jnWriterFail (writer, JN_EARG);
    }

  // Recursion is fine here: no document is deeper than JN_DEPTH_MAX
  JNBool object = value->type == JN_TOBJECT;
  jnWriteOpen (writer, object ? JN_OOBJECT : JN_OARRAY);
  for (JNSize i = 0; i < value->size && writer->status == JN_OK; ++i)
    {
      const JNValue *item = &value->data.items[i];
      if (object)
        {
          jnWriteMember (writer, item->name, item->nameSize);
        }
      jnWriteValue (writer, item);
    }

  return jnWriteEnd (writer);
}

JNStatus
jnWriteJson (JNWriter *writer, const JNChar *text, JNSize size)
{
  if (!writer)
    {
      return JN_EARG;
    }
  if (writer->status != JN_OK)
    {
      return writer->status;
    }

  JNJson *json = jnInit (JN_FNONE);
  if (!json)
    {
      return jnWriterFail (writer, JN_EMEM);
    }
  json->depthMax = JN_DEPTH_MAX;
  json->sizeMax = JN_SIZE_MAX;

  JNStatus status = jnParse (json, text, size);
  if (status == JN_OK)
    {
      status = jnWriteValue (writer, jnRoot (json));
    }
  jnDestroy (json);

  return status == JN_OK ? JN_OK : jnWriterFail (writer, status);
}
