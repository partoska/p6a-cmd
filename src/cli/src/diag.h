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

#ifndef PKC_DIAG_H
#define PKC_DIAG_H

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Includes
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

#include "arg.h"
#include "partoska.h"

/* * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * *
 * Declarations
 * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * * */

/**
 * Keeps the failure of a command for the next diagnostic report, in
 * diag.ini of the working directory. The values given to the command and
 * the home directory are taken out of its message. A stop is no failure.
 *
 * @param client Client the command ran in; its error is the message when
 *               its status matches.
 * @param status Status the command ended with.
 * @param argc   Argument count as received by main.
 * @param argv   Argument vector as received by main; argv[1] is the
 *               command.
 */
PKVoid pkcDiagRecord (const PKClient *client, PKStatus status, PKInt argc,
                      PKChar **argv);

/**
 * Makes a diagnostic report: the system, the way to Partoska, the clock,
 * the login and the last failed command. Sends it, anonymous unless
 * account is set and the login works, and prints the reference to quote
 * to support; with dryRun only prints the report.
 *
 * @param client  Opened client; no login needed.
 * @param account Send the report with the login.
 * @param dryRun  Print the report instead of sending it.
 * @param fmt     Output format of the reference: plain (with a summary),
 *                json, csv or one.
 * @return PK_OK on success, or a PK_E* error code on failure.
 */
PKInt pkcDiag (PKClient *client, PKBool account, PKBool dryRun, PKCArgFmt fmt);

#endif
