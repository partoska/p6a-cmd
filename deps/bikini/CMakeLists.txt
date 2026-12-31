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

# Bikini, our INI library (https://github.com/partoska/bikini), compiled into
# the library and into the tool; it is not installed. The sources are those of
# the release in VERSION: never edit them, see deps/vendor.sh.
#
# rename.h gives the functions private names (bkInit becomes pkBkInit), so
# that a program linking libpartoska may use a Bikini of its own. Everything
# that includes bikini.h needs it too, hence PUBLIC.

add_library(partoska_bikini OBJECT
    rename.h inc/bktypes.h inc/bikini.h src/plat.h src/plat.c src/bikini.c)
target_include_directories(partoska_bikini PUBLIC "${CMAKE_CURRENT_SOURCE_DIR}/inc")
target_compile_options(partoska_bikini
    PUBLIC "SHELL:-include \"${CMAKE_CURRENT_SOURCE_DIR}/rename.h\""
    PRIVATE -fno-strict-aliasing)
set_target_properties(partoska_bikini PROPERTIES POSITION_INDEPENDENT_CODE ON)
