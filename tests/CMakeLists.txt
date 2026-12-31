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

set(LIB ${PROJECT_SOURCE_DIR}/src/lib)
set(CLI ${PROJECT_SOURCE_DIR}/src/cli)

# Library tests see the public and internal library headers, command line
# tests the public library headers and the command line sources.
function(pl_lib_test name)
    add_executable(test_${name} test_${name}.c ${ARGN})
    target_include_directories(test_${name} PRIVATE
        ${LIB}/inc ${LIB}/src ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${name} COMMAND test_${name})
endfunction()

function(pl_cli_test name)
    add_executable(test_${name} test_${name}.c ${ARGN})
    target_include_directories(test_${name} PRIVATE
        ${LIB}/inc ${CLI}/src ${CMAKE_CURRENT_SOURCE_DIR})
    add_test(NAME ${name} COMMAND test_${name})
endfunction()

# test_base64 — tests base64.c (no external dependencies)
pl_lib_test(base64 ${LIB}/src/base64.c)

# test_throttle — tests throttle.c (depends on plat.c)
pl_lib_test(throttle ${LIB}/src/throttle.c ${LIB}/src/plat.c)

# The client core, which every other library test builds on.
set(LIB_CORE ${LIB}/src/client.c ${LIB}/src/config.c ${LIB}/src/plat.c
    ${LIB}/src/throttle.c)

# test_config — tests config.c (with the client core and Bikini)
pl_lib_test(config ${LIB_CORE})
target_link_libraries(test_config PRIVATE partoska_bikini)

# test_session — tests session.c: working directory, import, logout
pl_lib_test(session ${LIB}/src/session.c ${LIB_CORE})
target_link_libraries(test_session PRIVATE partoska_bikini)

# test_http — tests how http.c reads responses, without a network. It links the
# whole library, which has Jasoni in it, and takes only the headers from there.
add_executable(test_http test_http.c)
target_include_directories(test_http PRIVATE
    ${LIB}/inc ${LIB}/src ${CMAKE_CURRENT_SOURCE_DIR}
    $<TARGET_PROPERTY:partoska_jasoni,INTERFACE_INCLUDE_DIRECTORIES>)
target_compile_options(test_http PRIVATE
    $<TARGET_PROPERTY:partoska_jasoni,INTERFACE_COMPILE_OPTIONS>)
target_link_libraries(test_http PRIVATE partoska)
add_test(NAME http COMMAND test_http)

# test_arg — tests the command line parser (depends on plat.c, log.c)
pl_cli_test(arg ${CLI}/src/arg.c ${CLI}/src/plat.c ${CLI}/src/log.c)

# test_ini — tests the INI files of sync (depends on plat.c, log.c and Bikini)
pl_cli_test(ini ${CLI}/src/ini.c ${CLI}/src/plat.c ${CLI}/src/log.c)
target_link_libraries(test_ini PRIVATE partoska_bikini)

# arguments — the tool reads its arguments as UTF-8 on every system: it finds
# the login in a folder whose name no code page of Windows can spell.
set(ARGUMENTS_DIR "${CMAKE_CURRENT_BINARY_DIR}/Žluťoučký Ω 日本")
file(WRITE "${ARGUMENTS_DIR}/p6a.ini"
    "[Global]\nVersion=1.0.0\nEndpoint=http://127.0.0.1:1\n"
    "[Login]\nAccess=test\nRefresh=test\nExpires=4102444800\n")
add_test(NAME arguments COMMAND p6a status -D "${ARGUMENTS_DIR}")

# environment_* — the same for the folders it finds by itself: P6A_HOME, .p6a
# in the home folder, and the current folder without a home.
file(COPY "${ARGUMENTS_DIR}/p6a.ini" DESTINATION "${ARGUMENTS_DIR}/.p6a")
set(NO_HOME --unset=P6A_HOME --unset=HOME --unset=USERPROFILE)
add_test(NAME environment_p6a_home COMMAND "${CMAKE_COMMAND}" -E env ${NO_HOME}
    "P6A_HOME=${ARGUMENTS_DIR}" $<TARGET_FILE:p6a> status)
add_test(NAME environment_home COMMAND "${CMAKE_COMMAND}" -E env ${NO_HOME}
    "$<IF:$<BOOL:${WIN32}>,USERPROFILE,HOME>=${ARGUMENTS_DIR}"
    $<TARGET_FILE:p6a> status)
if(WIN32)
    # CMake 4.5 gives a program USERPROFILE again after --unset, so a script
    # removes it.
    file(GENERATE OUTPUT "${CMAKE_CURRENT_BINARY_DIR}/no_home.cmd" CONTENT
"@set P6A_HOME=
@set HOME=
@set USERPROFILE=
@\"$<TARGET_FILE:p6a>\" status
")
    add_test(NAME environment_current
        COMMAND "${CMAKE_CURRENT_BINARY_DIR}/no_home.cmd"
        WORKING_DIRECTORY "${ARGUMENTS_DIR}")
else()
    add_test(NAME environment_current COMMAND "${CMAKE_COMMAND}" -E env
        ${NO_HOME} $<TARGET_FILE:p6a> status
        WORKING_DIRECTORY "${ARGUMENTS_DIR}")
endif()
