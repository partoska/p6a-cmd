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

#ifndef JASONI_H
#define JASONI_H

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Includes
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include "jntypes.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Macros
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#define JN_VERSION "1.0.0"

/** Size of JNError.message, with its NUL. */
#define JN_ERROR_MAX (256)

/** What a JNReadFn returns when reading failed. */
#define JN_READ_ERROR (~(JNSize)0)

/** Limits of a new document, and the highest that jnSetLimits() takes. */
#define JN_DEPTH_DEFAULT (64)
#define JN_DEPTH_MAX (1024)
#define JN_SIZE_DEFAULT ((JNSize)16 * 1024 * 1024)
#define JN_SIZE_MAX ((JNSize)0xFFFFFFFE)

/** Most decimal places jnDecimal() and jnWriteDecimal() take. */
#define JN_DECIMALS_MAX (18)

#ifdef __cplusplus
extern "C"
{
#endif

  /* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
   * Types
   * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

  /** Result of an operation: JN_OK, or a negative error code. */
  typedef enum JNStatus
  {
    JN_OK = 0, /**< Success. */

    JN_EARG = -1,       /**< Invalid argument, or a call out of order. */
    JN_EMEM = -2,       /**< Out of memory. */
    JN_EIO = -3,        /**< File or stream failure; JNError.code is errno. */
    JN_ESYNTAX = -4,    /**< Not valid JSON or UTF-8; JNError.line too. */
    JN_EDUPLICATE = -5, /**< Repeated name in an object. */
    JN_ELIMIT = -6,     /**< Deeper or larger than allowed. */
    JN_ETYPE = -7,      /**< Value missing or of another type. */
    JN_ERANGE = -8      /**< Number does not fit without a loss. */
  } JNStatus;

  /** Options of a document, combined with | and given to jnInit(). */
  typedef enum JNFlag
  {
    JN_FNONE = 0, /**< Default behavior: strict RFC 8259. */

    /** Accept repeated names; jnGet() then finds the last one. */
    JN_FDUPLICATE = 1 << 0
  } JNFlag;

  /** Type of a value. */
  typedef enum JNType
  {
    JN_TNONE = 0, /**< No value: what jnType() returns for NULL. */
    JN_TNULL,
    JN_TBOOL,
    JN_TNUMBER,
    JN_TSTRING,
    JN_TARRAY,
    JN_TOBJECT
  } JNType;

  /** Details of the most recent operation on a document; see jnError(). */
  typedef struct JNError
  {
    JNStatus status;              /**< JN_OK when the last operation worked. */
    JNSize line;                  /**< Offending line, or 0. */
    JNSize column;                /**< Offending column in bytes, or 0. */
    JNInt code;                   /**< System error code (errno), or 0. */
    JNChar message[JN_ERROR_MAX]; /**< Readable, e.g. "line 3, column 7:
                                       expected ',' or '}'". */
  } JNError;

  /** Receives JSON text; returns the bytes written, else it failed. */
  typedef JNSize (*JNWriteFn) (JNVoid *user, const JNChar *data, JNSize size);

  /** Supplies JSON text; returns 0 at the end, JN_READ_ERROR on failure. */
  typedef JNSize (*JNReadFn) (JNVoid *user, JNChar *data, JNSize size);

  /** Opaque document: one parsed JSON text and the last error. */
  typedef struct JNJson JNJson;

  /** Opaque, read-only value inside a document; owned by the document and
   * valid until it parses again or is destroyed. */
  typedef struct JNValue JNValue;

  /** Opaque writer: produces one JSON text, piece by piece. */
  typedef struct JNWriter JNWriter;

  /* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
   * Declarations - Document
   * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

  /** Allocates an empty document; NULL when out of memory or for unknown
   * flags. */
  JNJson *jnInit (JNDword flags);

  /** Releases a document and all its values. Accepts NULL. */
  JNVoid jnDestroy (JNJson *json);

  /** Gets the details of the last jnSetLimits(), jnParse(), jnLoad() or
   * jnRead(); owned by the document. */
  const JNError *jnError (const JNJson *json);

  /** Describes a status code in static text. */
  const JNChar *jnStatusText (JNStatus status);

  /**
   * Changes the limits of the texts parsed from now on. They bound the memory
   * too: the worst text needs about 50 times its size.
   *
   * @param json  Document to change.
   * @param depth Arrays and objects inside each other, 1 to JN_DEPTH_MAX.
   * @param size  Bytes of text, 1 to JN_SIZE_MAX.
   * @return JN_OK or JN_EARG.
   */
  JNStatus jnSetLimits (JNJson *json, JNSize depth, JNSize size);

  /**
   * Parses one JSON text. It replaces what the document held and reuses its
   * memory, so one document serves a whole stream of messages. On failure
   * the document is empty.
   *
   * @param json Document to fill.
   * @param text JSON in UTF-8, without a byte order mark; need not be
   *             NUL-terminated. Must not belong to the document itself.
   * @param size Number of bytes.
   * @return JN_OK, or a JN_E* error code; see jnError() for the position.
   */
  JNStatus jnParse (JNJson *json, const JNChar *text, JNSize size);

  /** Reads and parses a file, as jnParse() does. */
  JNStatus jnLoad (JNJson *json, const JNChar *path);

  /** Reads a stream to its end and parses it, as jnParse() does. */
  JNStatus jnRead (JNJson *json, JNReadFn read, JNVoid *user);

  /* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
   * Declarations - Values
   *
   * All accept NULL as "no value", so lookups can be chained and checked
   * once at the end: jnGet (jnGet (root, "params"), "name").
   * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

  /** Gets the outermost value, NULL for an empty document. */
  const JNValue *jnRoot (const JNJson *json);

  /** Gets the type; JN_TNONE for NULL. */
  JNType jnType (const JNValue *value);

  /** Gets the number of items or members; 0 for anything else. */
  JNSize jnCount (const JNValue *value);

  /** Gets an item of an array or a member's value, in the order written. */
  const JNValue *jnAt (const JNValue *value, JNSize index);

  /** Gets a member's value by its exact name; NULL when missing. */
  const JNValue *jnGet (const JNValue *value, const JNChar *name);

  /** Gets a member's name by position; size as in jnString(). */
  const JNChar *jnName (const JNValue *value, JNSize index, JNSize *size);

  /**
   * Gets a string, decoded and NUL-terminated.
   *
   * @param value Value to read.
   * @param size  Receives the length in bytes. With NULL, a string holding
   *              a NUL itself returns NULL instead of a cut-off text.
   * @return Text owned by the document, or NULL for another type.
   */
  const JNChar *jnString (const JNValue *value, JNSize *size);

  /** Gets a number exactly as written, such as "0.10"; else NULL. */
  const JNChar *jnNumber (const JNValue *value);

  /** Gets true or false. */
  JNStatus jnBool (const JNValue *value, JNBool *out);

  /** Gets a whole number; 1.0 and 1e3 count, 1.5 is JN_ERANGE. */
  JNStatus jnInt (const JNValue *value, JNInt64 *out);

  /**
   * Gets an exact decimal as a whole number of its smallest units: 49702.4
   * with 2 decimals is 4970240. Never goes through a floating-point number.
   * Also takes a string holding a number, as exchanges send prices.
   *
   * @param value    Number, or string with a number in it.
   * @param decimals Places to keep, 0 to 18.
   * @param out      Receives the amount.
   * @return JN_OK, JN_ETYPE, or JN_ERANGE when digits would be lost.
   */
  JNStatus jnDecimal (const JNValue *value, JNDword decimals, JNInt64 *out);

  /** Gets the nearest double, for charts and indicators, not for money. Also
   * takes a string holding a number. JN_ERANGE when it is too large. */
  JNStatus jnDouble (const JNValue *value, JNDouble *out);

  /* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
   * Declarations - Writer
   *
   * Commas, nesting and escapes are the writer's work. The first error
   * stays: later calls do nothing and return it, so a caller may check
   * only jnWriterFinish(). A call out of order is JN_EARG, text that is not
   * UTF-8 is JN_ESYNTAX. Repeated names are not noticed.
   * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

  /**
   * Allocates a writer.
   *
   * @param write  Receives the text in pieces, the last of them during
   *               jnWriterFinish(); NULL keeps it for jnWriterText().
   * @param user   Passed to write.
   * @param indent Spaces per level, up to 16, or 0 for one line
   *               without spaces.
   * @return New writer, or NULL when out of memory.
   */
  JNWriter *jnWriterInit (JNWriteFn write, JNVoid *user, JNDword indent);

  /** Releases a writer. Accepts NULL. */
  JNVoid jnWriterDestroy (JNWriter *writer);

  /** Checks that the text is complete and hands over the rest of it.
   * Returns the first error, or JN_EARG when something is still open. */
  JNStatus jnWriterFinish (JNWriter *writer);

  /** Gets the finished text of a writer without a write function,
   * NUL-terminated; NULL after an error or before the text is complete.
   * Valid until the writer is reset or destroyed. */
  const JNChar *jnWriterText (const JNWriter *writer, JNSize *size);

  /** Starts over, keeping the memory. */
  JNVoid jnWriterReset (JNWriter *writer);

  /** Opens an object or an array; jnWriteEnd() closes the innermost. */
  JNStatus jnWriteObject (JNWriter *writer);
  JNStatus jnWriteArray (JNWriter *writer);
  JNStatus jnWriteEnd (JNWriter *writer);

  /** Writes a member's name; its value has to follow. */
  JNStatus jnWriteName (JNWriter *writer, const JNChar *name);

  /** Writes a string: NUL-terminated, or of a given size. */
  JNStatus jnWriteString (JNWriter *writer, const JNChar *text);
  JNStatus jnWriteBytes (JNWriter *writer, const JNChar *text, JNSize size);

  JNStatus jnWriteNull (JNWriter *writer);
  JNStatus jnWriteBool (JNWriter *writer, JNBool value);
  JNStatus jnWriteInt (JNWriter *writer, JNInt64 value);

  /** Writes what jnDecimal() reads: 4970240 with 2 decimals is 49702.40. */
  JNStatus jnWriteDecimal (JNWriter *writer, JNInt64 value, JNDword decimals);

  /** Writes few digits that still read back equal; NaN and infinity do not
   * exist in JSON and are JN_ERANGE. */
  JNStatus jnWriteDouble (JNWriter *writer, JNDouble value);

  /** Copies a value from a document, numbers exactly as written. */
  JNStatus jnWriteValue (JNWriter *writer, const JNValue *value);

  /** Checks finished JSON text, strictly as jnInit (JN_FNONE) does, and
   * writes it in the writer's layout. */
  JNStatus jnWriteJson (JNWriter *writer, const JNChar *text, JNSize size);

#ifdef __cplusplus
}
#endif

#endif
