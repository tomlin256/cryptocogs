# check_strict_configure.cmake — test_strict_configure: a configure of the real project reports no deprecation, and on CMake 4.5 or
# later a strict one succeeds, with the dependencies' own non-target directives as warnings, and with nothing demoted for this
# project's files or for a parent's.
#
# Run by ctest as
#
#   cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DGENERATOR=<generator> -DCXX=<compiler>
#         -DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> -DIXWEBSOCKET_SRC=<dir> -DGOOGLETEST_SRC=<dir>
#         -DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> [-DGOOGLEBENCHMARK_SRC=<dir>]
#         -P check_strict_configure.cmake
#
# CMake 4.5 reports a directory-wide option, definition or include path as a non-target-directive, and -Werror=author makes that an
# error (build-tools' test_cmake_diagnostics holds that, and test_non_target_directives that no file of this project makes one).
# googletest, IXWebSocket and google benchmark make such calls, and are not ours to change, so the root demotes the category to a
# warning while it includes FetchContent, at the top level only (the comment above that include in CMakeLists.txt says why). This
# configures the real top-level project, as check_warning_option.cmake does, with the running tree's compiler and generator and the
# dependencies taken from the sources the running build already has, so it needs no network and compiles nothing. Every tree is
# made in <scratch>/build/<name>, and the names claim no platform, so the build-tree guard does not examine them.
#
# What it holds, on every CMake:
#
#   - with -Werror=deprecated alone, the tests on and, where the running tree has google benchmark (GOOGLEBENCHMARK_SRC), the
#     benchmarks too: the configure exits 0. A fetched dependency whose project asks for a CMake older than 3.10 is reported as a
#     deprecation and fails it: the cure is a release that asks for a newer one or, for a dependency with none, fetching its source
#     without adding its project, as tests/CMakeLists.txt does for backward-cpp.
#
# And on CMake 4.5 or later:
#
#   - with the strict flags, in the default, asan and tsan configurations, the tests and the benchmarks as above: the configure
#     exits 0 and prints no CMake Error; it prints at least one CMake Warning (non-target-directive) for a file of googletest, and
#     every report is for a file of a fetched dependency, none for a file of this project;
#   - with no flags the configure says nothing about the category: the demotion changes nothing where the category is off;
#   - a copy of the root with a directive of its own at the end: with the flags its configure fails, with one CMake Error
#     (non-target-directive) for that file and no other error, so the demotion stops at what the root fetches;
#   - a parent project that adds cryptocogs as a subproject, with the tests off as a consumer has them, and then fetches a dependency
#     of its own that makes a non-target directive: with the flags its configure fails, with one CMake Error (non-target-directive)
#     for that dependency's file and no other error, and without them it configures. cryptocogs demotes nothing for its parent.
#
# Before CMake 4.5 the category does not exist: the check ends after the deprecation case, with a status line that says so.
#
# The directives that it
# writes into projects are text here, so test_non_target_directives is told not to read this file. The name of the call that
# declares a dependency is kept out of this file's text: test_ci_cache_key and test_readme_dependencies read a file that contains
# the call as one that pins a dependency.
#
# SOURCE_DIR is a parameter so that a hand-made change can be made to a scratch copy of the repo and must fail here.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS SOURCE_DIR SCRATCH_ROOT GENERATOR CXX NLOHMANN_JSON_SRC TOMLPLUSPLUS_SRC IXWEBSOCKET_SRC GOOGLETEST_SRC
                          BACKWARD_SRC SPDLOG_SRC CLI11_SRC)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR
            "usage: cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DGENERATOR=<generator> -DCXX=<compiler> "
            "-DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> -DIXWEBSOCKET_SRC=<dir> -DGOOGLETEST_SRC=<dir> "
            "-DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> [-DGOOGLEBENCHMARK_SRC=<dir>] "
            "-P check_strict_configure.cmake")
    endif()
endforeach()

set(strict_flags -Werror=author -Werror=deprecated)
list(JOIN strict_flags " " flags_text)
set(DECLARE "FetchContent_Declare")

set(dependency_dirs "${NLOHMANN_JSON_SRC}" "${TOMLPLUSPLUS_SRC}" "${IXWEBSOCKET_SRC}" "${GOOGLETEST_SRC}" "${BACKWARD_SRC}"
                    "${SPDLOG_SRC}" "${CLI11_SRC}")
set(benchmark_arguments "")
if(DEFINED GOOGLEBENCHMARK_SRC AND NOT "${GOOGLEBENCHMARK_SRC}" STREQUAL "")
    if(NOT EXISTS "${GOOGLEBENCHMARK_SRC}/CMakeLists.txt")
        message(FATAL_ERROR "GOOGLEBENCHMARK_SRC '${GOOGLEBENCHMARK_SRC}' is not google benchmark's sources")
    endif()
    list(APPEND dependency_dirs "${GOOGLEBENCHMARK_SRC}")
    set(benchmark_arguments -DCRYPTOCOGS_BUILD_BENCHMARKS=ON "-DFETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK=${GOOGLEBENCHMARK_SRC}")
endif()

set(scratch "${SCRATCH_ROOT}/strict_configure")
file(REMOVE_RECURSE "${scratch}")
file(MAKE_DIRECTORY "${scratch}/build")

set(failures "")
set(cases 0)

# configure(<prefix> <source> <name> [<argument>...]): configures <source> into <scratch>/build/<name> with the running tree's
# compiler and generator, offline. Sets <prefix>_rc and <prefix>_text, the output and the error output with runs of whitespace as one
# space, because CMake wraps a message at about 80 columns.
function(configure prefix source name)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -G "${GENERATOR}" -S "${source}" -B "${scratch}/build/${name}"
            "-DCMAKE_CXX_COMPILER=${CXX}"
            -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            ${ARGN}
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    string(REGEX REPLACE "[ \t\r\n]+" " " text "${out} ${err}")
    set(${prefix}_rc "${rc}" PARENT_SCOPE)
    set(${prefix}_text "${text}" PARENT_SCOPE)
endfunction()

# configure_root(<prefix> <name> [<argument>...]): the real root, with the tests on, the benchmarks where the running tree has them,
# and the install off.
function(configure_root prefix name)
    configure(${prefix} "${SOURCE_DIR}" "${name}"
        "-DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET=${IXWEBSOCKET_SRC}"
        "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${GOOGLETEST_SRC}"
        "-DFETCHCONTENT_SOURCE_DIR_BACKWARD=${BACKWARD_SRC}"
        "-DFETCHCONTENT_SOURCE_DIR_SPDLOG=${SPDLOG_SRC}"
        "-DFETCHCONTENT_SOURCE_DIR_CLI11=${CLI11_SRC}"
        -DCRYPTOCOGS_BUILD_TESTS=ON
        -DCRYPTOCOGS_INSTALL=OFF
        ${benchmark_arguments}
        ${ARGN})
    set(${prefix}_rc "${${prefix}_rc}" PARENT_SCOPE)
    set(${prefix}_text "${${prefix}_text}" PARENT_SCOPE)
endfunction()

# reports(<out> <text> <source>): the non-target-directive reports in <text>, each as <Error|Warning>|<absolute file>|<line> (<command>).
# CMake prints a file under the top source directory, <source>, relative to it.
function(reports out text source)
    set(found "")
    string(REGEX MATCHALL "CMake (Error|Warning) \\(non-target-directive\\) at [^:]+:[0-9]+ \\([a-z_]+\\)" matches "${text}")
    foreach(match IN LISTS matches)
        string(REGEX MATCH "CMake (Error|Warning) \\(non-target-directive\\) at ([^:]+):([0-9]+) \\(([a-z_]+)\\)" ignored "${match}")
        set(kind "${CMAKE_MATCH_1}")
        set(path "${CMAKE_MATCH_2}")
        set(place "${CMAKE_MATCH_3} (${CMAKE_MATCH_4})")
        file(REAL_PATH "${path}" file BASE_DIRECTORY "${source}")
        list(APPEND found "${kind}|${file}|${place}")
    endforeach()
    set(${out} "${found}" PARENT_SCOPE)
endfunction()

# is_under(<out> <file> <directory>): TRUE when <file> is inside <directory>.
function(is_under out file directory)
    file(REAL_PATH "${directory}" real)
    string(FIND "${file}/" "${real}/" at)
    if(at EQUAL 0)
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

# describe(<out> <report>...): the reports, one to a line, for a message.
function(describe out)
    set(lines "")
    foreach(report IN LISTS ARGN)
        string(REPLACE "|" " " readable "${report}")
        string(APPEND lines "\n      ${readable}")
    endforeach()
    set(${out} "${lines}" PARENT_SCOPE)
endfunction()

# A failed configure exits with a positive number. Anything else, such as the text execute_process gives when it cannot start CMake,
# is not a failure that CMake reported.
function(failed rc out)
    if("${rc}" MATCHES "^[1-9][0-9]*$")
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

# expect_one_error(<label> <rc> <text> <source> <file> <meaning>): the configure failed with exactly one CMake Error, which is the
# non-target-directive report for <file>. <meaning> says what it means when the configure did not fail.
function(expect_one_error label rc text source file meaning)
    reports(found "${text}" "${source}")
    describe(shown ${found})
    string(REGEX MATCHALL "CMake Error" errors "${text}")
    list(LENGTH errors error_count)
    failed("${rc}" did_fail)
    file(REAL_PATH "${file}" real_file)
    string(FIND "${found}" "Error|${real_file}|" first_report)
    if(NOT did_fail)
        string(APPEND failures "\n  ${label}: the configure with ${flags_text} exited ${rc}, want a failure: ${meaning}. "
                               "The reports:${shown}")
    elseif(NOT error_count EQUAL 1 OR NOT first_report EQUAL 0)
        string(APPEND failures "\n  ${label}: the configure failed, but not with the one CMake Error (non-target-directive) for "
                               "${real_file}: ${text}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# ── the real project, deprecations as errors, on every CMake ─────────────────
configure_root(run deprecated -Werror=deprecated)
math(EXPR cases "${cases} + 1")
if(NOT run_rc EQUAL 0)
    string(APPEND failures "\n  deprecated: -Werror=deprecated on the real project exited ${run_rc}, want 0: CMake reports a "
                           "deprecation in this project's CMake code or in a fetched dependency's:\n    ${run_text}")
endif()

if(CMAKE_VERSION VERSION_LESS 4.5)
    file(REMOVE_RECURSE "${scratch}")
    if(NOT failures STREQUAL "")
        message(FATAL_ERROR "test_strict_configure: the configure does not hold on CMake ${CMAKE_VERSION}:${failures}")
    endif()
    message(STATUS "test_strict_configure: ok (1 configure with -Werror=deprecated on CMake ${CMAKE_VERSION}); the strict cases are "
                   "skipped: CMake ${CMAKE_VERSION} has no non-target-directive category, which came with 4.5")
    return()
endif()

# ── the real project, strict, in each configuration ──────────────────────────
foreach(mode IN ITEMS OFF asan tsan)
    set(name "strict-${mode}")
    configure_root(run "${name}" -DCRYPTOCOGS_SANITIZE=${mode} ${strict_flags})
    math(EXPR cases "${cases} + 1")
    reports(found "${run_text}" "${SOURCE_DIR}")
    describe(shown ${found})
    if(NOT run_rc EQUAL 0)
        string(APPEND failures "\n  ${name}: ${flags_text} on the real project exited ${run_rc}, want 0. The reports:${shown}\n"
                               "    ${run_text}")
        continue()
    endif()
    string(FIND "${run_text}" "CMake Error" at)
    if(NOT at EQUAL -1)
        string(APPEND failures "\n  ${name}: the configure exited 0 but printed a CMake Error. The reports:${shown}")
    endif()
    set(googletest_reports 0)
    foreach(report IN LISTS found)
        string(REGEX MATCH "^([A-Za-z]+)\\|([^|]*)\\|(.*)$" ignored "${report}")
        set(file "${CMAKE_MATCH_2}")
        set(fetched FALSE)
        foreach(dependency IN LISTS dependency_dirs)
            is_under(inside "${file}" "${dependency}")
            if(inside)
                set(fetched TRUE)
            endif()
        endforeach()
        if(NOT fetched)
            string(APPEND failures "\n  ${name}: a report for ${file}, which is no fetched dependency's file:${shown}")
        endif()
        is_under(inside "${file}" "${GOOGLETEST_SRC}")
        if(inside)
            math(EXPR googletest_reports "${googletest_reports} + 1")
        endif()
    endforeach()
    if(googletest_reports EQUAL 0)
        string(APPEND failures "\n  ${name}: no CMake Warning (non-target-directive) for a file of googletest, so this proves nothing: "
                               "either CMake no longer reports the category (build-tools' test_cmake_diagnostics says whether "
                               "it does), or the configure no longer reaches googletest")
    endif()
endforeach()

# ── no flags: the demotion changes nothing where the category is off ─────────
configure_root(run lax)
math(EXPR cases "${cases} + 1")
if(NOT run_rc EQUAL 0)
    string(APPEND failures "\n  lax: the configure with no flags exited ${run_rc}, want 0: ${run_text}")
elseif(run_text MATCHES "non-target-directive")
    string(APPEND failures "\n  lax: the configure with no flags says something about the category, which is off without "
                           "${flags_text}: ${run_text}")
endif()

# ── a file of this project: still an error ───────────────────────────────────
# The demotion is for what the root fetches. The root is copied with cmake/, which it includes, and src/, which it always adds, and
# with a directive of its own at the end; the tests, the benchmarks and the install are off, which leaves nothing else to read.
# tests/ and tests/benchmarks/ are named to build_tools_add_target_options, which refuses a name that is no directory, so they are
# made, empty. Nothing adds them here.
set(own "${scratch}/own")
file(MAKE_DIRECTORY "${own}/tests/benchmarks")
file(COPY "${SOURCE_DIR}/CMakeLists.txt" "${SOURCE_DIR}/cmake" "${SOURCE_DIR}/src" DESTINATION "${own}")
file(APPEND "${own}/CMakeLists.txt" "\nadd_compile_options(-Wall)\n")
configure(run "${own}" own-strict
    -DCRYPTOCOGS_BUILD_TESTS=OFF
    -DCRYPTOCOGS_BUILD_BENCHMARKS=OFF
    -DCRYPTOCOGS_INSTALL=OFF
    ${strict_flags})
math(EXPR cases "${cases} + 1")
expect_one_error(own-strict "${run_rc}" "${run_text}" "${own}" "${own}/CMakeLists.txt"
                 "the demotion reached a directive of the root's own")

# ── a parent project: nothing is demoted for it ──────────────────────────────
# The parent includes FetchContent, adds the real root as a subproject with the tests off, and then fetches a dependency of its own
# that makes a non-target directive, as googletest does. The root's include of FetchContent runs in a subproject here, so it must not
# demote for what the parent fetches after it.
set(other "${scratch}/other")
set(parent "${scratch}/parent")
file(MAKE_DIRECTORY "${other}" "${parent}")
file(WRITE "${other}/CMakeLists.txt"
     "cmake_minimum_required(VERSION 4.0)\n"
     "project(other LANGUAGES NONE)\n"
     "include_directories(\${CMAKE_CURRENT_SOURCE_DIR})\n")
file(WRITE "${parent}/CMakeLists.txt"
     "cmake_minimum_required(VERSION 4.0)\n"
     "project(parent LANGUAGES NONE)\n"
     "include(FetchContent)\n"
     "add_subdirectory(\"${SOURCE_DIR}\" cryptocogs)\n"
     "${DECLARE}(other SOURCE_DIR \"${other}\")\n"
     "FetchContent_MakeAvailable(other)\n")
set(parent_arguments -DCRYPTOCOGS_BUILD_TESTS=OFF)

configure(run "${parent}" parent-lax ${parent_arguments})
math(EXPR cases "${cases} + 1")
if(NOT run_rc EQUAL 0)
    string(APPEND failures "\n  parent-lax: the parent with no flags exited ${run_rc}, want 0: ${run_text}")
endif()

configure(run "${parent}" parent-strict ${parent_arguments} ${strict_flags})
math(EXPR cases "${cases} + 1")
expect_one_error(parent-strict "${run_rc}" "${run_text}" "${parent}" "${other}/CMakeLists.txt"
                 "cryptocogs demoted the category for the dependency that the parent fetches after it")

file(REMOVE_RECURSE "${scratch}")
if(NOT failures STREQUAL "")
    message(FATAL_ERROR "test_strict_configure: the strict configure, ${flags_text}, does not hold on CMake ${CMAKE_VERSION}:${failures}")
endif()
message(STATUS "test_strict_configure: ok (${cases} configures, one with -Werror=deprecated and the others with ${flags_text}, on "
               "CMake ${CMAKE_VERSION})")
