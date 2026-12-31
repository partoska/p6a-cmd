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

#include <errno.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Memory
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

JNVoid *
jnMemZalloc (JNSize size)
{
  return calloc (1, size ? size : 1);
}

JNVoid *
jnMemRealloc (JNVoid *ptr, JNSize size)
{
  return realloc (ptr, size ? size : 1);
}

JNVoid
jnMemFree (JNVoid *ptr)
{
  free (ptr);
}

JNVoid
jnMemCopy (JNVoid *dst, const JNVoid *src, JNSize size)
{
  if (size)
    {
      memcpy (dst, src, size);
    }
}

JNInt
jnMemCompare (const JNVoid *a, const JNVoid *b, JNSize size)
{
  return size ? memcmp (a, b, size) : 0;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Strings
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

JNSize
jnStrLen (const JNChar *str)
{
  return strlen (str);
}

JNInt
jnStrFormat (JNChar *dst, JNSize size, const JNChar *fmt, ...)
{
  JNVaList args;
  JN_VA_START (args, fmt);
  JNInt n = vsnprintf (dst, size, fmt, args);
  JN_VA_END (args);

  return n;
}

JNInt
jnStrFormatV (JNChar *dst, JNSize size, const JNChar *fmt, JNVaList args)
{
  return vsnprintf (dst, size, fmt, args);
}

JNDouble
jnStrToDouble (const JNChar *str)
{
  return strtod (str, NULL);
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - Files
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

JNFile *
jnFileOpen (const JNChar *path, JNBool write)
{
  return (JNFile *)fopen (path, write ? "wb" : "rb");
}

JNSize
jnFileRead (JNFile *file, JNVoid *data, JNSize size)
{
  return fread (data, 1, size, (FILE *)file);
}

JNSize
jnFileWrite (JNFile *file, const JNVoid *data, JNSize size)
{
  return fwrite (data, 1, size, (FILE *)file);
}

JNBool
jnFileFailed (JNFile *file)
{
  return ferror ((FILE *)file) != 0;
}

JNBool
jnFileClose (JNFile *file)
{
  return fclose ((FILE *)file) == 0;
}

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Definitions - System errors
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

JNInt
jnSysError (void)
{
  return errno;
}

const JNChar *
jnSysErrorText (JNInt code)
{
  return strerror (code);
}
