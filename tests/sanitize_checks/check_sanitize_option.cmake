# check_sanitize_option.cmake — test_sanitize_option: the CRYPTOCOGS_SANITIZE option in the root CMakeLists.txt
# reaches the project's own targets (plan sanitizer-option-and-presets).
#
# Run by ctest as
#   cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DNLOHMANN_JSON_SRC=<dir> -DTOMLPLUSPLUS_SRC=<dir>
#         -P check_sanitize_option.cmake
# It configures the real top-level project, as test_tree_name does with the copy's checks/check_tree_name.cmake, with
# the tests off and the two dependencies it still fetches taken from the sources the running build already has, so it
# needs no network and compiles nothing. Every tree is made in <scratch>/build/<name>, and the scratch directory is
# removed at the end.
# The names are not platform trees (no macos or linux in them), so the build-tree guard does not examine them.
#
# What it holds, from the compile_commands.json each tree writes:
#
#   - with no option, the status line is absent, the cache says OFF and no unit has a -fsanitize option;
#   - with asan or tsan, the status line names the mode, and the coverage scan of the copy of build-tools
#     (cmake/shared/checks/check_sanitizer_coverage.cmake) passes the tree: every unit carries every compile option of the
#     mode, which the copy's module gives, and none undoes one. The trees hold the project's libraries alone, some thirty
#     units, and the scan refuses fewer than min_units below. They link nothing, so the scan reads no link side;
#   - a mistyped mode stops the configure, naming the value and listing the modes;
#   - a project that adds this one and sets a mode has this one's units instrumented and its own left alone, also when
#     it has included a copy of build-tools of its own whose modules are this one's;
#   - below the top level the root includes the copy's build_tools_sanitizers.cmake only where the mode is neither "" nor
#     OFF, compared as text: a project that adds this one and sets off is stopped by the module, naming the option, as a
#     mistyped mode is;
#   - a project that adds this one with no mode, OFF or "", never meets this one's copy of build-tools, so one with a copy
#     that has no build_tools_sanitizers.cmake, as every release of build-tools before 0.3.0, configures; with a mode, such
#     a project is stopped by build-tools, and the refusal names that module;
#   - below the top level the root never includes the copy's build_tools_warnings.cmake, even with a mode set, when it does
#     include the copy's other modules: a project that adds this one with a mode, and has a copy of build-tools of its own
#     whose build_tools_warnings.cmake is another, configures, and has this one's units instrumented and its own left alone.
#     build-tools would stop it, naming that module, if the root included it there.
#
# The tests are off here, so the units are the project's own libraries. That is what this proves: that the root file
# applies the options at all. The fetched dependencies, and every executable, are held by test_sanitizer_coverage in
# a sanitizer tree, where they exist.
#
# SOURCE_DIR is a parameter so that a hand-made change can be made to a scratch copy of the repo and must fail here.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS SOURCE_DIR SCRATCH_ROOT NLOHMANN_JSON_SRC TOMLPLUSPLUS_SRC)
    if(NOT DEFINED ${required})
        message(FATAL_ERROR
            "usage: cmake -DSOURCE_DIR=<repo> -DSCRATCH_ROOT=<dir> -DNLOHMANN_JSON_SRC=<dir> "
            "-DTOMLPLUSPLUS_SRC=<dir> -P check_sanitize_option.cmake")
    endif()
endforeach()
include("${SOURCE_DIR}/cmake/shared/modules/build_tools_sanitizers.cmake")

# Fewer units than this and the scan has read nothing worth the name: the project's libraries alone are some thirty.
set(min_units 20)

set(scratch "${SCRATCH_ROOT}/sanitize_option")
file(REMOVE_RECURSE "${scratch}")
file(MAKE_DIRECTORY "${scratch}/build")

set(failures "")

# Configure <source> into <scratch>/build/<name>. Sets <prefix>_rc, <prefix>_text (stdout and stderr) and
# <prefix>_db (the tree's compile_commands.json, or empty if it wrote none).
function(configure_from prefix source name)
    set(tree "${scratch}/build/${name}")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" -S "${source}" -B "${tree}"
            -DCRYPTOCOGS_BUILD_TESTS=OFF
            -DFETCHCONTENT_FULLY_DISCONNECTED=ON
            "-DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${NLOHMANN_JSON_SRC}"
            "-DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${TOMLPLUSPLUS_SRC}"
            ${ARGN}
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    set(db "")
    if(EXISTS "${tree}/compile_commands.json")
        file(READ "${tree}/compile_commands.json" db)
    endif()
    set(${prefix}_rc "${rc}" PARENT_SCOPE)
    set(${prefix}_text "${out}\n${err}" PARENT_SCOPE)
    set(${prefix}_db "${db}" PARENT_SCOPE)
endfunction()

# The same for the real project.
function(configure_tree prefix name)
    configure_from(${prefix} "${SOURCE_DIR}" ${name} ${ARGN})
    set(${prefix}_rc "${${prefix}_rc}" PARENT_SCOPE)
    set(${prefix}_text "${${prefix}_text}" PARENT_SCOPE)
    set(${prefix}_db "${${prefix}_db}" PARENT_SCOPE)
endfunction()

function(expect_configures label prefix)
    if(NOT ${prefix}_rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the configure failed (${${prefix}_rc}): ${${prefix}_text}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The configure must stop, and its output must contain each text in ARGN. CMake word-wraps a FATAL_ERROR, which can split a
# text across two lines: compare the words.
function(expect_refused label prefix)
    if(${prefix}_rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the configure succeeded, want it refused")
    else()
        string(REGEX REPLACE "[ \t\r\n]+" " " words "${${prefix}_text}")
        foreach(needle IN LISTS ARGN)
            string(FIND "${words}" "${needle}" at)
            if(at EQUAL -1)
                string(APPEND failures "\n  ${label}: the output does not contain '${needle}': ${${prefix}_text}")
            endif()
        endforeach()
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The configure's output must (or must not) contain a text.
function(expect_output label prefix needle want_present)
    string(FIND "${${prefix}_text}" "${needle}" at)
    if(want_present AND at EQUAL -1)
        string(APPEND failures "\n  ${label}: the output does not contain '${needle}': ${${prefix}_text}")
    elseif(NOT want_present AND NOT at EQUAL -1)
        string(APPEND failures "\n  ${label}: the output contains '${needle}', want it absent")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# No translation unit in the tree's compile_commands.json has an option that starts with -fsanitize.
function(expect_no_sanitize_option label prefix)
    string(FIND "${${prefix}_db}" "-fsanitize" at)
    if(NOT at EQUAL -1)
        string(APPEND failures "\n  ${label}: compile_commands.json has a -fsanitize option, want none")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# The coverage scan of the copy of build-tools passes the tree <scratch>/build/<name> for <mode>. The scan takes the mode's
# options from the copy's module, as the root does, and reads the compile side alone: the tree links nothing.
function(expect_coverage label name mode)
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${scratch}/build/${name}" "-DMODE=${mode}" "-DMIN_UNITS=${min_units}"
            -P "${SOURCE_DIR}/cmake/shared/checks/check_sanitizer_coverage.cmake"
        RESULT_VARIABLE rc
        OUTPUT_VARIABLE out
        ERROR_VARIABLE err)
    if(NOT rc EQUAL 0)
        string(APPEND failures "\n  ${label}: the copy's coverage scan refused the tree (${rc}):\n${out}${err}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# ── no option: nothing changes ─────────────────────────────────────────────────────────────────────
configure_tree(a opt-default)
expect_configures("no option" a)
expect_output("no option" a "cryptocogs: sanitizer" FALSE)
expect_no_sanitize_option("no option" a)
if(EXISTS "${scratch}/build/opt-default/CMakeCache.txt")
    file(READ "${scratch}/build/opt-default/CMakeCache.txt" cache)
    if(NOT cache MATCHES "(^|\n)CRYPTOCOGS_SANITIZE:STRING=OFF\n")
        string(APPEND failures "\n  no option: the cache does not hold CRYPTOCOGS_SANITIZE:STRING=OFF")
    endif()
endif()

# ── each mode: the status line, and the copy's coverage scan passes the tree ───────────────────────
foreach(mode IN ITEMS asan tsan)
    configure_tree(m opt-${mode} -DCRYPTOCOGS_SANITIZE=${mode})
    expect_configures("${mode}" m)
    expect_output("${mode}" m "cryptocogs: sanitizer '${mode}'" TRUE)
    if(m_rc EQUAL 0)
        expect_coverage("${mode}" opt-${mode} ${mode})
    endif()
endforeach()

# ── a mistyped mode stops the configure, naming the value and the modes ────────────────────────────
configure_tree(b opt-bad -DCRYPTOCOGS_SANITIZE=adress)
expect_refused("adress" b "CRYPTOCOGS_SANITIZE='adress'" "OFF, asan, tsan")

# ── a project that adds this one ────────────────────────────────────────────────────────────────────
# Three copies of build-tools for such a project to include before it adds this one: one that is this one's, one that has
# no build_tools_sanitizers.cmake, as no release of build-tools before 0.3.0 has, and one whose build_tools_warnings.cmake is
# another, as another release's may be, and whose other modules are this one's.
file(COPY "${SOURCE_DIR}/cmake/shared/" DESTINATION "${scratch}/same_copy")
file(COPY "${SOURCE_DIR}/cmake/shared/" DESTINATION "${scratch}/older_copy")
file(REMOVE "${scratch}/older_copy/modules/build_tools_sanitizers.cmake")
file(COPY "${SOURCE_DIR}/cmake/shared/" DESTINATION "${scratch}/other_warnings_copy")
file(APPEND "${scratch}/other_warnings_copy/modules/build_tools_warnings.cmake" "# another release of this module\n")

# Writes <scratch>/<name>, a project with a library of its own that adds this one, after including the module of the copy
# in <scratch>/<copy> that gives options to targets, where <copy> is not empty.
function(write_parent name copy)
    set(include_line "")
    if(NOT copy STREQUAL "")
        set(include_line "include(\"${scratch}/${copy}/modules/build_tools_target_options.cmake\")\n")
    endif()
    file(WRITE "${scratch}/${name}/own.cpp" "int own() { return 0; }\n")
    file(WRITE "${scratch}/${name}/CMakeLists.txt"
        "cmake_minimum_required(VERSION 4.0)\n"
        "project(parent LANGUAGES CXX)\n"
        "set(CMAKE_EXPORT_COMPILE_COMMANDS ON)\n"
        "${include_line}"
        "add_library(own STATIC own.cpp)\n"
        "add_subdirectory(\"${SOURCE_DIR}\" cryptocogs)\n")
endfunction()

# The parent's one unit, own.cpp, has no -fsanitize option, and every other unit of the tree, all of them this project's,
# carries every option in ARGN.
function(expect_parent_units label prefix)
    set(db "${${prefix}_db}")
    if("${db}" STREQUAL "")
        string(APPEND failures "\n  ${label}: the tree wrote no compile_commands.json")
        set(failures "${failures}" PARENT_SCOPE)
        return()
    endif()
    string(JSON count ERROR_VARIABLE error LENGTH "${db}")
    if(error OR NOT count GREATER min_units)
        string(APPEND failures
            "\n  ${label}: compile_commands.json has '${count}' entries (${error}), want more than ${min_units}")
        set(failures "${failures}" PARENT_SCOPE)
        return()
    endif()
    set(theirs 0)
    set(lacking "")
    math(EXPR last "${count} - 1")
    foreach(i RANGE ${last})
        string(JSON file GET "${db}" ${i} file)
        string(JSON command GET "${db}" ${i} command)
        if(file MATCHES "/own\\.cpp$")
            math(EXPR theirs "${theirs} + 1")
            string(FIND "${command}" "-fsanitize" at)
            if(NOT at EQUAL -1)
                string(APPEND failures "\n  ${label}: the parent's own unit is instrumented: ${command}")
            endif()
            continue()
        endif()
        foreach(option IN LISTS ARGN)
            string(FIND " ${command} " " ${option} " at)
            if(at EQUAL -1)
                list(APPEND lacking "${file}: no ${option}")
                break()
            endif()
        endforeach()
    endforeach()
    if(NOT theirs EQUAL 1)
        string(APPEND failures "\n  ${label}: ${theirs} units named own.cpp, want the parent's one")
    endif()
    if(lacking)
        list(LENGTH lacking n_lacking)
        list(SUBLIST lacking 0 8 shown)
        list(JOIN shown "\n    " report)
        string(APPEND failures "\n  ${label}: ${n_lacking} units miss an option; the first:\n    ${report}")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

build_tools_get_sanitizer_flags(want_compile want_link asan OPTION_NAME CRYPTOCOGS_SANITIZE)

write_parent(parent "")
configure_from(p "${scratch}/parent" parent-asan -DCRYPTOCOGS_SANITIZE=asan)
expect_configures("a parent that sets a mode" p)
expect_parent_units("a parent that sets a mode" p ${want_compile})

# off is not OFF: it reaches the module below the top level too, which refuses it.
configure_from(p "${scratch}/parent" parent-off -DCRYPTOCOGS_SANITIZE=off)
expect_refused("a parent that sets off" p "CRYPTOCOGS_SANITIZE='off'" "OFF, asan, tsan")

write_parent(parent_same same_copy)
configure_from(p "${scratch}/parent_same" parent-same-asan -DCRYPTOCOGS_SANITIZE=asan)
expect_configures("a parent with the same copy, and a mode" p)
expect_parent_units("a parent with the same copy, and a mode" p ${want_compile})

write_parent(parent_older older_copy)
configure_from(p "${scratch}/parent_older" parent-older)
expect_configures("a parent with an older copy, and no mode" p)
expect_no_sanitize_option("a parent with an older copy, and no mode" p)

configure_from(p "${scratch}/parent_older" parent-older-empty "-DCRYPTOCOGS_SANITIZE=")
expect_configures("a parent with an older copy, and an empty mode" p)
expect_no_sanitize_option("a parent with an older copy, and an empty mode" p)

configure_from(p "${scratch}/parent_older" parent-older-asan -DCRYPTOCOGS_SANITIZE=asan)
expect_refused("a parent with an older copy, and a mode" p
    "two copies of build-tools" "the first has no modules/build_tools_sanitizers.cmake")

# The root includes the copy's build_tools_warnings.cmake at the top level only, so a parent whose copy has another one meets this
# one's sanitizer and target-option modules, which are its own, and never the warnings module, which is not.
write_parent(parent_other_warnings other_warnings_copy)
configure_from(p "${scratch}/parent_other_warnings" parent-other-warnings-asan -DCRYPTOCOGS_SANITIZE=asan)
expect_configures("a parent with another warnings module, and a mode" p)
expect_parent_units("a parent with another warnings module, and a mode" p ${want_compile})

file(REMOVE_RECURSE "${scratch}")

if(failures)
    message(FATAL_ERROR "test_sanitize_option failed:${failures}")
endif()
message(STATUS "test_sanitize_option: ok")
