# check_clang_tidy_wiring.cmake — test_clang_tidy_wiring: the root CMakeLists.txt wires the clang-tidy gate of the copy of
# build-tools: it refuses a tool that it cannot run, and a tool with the tests off, before it fetches anything; a parent's tree
# never meets the gate; and with a tool the root registers the gate over its real targets.
#
# Run by ctest as
#   cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> -DIXWEBSOCKET_SRC=<dir>
#         -DGOOGLETEST_SRC=<dir> -DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> -P check_clang_tidy_wiring.cmake
# The *_SRC are the dependency sources the running build already fetched, so that no configure here needs the network. The real
# root CMakeLists.txt is configured six times: a tool no host has; a tool with the tests off; the root as a subdirectory of another
# project, with a tool no host has; the root below a parent that has included a copy of build-tools of its own, one with no
# build_tools_clang_tidy.cmake, as every release before 1.0.0; and the gate on over the real targets, with no sanitizer and with
# asan, where the registration is seen at the root and clang_tidy_units compares it with the compile database that the same
# configure wrote. The tool is `sh`, which is never run, and `ctest --show-only=json-v1` says what was registered, so nothing here
# needs clang-tidy.
#
# The gate itself, the copy's modules/build_tools_clang_tidy.cmake, is build-tools' to hold: its own tests hold the functions,
# the walk of the targets, the units check and the canaries, over stub projects and with a real clang-tidy. What this holds is the
# root's use of it: that the tool is resolved before the first fetch, and refused with the tests off; that a parent never meets
# the module, which build-tools would compare with the parent's copy; and that the call registers the units of every adapter and
# none of a dependency or of the sanitizer trees' canaries, whose defects are deliberate, with the checkout's .clang-tidy and
# CRYPTOCOGS_CLANG_TIDY_ARGS.
#
# SOURCE_DIR is a parameter so that a hand-made change can be made to a scratch copy of the repo and must fail here.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS SOURCE_DIR SCRATCH_ROOT NLOHMANN_JSON_SRC TOMLPLUSPLUS_SRC IXWEBSOCKET_SRC GOOGLETEST_SRC
                         BACKWARD_SRC SPDLOG_SRC CLI11_SRC)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR
            "usage: cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir> "
            "-DIXWEBSOCKET_SRC=<dir> -DGOOGLETEST_SRC=<dir> -DBACKWARD_SRC=<dir> -DSPDLOG_SRC=<dir> -DCLI11_SRC=<dir> "
            "-P check_clang_tidy_wiring.cmake")
    endif()
endforeach()

set(scratch "${SCRATCH_ROOT}/clang_tidy_wiring")
file(REMOVE_RECURSE "${scratch}")

# A failure is recorded in a global property, because the helpers below call this from inside one another and a variable
# set in a parent scope would reach only the helper's. Its arguments are joined as they are, so that a long message may be
# written as several strings and a configure's output, which can hold a ;, is kept whole.
function(fail)
    set(what "")
    math(EXPR last "${ARGC} - 1")
    foreach(i RANGE ${last})
        string(APPEND what "${ARGV${i}}")
    endforeach()
    set_property(GLOBAL APPEND_STRING PROPERTY WIRING_FAILURES "\n  ${what}")
endfunction()

# The names of the registered tests, sorted.
function(test_names json out)
    string(JSON count LENGTH "${json}" tests)
    set(names "")
    if(count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach(i RANGE ${last})
            string(JSON name GET "${json}" tests ${i} name)
            list(APPEND names "${name}")
        endforeach()
    endif()
    list(SORT names)
    set(${out} "${names}" PARENT_SCOPE)
endfunction()

# The index of the test called <name> in the JSON, or -1.
function(test_index json name out)
    string(JSON count LENGTH "${json}" tests)
    set(found -1)
    if(count GREATER 0)
        math(EXPR last "${count} - 1")
        foreach(i RANGE ${last})
            string(JSON candidate GET "${json}" tests ${i} name)
            if(candidate STREQUAL name)
                set(found ${i})
            endif()
        endforeach()
    endif()
    set(${out} ${found} PARENT_SCOPE)
endfunction()

# The command of the test called <name>, as a list. It fails the case if there is no such test.
function(test_command json name out)
    test_index("${json}" "${name}" i)
    set(command "")
    if(i EQUAL -1)
        fail("no test is called ${name}")
    else()
        string(JSON count LENGTH "${json}" tests ${i} command)
        math(EXPR last "${count} - 1")
        foreach(j RANGE ${last})
            string(JSON word GET "${json}" tests ${i} command ${j})
            list(APPEND command "${word}")
        endforeach()
    endif()
    set(${out} "${command}" PARENT_SCOPE)
endfunction()

# The six tests of the gate itself, beside the units' own.
set(proofs
    clang_tidy_version clang_tidy_checks clang_tidy_units
    clang_tidy_canary_source clang_tidy_canary_own_header clang_tidy_canary_dependency_header)

# The test of the unit <source>, an absolute path below the checkout, as the copy names it: clang_tidy_ and the unit's path below
# the checkout without its extension, with / as _.
function(unit_test_name source out)
    file(RELATIVE_PATH relative "${SOURCE_DIR}" "${source}")
    string(REGEX REPLACE "\\.[^./]*$" "" relative "${relative}")
    string(REPLACE "/" "_" name "clang_tidy_${relative}")
    set(${out} "${name}" PARENT_SCOPE)
endfunction()

# The trees are named 'scratch' and the like, which the build-tree guard does not examine.
file(MAKE_DIRECTORY "${scratch}/real")

# Configure the real root into <name> and check the outcome. EXPECT is 'refused' or 'configures'; WORDS must all be in a
# refusal's message, which is compared word by word because CMake wraps its errors.
function(configure_root name)
    cmake_parse_arguments(PARSE_ARGV 1 arg "" "EXPECT" "WORDS;ARGS")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -S "${SOURCE_DIR}" -B "${scratch}/real/${name}" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
                ${arg_ARGS}
        RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
    if(arg_EXPECT STREQUAL "configures")
        if(NOT "${status}" STREQUAL "0")
            fail("${name}: the root did not configure, want it to:\n${out}\n${err}")
        endif()
    else()
        string(REGEX REPLACE "[ \t\r\n]+" " " words "${err}")
        if("${status}" STREQUAL "0")
            fail("${name}: the root configured, want a configure error")
        endif()
        foreach(word IN LISTS arg_WORDS)
            string(FIND "${words}" "${word}" at)
            if(at EQUAL -1)
                fail("${name}: the root's error does not say '${word}':\n${err}")
            endif()
        endforeach()
    endif()
endfunction()

# A tool no host has: the root resolves the tool before its first dependency. FETCHCONTENT_FULLY_DISCONNECTED is on and no
# source directory is given, so a root that went on to fetch nlohmann_json would fail there with another message, and the
# words below would be missing.
configure_root(missing_tool EXPECT refused
    ARGS -DCRYPTOCOGS_CLANG_TIDY=no-such-clang-tidy-for-cryptocogs
    WORDS "CRYPTOCOGS_CLANG_TIDY=no-such-clang-tidy-for-cryptocogs" "not a command or a path")

# A tool with the tests off: the clang_tidy_ tests are registered with the tests, so this is a gate that would be silently
# absent.
configure_root(tests_off EXPECT refused
    ARGS -DCRYPTOCOGS_CLANG_TIDY=sh -DCRYPTOCOGS_BUILD_TESTS=OFF
    WORDS "CRYPTOCOGS_CLANG_TIDY" "CRYPTOCOGS_BUILD_TESTS")

# The root as a subdirectory of another project never looks at the variable: a tool no host has, and the tests off, and it
# configures. The two header-only dependencies it fetches are the sources this build already has, so there is no network.
file(WRITE "${scratch}/parent/CMakeLists.txt"
    "cmake_minimum_required(VERSION 4.0)\n"
    "project(parent LANGUAGES NONE)\n"
    "add_subdirectory(\"${SOURCE_DIR}\" cryptocogs)\n")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${scratch}/parent" -B "${scratch}/parent/build/scratch"
            -DCRYPTOCOGS_BUILD_TESTS=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            -DCRYPTOCOGS_CLANG_TIDY=no-such-clang-tidy-for-cryptocogs
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT "${status}" STREQUAL "0")
    fail("as a subdirectory with CRYPTOCOGS_CLANG_TIDY set to a tool no host has, the root did not configure, want it to "
         "ignore the variable:\n${out}\n${err}")
endif()

# The root as a subdirectory of a project that has included a copy of build-tools of its own first, one with no
# build_tools_clang_tidy.cmake, as every release before 1.0.0. Below the top level the root never includes the copy's clang-tidy
# module, whatever CRYPTOCOGS_CLANG_TIDY holds, here empty: where it did, build-tools would stop the configure, since the first copy
# has no such module.
set(old_copy "${scratch}/parent_old_copy/copy")
file(COPY "${SOURCE_DIR}/cmake/shared/" DESTINATION "${old_copy}")
file(REMOVE "${old_copy}/modules/build_tools_clang_tidy.cmake")
file(WRITE "${scratch}/parent_old_copy/CMakeLists.txt"
    "cmake_minimum_required(VERSION 4.0)\n"
    "project(parent LANGUAGES NONE)\n"
    "include(\"${old_copy}/modules/build_tools_warnings.cmake\")\n"
    "add_subdirectory(\"${SOURCE_DIR}\" cryptocogs)\n")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${scratch}/parent_old_copy" -B "${scratch}/parent_old_copy/build/scratch"
            -DCRYPTOCOGS_BUILD_TESTS=OFF -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT "${status}" STREQUAL "0")
    fail("as a subdirectory of a project whose own copy of build-tools has no build_tools_clang_tidy.cmake, the root did not "
         "configure, want it to leave the module out below the top level:\n${out}\n${err}")
endif()

# The gate on over the real targets: the root with its tests on, over the dependency sources this build already has, and `sh`
# as the tool, which is never run. The dependencies are named into this build's _deps, which is in the checkout: only the
# _deps rule keeps their sources out, so this is where a regression in it would show. What is checked is what the root
# registers at its end: the six proofs, a unit for every source under src/ (every adapter is on by default, so every one is
# built) and none for a dependency's or the build tree's, and then clang_tidy_units, a cmake -P script, over the compile
# database that this very configure wrote.
set(tree "${scratch}/real/gate_on")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${SOURCE_DIR}" -B "${tree}" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET=${IXWEBSOCKET_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${GOOGLETEST_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_BACKWARD=${BACKWARD_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_SPDLOG=${SPDLOG_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_CLI11=${CLI11_SRC}"
            -DCRYPTOCOGS_CLANG_TIDY=sh
            "-DCRYPTOCOGS_CLANG_TIDY_ARGS=--extra-one;--extra-two=2"
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT "${status}" STREQUAL "0")
    fail("the real root with the gate on did not configure:\n${out}\n${err}")
else()
    execute_process(
        COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${tree}" -R "^clang_tidy_" --show-only=json-v1
        RESULT_VARIABLE status OUTPUT_VARIABLE json ERROR_VARIABLE err)
    if(NOT "${status}" STREQUAL "0")
        fail("ctest could not list the real root's clang_tidy_ tests:\n${err}")
    else()
        test_names("${json}" names)
        foreach(proof IN LISTS proofs)
            if(NOT proof IN_LIST names)
                fail("the real root did not register ${proof}")
            endif()
        endforeach()
        file(GLOB_RECURSE library_sources "${SOURCE_DIR}/src/*.cpp")
        foreach(source IN LISTS library_sources)
            unit_test_name("${source}" unit)
            if(NOT unit IN_LIST names)
                fail("the real root did not register ${unit} for ${source}")
            endif()
        endforeach()
        foreach(name IN LISTS names)
            if(name MATCHES "_deps|^clang_tidy_build_")
                fail("the real root registered ${name}, a dependency's or the build tree's source")
            endif()
        endforeach()
        # What a unit is handed: the tool as a path, the compile database of this tree, the config file of the checkout, the
        # caller's extras from CRYPTOCOGS_CLANG_TIDY_ARGS in order, and the file last.
        test_command("${json}" clang_tidy_src_kraken_auth command)
        list(POP_FRONT command tool_path)
        # ctest finds a bare command name on the PATH it runs with, so the listing cannot tell a resolved tool from one
        # that was not; the file the configure wrote can. The registration must hold the path find_program gave.
        file(READ "${tree}/CTestTestfile.cmake" ctest_file)
        string(REGEX MATCH "add_test\\([^ \n]*clang_tidy_src_kraken_auth[^ \n]* +(\"|\\[=\\[)/" resolved "${ctest_file}")
        if("${resolved}" STREQUAL "")
            fail("the real root registered a unit with a command that is not the absolute path of the tool: see "
                 "${tree}/CTestTestfile.cmake")
        endif()
        foreach(want IN ITEMS "-p;${tree}" "--config-file=${SOURCE_DIR}/.clang-tidy" "--extra-one;--extra-two=2"
                              "--extra-two=2;${SOURCE_DIR}/src/kraken/auth.cpp")
            string(FIND "${command}" "${want}" at)
            if(at EQUAL -1)
                fail("the real root hands a unit '${command}', want '${want}' in it")
            endif()
        endforeach()
        execute_process(
            COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${tree}" -R "^clang_tidy_units$" --output-on-failure
            RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
        if(NOT "${status}" STREQUAL "0")
            fail("clang_tidy_units failed in the real root's tree:\n${out}\n${err}")
        endif()
    endif()
endif()

# The gate on in an asan configuration, where tests/CMakeLists.txt makes the sanitizer canaries into targets: their defects are
# deliberate, so the root's call leaves tests/sanitize_checks/canaries out and registers no test for them, and clang_tidy_units,
# which the call gives the same directory, holds the other units to the compile database, which lists the canaries.
set(tree "${scratch}/real/gate_on_asan")
execute_process(
    COMMAND "${CMAKE_COMMAND}" -S "${SOURCE_DIR}" -B "${tree}" -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_IXWEBSOCKET=${IXWEBSOCKET_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_GOOGLETEST=${GOOGLETEST_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_BACKWARD=${BACKWARD_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_SPDLOG=${SPDLOG_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_CLI11=${CLI11_SRC}"
            -DCRYPTOCOGS_SANITIZE=asan
            -DCRYPTOCOGS_CLANG_TIDY=sh
    RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
if(NOT "${status}" STREQUAL "0")
    fail("the real root with the gate on and asan did not configure:\n${out}\n${err}")
else()
    set(canaries "${SOURCE_DIR}/tests/sanitize_checks/canaries")
    file(READ "${tree}/compile_commands.json" database)
    string(FIND "${database}" "\"${canaries}/canary_asan.cpp\"" at)
    if(at EQUAL -1)
        fail("the asan tree's compile database lists no ${canaries}/canary_asan.cpp, so the canaries are no targets there and "
             "this case shows nothing")
    endif()
    execute_process(
        COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${tree}" -R "^clang_tidy_" --show-only=json-v1
        RESULT_VARIABLE status OUTPUT_VARIABLE json ERROR_VARIABLE err)
    if(NOT "${status}" STREQUAL "0")
        fail("ctest could not list the asan tree's clang_tidy_ tests:\n${err}")
    else()
        test_names("${json}" names)
        foreach(want IN LISTS proofs ITEMS clang_tidy_src_kraken_auth)
            if(NOT want IN_LIST names)
                fail("the real root with asan did not register ${want}")
            endif()
        endforeach()
        foreach(name IN LISTS names)
            if(name MATCHES "^clang_tidy_tests_sanitize_checks_canaries_")
                fail("the real root with asan registered ${name}, a sanitizer canary, whose defects are deliberate")
            endif()
        endforeach()
        execute_process(
            COMMAND "${CMAKE_CTEST_COMMAND}" --test-dir "${tree}" -R "^clang_tidy_units$" --output-on-failure
            RESULT_VARIABLE status OUTPUT_VARIABLE out ERROR_VARIABLE err)
        if(NOT "${status}" STREQUAL "0")
            fail("clang_tidy_units failed in the asan tree:\n${out}\n${err}")
        endif()
    endif()
endif()

file(REMOVE_RECURSE "${scratch}")
get_property(failures GLOBAL PROPERTY WIRING_FAILURES)
if(NOT "${failures}" STREQUAL "")
    message(FATAL_ERROR "the clang-tidy tests are wrongly wired:${failures}")
endif()
message(STATUS "the root refuses a tool it cannot run, and a tool with the tests off, before it fetches anything; a parent's tree "
               "never meets the gate; and with a tool the root registers every adapter's units, no dependency's and no "
               "sanitizer canary's, with the checkout's config file and the extra arguments")
