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

#ifndef JN_PLAT_H
#define JN_PLAT_H

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Includes
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include "jntypes.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Types
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/** Opaque open file, from jnFileOpen(); released by jnFileClose(). */
typedef struct JNFile JNFile;

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Declarations - Memory
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/**
 * Allocates zeroed memory; release it with jnMemFree().
 *
 * @param size Number of bytes; 0 still gives a valid, unique block.
 * @return New block, or NULL when out of memory.
 */
JNVoid *jnMemZalloc (JNSize size);

/**
 * Resizes a block, keeping its contents up to the smaller size; bytes
 * beyond the old size are uninitialized.
 *
 * @param ptr  Block from jnMemZalloc() or jnMemRealloc(), or NULL for a new
 *             one.
 * @param size New size in bytes; 0 still gives a valid, unique block.
 * @return Resized block, possibly moved, or NULL when out of memory; ptr
 *         then stays valid and unchanged.
 */
JNVoid *jnMemRealloc (JNVoid *ptr, JNSize size);

/**
 * Releases memory from jnMemZalloc() or jnMemRealloc().
 * Accepts NULL.
 *
 * @param ptr Block to release.
 */
JNVoid jnMemFree (JNVoid *ptr);

/**
 * Copies bytes between blocks that do not overlap.
 *
 * @param dst  Destination.
 * @param src  Source; may be NULL when size is 0.
 * @param size Number of bytes.
 */
JNVoid jnMemCopy (JNVoid *dst, const JNVoid *src, JNSize size);

/**
 * Compares two blocks byte by byte.
 *
 * @param a    First block.
 * @param b    Second block.
 * @param size Number of bytes.
 * @return Negative, zero or positive as a sorts before, equal to or after b.
 */
JNInt jnMemCompare (const JNVoid *a, const JNVoid *b, JNSize size);

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Declarations - Strings
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/**
 * Measures a string.
 *
 * @param str NUL-terminated string.
 * @return Number of bytes before the terminating NUL.
 */
JNSize jnStrLen (const JNChar *str);

/**
 * Formats into a buffer like snprintf(), truncating to fit.
 *
 * @param dst  Buffer; always NUL-terminated when size is not 0.
 * @param size Capacity of dst in bytes.
 * @param fmt  printf()-style format.
 * @param ...  Arguments of fmt.
 * @return Length of the full result without the NUL, which is size or more
 *         when truncated; negative on an encoding error.
 */
JNInt jnStrFormat (JNChar *dst, JNSize size, const JNChar *fmt, ...)
    JN_PRINTF (3, 4);

/**
 * Formats into a buffer like vsnprintf(), as jnStrFormat() does.
 *
 * @param dst  Buffer; always NUL-terminated when size is not 0.
 * @param size Capacity of dst in bytes.
 * @param fmt  printf()-style format.
 * @param args Arguments of fmt.
 * @return Length of the full result without the NUL, which is size or more
 *         when truncated; negative on an encoding error.
 */
JNInt jnStrFormatV (JNChar *dst, JNSize size, const JNChar *fmt,
                    JNVaList args);

/**
 * Converts a number to the nearest double.
 *
 * @param str Digits with an optional sign and exponent, but no decimal point:
 *            which character that is depends on the locale.
 * @return Nearest double; infinity when it is too large.
 */
JNDouble jnStrToDouble (const JNChar *str);

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Declarations - Files
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/**
 * Opens a file in binary mode, so bytes pass unchanged on every platform.
 *
 * @param path  File to open.
 * @param write JN_FALSE to read; JN_TRUE to write, creating the file or
 *              truncating it.
 * @return Open file, or NULL on failure, with jnSysError() telling why.
 */
JNFile *jnFileOpen (const JNChar *path, JNBool write);

/**
 * Reads from a file.
 *
 * @param file File opened for reading.
 * @param data Buffer to fill.
 * @param size Capacity of the buffer in bytes.
 * @return Number of bytes stored; less than size at the end of the file or
 *         on failure, which jnFileFailed() tells apart.
 */
JNSize jnFileRead (JNFile *file, JNVoid *data, JNSize size);

/**
 * Writes to a file.
 *
 * @param file File opened for writing.
 * @param data Bytes to write.
 * @param size Number of bytes.
 * @return Number of bytes written; anything but size is a failure.
 */
JNSize jnFileWrite (JNFile *file, const JNVoid *data, JNSize size);

/**
 * Reports whether a read or write on a file failed.
 *
 * @param file Open file.
 * @return JN_TRUE once any read or write on file has failed.
 */
JNBool jnFileFailed (JNFile *file);

/**
 * Closes a file, writing out buffered data; the file is released even when
 * that fails.
 *
 * @param file Open file; not NULL.
 * @return JN_FALSE when buffered data could not be written.
 */
JNBool jnFileClose (JNFile *file);

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Declarations - System errors
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/**
 * Gets the code of the last system error.
 *
 * @return errno, as left by the last failed system call.
 */
JNInt jnSysError (void);

/**
 * Describes a system error code.
 *
 * @param code System error code, e.g. from jnSysError().
 * @return Human-readable text owned by the C library; valid until the next
 *         call.
 */
const JNChar *jnSysErrorText (JNInt code);

#endif
