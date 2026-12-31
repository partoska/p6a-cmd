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

#ifndef JNTYPES_H
#define JNTYPES_H

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Includes
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Types
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#ifdef __cplusplus
typedef bool JNBool;
#else
typedef _Bool JNBool;
#endif
typedef char JNChar;
typedef signed char JNSChar;
typedef unsigned char JNByte;
typedef short JNShort;
typedef unsigned short JNWord;
typedef int JNInt;
typedef unsigned int JNDword;
typedef long JNLong;
typedef unsigned long JNULong;
typedef int64_t JNInt64;
typedef double JNDouble;

typedef void JNVoid;
typedef size_t JNSize;
typedef va_list JNVaList;

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#define JN_TRUE ((JNBool)1)
#define JN_FALSE ((JNBool)0)

#define JN_UNUSED(x) ((void)(x))
#define JN_COUNTOF(a) (sizeof (a) / sizeof ((a)[0]))

/* Variable arguments of a function, kept in a JNVaList. */
#define JN_VA_START(args, last) va_start (args, last)
#define JN_VA_ARG(args, type) va_arg (args, type)
#define JN_VA_END(args) va_end (args)

#if defined(__GNUC__) || defined(__clang__)
#define JN_PRINTF(fmt, args) __attribute__ ((format (printf, fmt, args)))
#else
#define JN_PRINTF(fmt, args)
#endif

#endif
