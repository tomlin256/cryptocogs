# check_warning_option.cmake — test_warning_option: the warning flags reach the project's own targets, and nothing else (plan
# warnings-as-errors).
#
# Run by ctest as
#   cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DCXX=<compiler> -DCXX_ID=<its CMake id> -DGENERATOR=<generator>
#         -DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> -DIXWEBSOCKET_SRC=<dir> -DGOOGLETEST_SRC=<dir>
#         -DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> [-DGOOGLEBENCHMARK_SRC=<dir>]
#         -P check_warning_option.cmake
# It configures the real top-level project, as check_sanitize_option.cmake and check_clang_tidy_wiring.cmake do, with the
# dependency sources taken from the ones the running build already has, so it needs no network and compiles nothing, and runs
# the warning scan of the copy of build-tools (cmake/shared/checks/check_warning_flags.cmake, whose header says whose a unit is)
# over the compile_commands.json each tree writes. It is given the running tree's compiler and generator, so that what it reads is
# what that tree builds. Every tree is made in <scratch>/build/<name>, and the scratch directory is removed at the end. The names
# are not platform trees (no macos or linux in them), so the build-tree guard does not examine them.
#
# What it holds, case by case:
#
#   - top level, no option, and top level with the other value: the copy's scan passes the tree, given the option's value. So every
#     unit of this project carries the flags that the copy's build_tools_get_warning_flags gives the compiler (build-tools' own
#     test_warnings pins their text), -Werror exactly when the option is true, and nothing that undoes them; at least one unit each
#     is under src/, tests/unit/ and tests/examples/, and at least min_units in all, so that a wrong path or a new layout cannot
#     pass by scanning nothing; and no unit of a dependency carries -Wpedantic or -Werror=deprecated-declarations, at least one such
#     unit having been seen. Those two stand for the whole list: it is applied by one call, and a dependency may set -Wall, -Wextra
#     or -Werror for itself (IXWebSocket sets the first two, google benchmark all three). The cache has an empty CMAKE_CXX_FLAGS,
#     and the option holds the value the case set.
#   - a subproject: a parent project that adds the checkout, with the tests off and an executable of its own that links
#     cryptocogs::common. The copy's scan, in its parent mode, passes the tree: neither the executable's unit nor a unit of
#     cryptocogs carries any of the flags; the option is not in the parent's cache; CMAKE_CXX_FLAGS is as the parent left it; no
#     library of this project passes INTERFACE_COMPILE_OPTIONS.
#   - benchmarks, when the running tree has google benchmark (GOOGLEBENCHMARK_SRC): one more tree with them on, and the copy's
#     scan holds the benchmark units to the flags like the rest.
#
# SOURCE_DIR is a parameter so that a hand-made change can be made to a scratch copy of the repo and must fail here.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS SOURCE_DIR SCRATCH_ROOT CXX CXX_ID GENERATOR NLOHMANN_JSON_SRC TOMLPLUSPLUS_SRC IXWEBSOCKET_SRC
                          GOOGLETEST_SRC BACKWARD_SRC SPDLOG_SRC CLI11_SRC)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR
            "usage: cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DCXX=<compiler> -DCXX_ID=<id> -DGENERATOR=<generator> "
            "-DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> -DIXWEBSOCKET_SRC=<dir> -DGOOGLETEST_SRC=<dir> "
            "-DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> [-DGOOGLEBENCHMARK_SRC=<dir>] "
            "-P check_warning_option.cmake")
    endif()
endforeach()
include("${SOURCE_DIR}/cmake/shared/modules/build_tools_warnings.cmake")

# The flags this compiler gets, from the copy's module, as the root and the scan take them. A compiler that gets none cannot be
# held to anything here, and the scan refuses it.
build_tools_get_warning_flags(want_flags "${CXX_ID}" OFF)
if(NOT want_flags)
    message(STATUS "test_warning_option: skipped, a ${CXX_ID} compiler gets no warning flags")
    return()
endif()

# The default of CRYPTOCOGS_WARNINGS_AS_ERRORS in the root, which this test holds: on (plan warnings-as-errors, D2), so that every
# build is strict, CI's and the sanitizer jobs' included, and no workflow has to ask for it. Changing the root's default without
# this line fails the test, and so does the other way round.
set(DEFAULT_WERROR ON)
if(DEFAULT_WERROR)
    set(OTHER_WERROR OFF)
else()
    set(OTHER_WERROR ON)
endif()

# Fewer units than these and the scan has read nothing worth the name: a tree of the project builds every venue here, and holds
# some hundred of the project's units; the parent's tree holds the project's libraries alone, some thirty, and its own one.
set(min_units 50)
set(min_parent_units 20)

set(scratch "${SCRATCH_ROOT}/warning_option")
file(REMOVE_RECURSE "${scratch}")
file(MAKE_DIRECTORY "${scratch}/build")

set(failures "")
set(trees 0)

# Configure a project into <scratch>/build/<name>. Sets <prefix>_rc, <prefix>_text (stdout and stderr) and <prefix>_cache (the
# tree's CMakeCache.txt); the copy's scan reads the tree's compile_commands.json itself.
function(configure_tree prefix name project_dir)
    set(tree "${scratch}/build/${name}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -S "${project_dir}" -B "${tree}" -G "${GENERATOR}"
            "-DCMAKE_CXX_COMPILER=${CXX}"
            -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET=${IXWEBSOCKET_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${GOOGLETEST_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_BACKWARD=${BACKWARD_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_SPDLOG=${SPDLOG_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_CLI11=${CLI11_SRC}"
            ${ARGN}
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    set(cache "")
    if(EXISTS "${tree}/CMakeCache.txt")
        file(READ "${tree}/CMakeCache.txt" cache)
    endif()
    set(${prefix}_rc "${rc}" PARENT_SCOPE)
    set(${prefix}_text "${out}\n${err}" PARENT_SCOPE)
    set(${prefix}_cache "${cache}" PARENT_SCOPE)
    math(EXPR n "${trees} + 1")
    set(trees "${n}" PARENT_SCOPE)
endfunction()

function(expect_configures label prefix)
    if(NOT ${prefix}_rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the configure failed (${${prefix}_rc}): ${${prefix}_text}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The tree's cache holds a whole line, such as CRYPTOCOGS_WARNINGS_AS_ERRORS:BOOL=OFF.
function(expect_cache label prefix line)
    string(FIND "\n${${prefix}_cache}\n" "\n${line}\n" at)
    if(at EQUAL -1)
        string(APPEND failures "\n  ${label}: the cache does not hold '${line}'")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The tree's cache has no entry of that name, whatever its type.
function(expect_no_cache_entry label prefix name)
    string(FIND "\n${${prefix}_cache}" "\n${name}:" at)
    if(NOT at EQUAL -1)
        string(APPEND failures "\n  ${label}: the cache holds ${name}, want it absent")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The copy's scan passes the project's tree <scratch>/build/<name>: its units are held to the flags with the option at <werror>,
# and each directory of <directories>, relative to the checkout, holds one of them.
function(expect_scan label name werror directories)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DBINARY_DIR=${scratch}/build/${name}" "-DSOURCE_DIR=${SOURCE_DIR}" "-DCOMPILER_ID=${CXX_ID}"
            "-DWARNINGS_AS_ERRORS=${werror}" "-DDIRECTORIES=${directories}" "-DMIN_UNITS=${min_units}"
            -P "${SOURCE_DIR}/cmake/shared/checks/check_warning_flags.cmake"
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the copy's scan refused the tree (${rc}):\n${out}${err}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The copy's scan, in its parent mode, passes the parent's tree <scratch>/build/<name>, whose own unit is <parent_unit>.
function(expect_parent_scan label name parent_unit)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DBINARY_DIR=${scratch}/build/${name}" "-DSOURCE_DIR=${SOURCE_DIR}" "-DCOMPILER_ID=${CXX_ID}"
            "-DPARENT_UNIT=${parent_unit}" "-DMIN_UNITS=${min_parent_units}"
            -P "${SOURCE_DIR}/cmake/shared/checks/check_warning_flags.cmake"
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the copy's scan refused the parent's tree (${rc}):\n${out}${err}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# ── top level, no option ───────────────────────────────────────────────────────────────────────────
configure_tree(a no-option "${SOURCE_DIR}")
expect_configures("no option" a)
if(a_rc EQUAL 0)
    expect_scan("no option" no-option ${DEFAULT_WERROR} "src;tests/unit;tests/examples")
endif()
expect_cache("no option" a "CRYPTOCOGS_WARNINGS_AS_ERRORS:BOOL=${DEFAULT_WERROR}")
expect_cache("no option" a "CMAKE_CXX_FLAGS:STRING=")

# ── top level, the other value ─────────────────────────────────────────────────────────────────────
configure_tree(b other-value "${SOURCE_DIR}" -DCRYPTOCOGS_WARNINGS_AS_ERRORS=${OTHER_WERROR})
expect_configures("=${OTHER_WERROR}" b)
if(b_rc EQUAL 0)
    expect_scan("=${OTHER_WERROR}" other-value ${OTHER_WERROR} "src;tests/unit;tests/examples")
endif()
expect_cache("=${OTHER_WERROR}" b "CRYPTOCOGS_WARNINGS_AS_ERRORS:BOOL=${OTHER_WERROR}")
expect_cache("=${OTHER_WERROR}" b "CMAKE_CXX_FLAGS:STRING=")

# ── a subproject ───────────────────────────────────────────────────────────────────────────────────
file(MAKE_DIRECTORY "${scratch}/parent")
file(WRITE "${scratch}/parent/consumer.cpp" "int main() { return 0; }\n")
file(WRITE "${scratch}/parent/CMakeLists.txt.in" [=[
cmake_minimum_required(VERSION 4.0)
project(parent LANGUAGES CXX)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)
set(flags_before "${CMAKE_CXX_FLAGS}")

add_subdirectory("@SOURCE_DIR@" cryptocogs)

# A consumer's compile flags are its own: the project's warning flags must reach it neither through the cache nor through the
# libraries it links.
if(NOT "${CMAKE_CXX_FLAGS}" STREQUAL "${flags_before}")
    message(FATAL_ERROR "cryptocogs changed its parent's CMAKE_CXX_FLAGS from '${flags_before}' to '${CMAKE_CXX_FLAGS}'")
endif()
if(DEFINED CACHE{CRYPTOCOGS_WARNINGS_AS_ERRORS})
    message(FATAL_ERROR "cryptocogs put CRYPTOCOGS_WARNINGS_AS_ERRORS in its parent's cache")
endif()
foreach(library IN ITEMS exchange_common exchange_http kraken binance coinbase cryptocom revolutx)
    if(TARGET ${library})
        get_target_property(options ${library} INTERFACE_COMPILE_OPTIONS)
        if(options)
            message(FATAL_ERROR "${library} passes compile options to its consumers: ${options}")
        endif()
    endif()
endforeach()

add_executable(consumer consumer.cpp)
target_link_libraries(consumer PRIVATE cryptocogs::common)
]=])
file(READ "${scratch}/parent/CMakeLists.txt.in" parent_text)
string(REPLACE "@SOURCE_DIR@" "${SOURCE_DIR}" parent_text "${parent_text}")
file(WRITE "${scratch}/parent/CMakeLists.txt" "${parent_text}")
configure_tree(c parent "${scratch}/parent" -DCRYPTOCOGS_BUILD_TESTS=OFF)
expect_configures("subproject" c)
if(c_rc EQUAL 0)
    expect_parent_scan("subproject" parent "${scratch}/parent/consumer.cpp")
endif()
expect_no_cache_entry("subproject" c CRYPTOCOGS_WARNINGS_AS_ERRORS)

# ── benchmarks, where the running tree has google benchmark ────────────────────────────────────────
if(DEFINED GOOGLEBENCHMARK_SRC AND NOT "${GOOGLEBENCHMARK_SRC}" STREQUAL "")
    if(NOT EXISTS "${GOOGLEBENCHMARK_SRC}/CMakeLists.txt")
        string(APPEND failures "\n  benchmarks: GOOGLEBENCHMARK_SRC '${GOOGLEBENCHMARK_SRC}' is not google benchmark's sources")
    else()
        configure_tree(d benchmarks "${SOURCE_DIR}" -DCRYPTOCOGS_BUILD_BENCHMARKS=ON
            "-DFETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK=${GOOGLEBENCHMARK_SRC}")
        expect_configures("benchmarks" d)
        if(d_rc EQUAL 0)
            expect_scan("benchmarks" benchmarks ${DEFAULT_WERROR} "src;tests/unit;tests/examples;tests/benchmarks")
        endif()
    endif()
endif()

file(REMOVE_RECURSE "${scratch}")

if(failures)
    message(FATAL_ERROR "test_warning_option failed:${failures}")
endif()
message(STATUS "test_warning_option: ok (${trees} trees: the flags are on every unit of this project and on no dependency's, "
               "-Werror follows the option, and a subproject keeps its own flags)")
