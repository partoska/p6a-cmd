# Command Line Interface for Partoska.com media sharing service.
# Copyright (C) 2026 Fabrika Charvat s.r.o.
# Developed by Partoska Laboratory team, <https://lab.partoska.com>
#
# MIT License
#
# Permission is hereby granted, free of charge, to any person obtaining a copy
# of this software and associated documentation files (the "Software"), to deal
# in the Software without restriction, including without limitation the rights
# to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
# copies of the Software, and to permit persons to whom the Software is
# furnished to do so, subject to the following conditions:
#
# The above copyright notice and this permission notice shall be included in all
# copies or substantial portions of the Software.
#
# THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
# IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
# FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
# AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
# LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
# OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE
# SOFTWARE.
#
# You can contact the author(s) via email at ask <at> partoska.com.
#

# Per-generator CPack settings (CPACK_PROJECT_CONFIG_FILE): cpack reads them
# for each generator, with CPACK_GENERATOR naming the one running.

if(CPACK_GENERATOR STREQUAL "NSIS")
    set(CPACK_PACKAGE_FILE_NAME "${CPACK_PACKAGE_FILE_NAME}_setup")
endif()

# The .deb declares the oldest glibc the binary runs with: the newest symbol
# version it uses.
if(CPACK_GENERATOR STREQUAL "DEB")
    execute_process(COMMAND objdump -T "${CPACK_P6A_BINARY}"
        OUTPUT_VARIABLE P6A_SYMBOLS COMMAND_ERROR_IS_FATAL ANY)
    string(REGEX MATCHALL "GLIBC_[0-9.]+" P6A_VERSIONS "${P6A_SYMBOLS}")
    set(P6A_GLIBC "0")
    foreach(version ${P6A_VERSIONS})
        string(REPLACE "GLIBC_" "" version "${version}")
        if(version VERSION_GREATER P6A_GLIBC)
            set(P6A_GLIBC "${version}")
        endif()
    endforeach()
    if(P6A_GLIBC STREQUAL "0")
        message(FATAL_ERROR "No glibc version found in ${CPACK_P6A_BINARY}")
    endif()
    set(CPACK_DEBIAN_PACKAGE_DEPENDS
        "libc6 (>= ${P6A_GLIBC}), ${CPACK_DEBIAN_PACKAGE_DEPENDS}")
endif()
