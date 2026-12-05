# check_cmake_diagnostics.cmake — test_cmake_diagnostics: the strict configure flags make a CMake author warning, a deprecation and,
# from CMake 4.5, a non-target directive fail a configure.
#
# Run by ctest as
#
#   cmake -DSCRATCH_ROOT=<dir> -DGENERATOR=<generator> -P check_cmake_diagnostics.cmake
#
# A project that fetches cryptocogs may configure with -Werror=author -Werror=deprecated (-Werror=dev is CMake 4.4's deprecated
# spelling of the first), so any CMake author or deprecation warning, its own or a dependency's, fails its run. A CMake before 4.4
# has no categories and ignores -Werror=author, or any other -W it does not know, without a word. test_strict_configure configures
# this project with these flags, and this is what gives it its meaning: a gate spelled wrong, or run by a CMake that no longer
# reports what it should, would let the strict configure pass proving nothing. So the gate itself is tested, as test_warning_flags
# tests the compiler's. This file's flags are the oracle.
#
# A probe project that says message(AUTHOR_WARNING) or message(DEPRECATION), configured with the flags, fails to configure, and
# without them it warns. The probe needs no network and compiles nothing.
#
# CMake 4.5 added the category non-target-directive, which the flags make an error and which is off without them. Three probes hold
# it: add_compile_options fails with CMake Error (non-target-directive) under the flags, configures silently without them, and
# target_compile_options configures under them. Were a CMake to stop reporting the category, the demotion in the root would have
# nothing to demote, and test_strict_configure would pass proving nothing. The probes hold the command names as text, so the check
# that no CMake file calls one (check_non_target_directives.cmake) does not read this file.
#
# The behaviour needs CMake 4.4, and the category cases CMake 4.5. A CMake before 4.4 is one that the floor still allows, so the
# behaviour is skipped there, and the status line says so. On 4.4 the category cases are skipped and the status line says that.

cmake_minimum_required(VERSION 4.0)

foreach(var IN ITEMS SCRATCH_ROOT GENERATOR)
    if(NOT ${var})
        message(FATAL_ERROR "usage: cmake -DSCRATCH_ROOT=<dir> -DGENERATOR=<name> -P check_cmake_diagnostics.cmake")
    endif()
endforeach()

set(strict_flags -Werror=author -Werror=deprecated)
list(JOIN strict_flags " " strict_text)
set(stale_flag -Werror=dev)

set(problems "")

set(scratch "${SCRATCH_ROOT}/cmake_diagnostics")
file(REMOVE_RECURSE "${scratch}")

# probe_code(<rc> <output> <name> <code> [<flags>...]): configure a project whose body is <code>, with <flags>. <output> holds the
# output and the error output together.
function(probe_code rc_var out_var name code)
    set(dir "${scratch}/${name}")
    file(MAKE_DIRECTORY "${dir}")
    file(WRITE "${dir}/CMakeLists.txt"
         "cmake_minimum_required(VERSION 4.0)\n"
         "project(probe NONE)\n"
         "${code}\n")
    execute_process(
        COMMAND ${CMAKE_COMMAND} -G "${GENERATOR}" -S "${dir}" -B "${dir}/build" ${ARGN}
        RESULT_VARIABLE rc OUTPUT_VARIABLE out ERROR_VARIABLE err)
    set(${rc_var} "${rc}" PARENT_SCOPE)
    set(${out_var} "${out}${err}" PARENT_SCOPE)
endfunction()

# probe(<rc> <output> <name> <kind> [<flags>...]): probe_code for a project that says message(<kind> "probe").
function(probe rc_var out_var name kind)
    probe_code(rc out "${name}" "message(${kind} \"probe\")" ${ARGN})
    set(${rc_var} "${rc}" PARENT_SCOPE)
    set(${out_var} "${out}" PARENT_SCOPE)
endfunction()

# A failed configure exits with a positive number. Anything else, such as the text execute_process gives when it cannot start CMake,
# is not a failure CMake reported.
function(failed var out)
    if(NOT "${${var}}" MATCHES "^[1-9][0-9]*$")
        set(${out} FALSE PARENT_SCOPE)
    else()
        set(${out} TRUE PARENT_SCOPE)
    endif()
endfunction()

if(CMAKE_VERSION VERSION_LESS 4.4)
    string(CONCAT behaviour "skipped: CMake ${CMAKE_VERSION} ignores -Werror=author, which "
                            "came with CMake 4.4's diagnostic categories")
else()
    set(cases 0)

    # A clean project, configured with the strict flags, exits 0 and prints no notice.
    probe(rc out clean STATUS ${strict_flags})
    if(NOT rc STREQUAL "0")
        string(APPEND problems "  ${strict_text} on a clean project exited ${rc}:\n${out}\n")
    endif()
    if(out MATCHES "option is deprecated")
        string(APPEND problems "  ${strict_text} on a clean project printed a deprecation notice:\n${out}\n")
    endif()
    math(EXPR cases "${cases} + 1")

    probe(rc out author AUTHOR_WARNING ${strict_flags})
    failed(rc did_fail)
    if(NOT did_fail OR NOT out MATCHES "CMake Error \\(author\\)")
        string(APPEND problems "  ${strict_text} did not make message(AUTHOR_WARNING) a CMake Error (author); exit ${rc}:\n${out}\n")
    endif()
    math(EXPR cases "${cases} + 1")

    probe(rc out deprecation DEPRECATION ${strict_flags})
    failed(rc did_fail)
    if(NOT did_fail OR NOT out MATCHES "CMake Error \\(deprecated\\)")
        string(APPEND problems "  ${strict_text} did not make message(DEPRECATION) a CMake Error (deprecated); exit ${rc}:\n${out}\n")
    endif()
    math(EXPR cases "${cases} + 1")

    # Without the flags it is a warning: the flags are what makes it fatal, not the probe.
    probe(rc out author_unflagged AUTHOR_WARNING)
    if(NOT rc STREQUAL "0" OR NOT out MATCHES "CMake Warning \\(author\\)")
        string(APPEND problems "  message(AUTHOR_WARNING) without the flags was not a CMake Warning (author) that configured; "
                               "exit ${rc}:\n${out}\n")
    endif()
    math(EXPR cases "${cases} + 1")

    # -Werror=dev draws a notice or fails on this CMake. Were it clean, the clean run of the strict flags in the first case would
    # prove nothing.
    probe(rc out stale STATUS ${stale_flag})
    failed(rc did_fail)
    if(NOT did_fail AND NOT out MATCHES "option is deprecated")
        string(APPEND problems "  ${stale_flag} on a clean project is clean on CMake ${CMAKE_VERSION}, so a clean ${strict_text} "
                               "proves nothing:\n${out}\n")
    endif()
    math(EXPR cases "${cases} + 1")

    # The category of CMake 4.5. The flags make a directory-wide option an error, a CMake without them says nothing, and a target
    # command is what the error asks for.
    set(category_note "")
    if(CMAKE_VERSION VERSION_LESS 4.5)
        string(CONCAT category_note "; the non-target-directive cases are skipped, since CMake ${CMAKE_VERSION} has no such "
                                    "category")
    else()
        probe_code(rc out directive "add_compile_options(-Wall)" ${strict_flags})
        failed(rc did_fail)
        if(NOT did_fail OR NOT out MATCHES "CMake Error \\(non-target-directive\\)")
            string(APPEND problems "  ${strict_text} did not make add_compile_options a CMake Error (non-target-directive); "
                                   "exit ${rc}:\n${out}\n")
        endif()
        math(EXPR cases "${cases} + 1")

        probe_code(rc out directive_unflagged "add_compile_options(-Wall)")
        if(NOT rc STREQUAL "0" OR out MATCHES "non-target-directive")
            string(APPEND problems "  add_compile_options without the flags did not configure silently; exit ${rc}:\n${out}\n")
        endif()
        math(EXPR cases "${cases} + 1")

        probe_code(rc out target_command
                   "add_library(probe_library INTERFACE)\ntarget_compile_options(probe_library INTERFACE -Wall)"
                   ${strict_flags})
        if(NOT rc STREQUAL "0" OR out MATCHES "non-target-directive")
            string(APPEND problems "  ${strict_text} refused target_compile_options; exit ${rc}:\n${out}\n")
        endif()
        math(EXPR cases "${cases} + 1")
    endif()

    set(behaviour "${cases} cases ran on CMake ${CMAKE_VERSION}${category_note}")
endif()

file(REMOVE_RECURSE "${scratch}")
if(NOT problems STREQUAL "")
    message(FATAL_ERROR "the strict configure flags are ${strict_text}, but:\n${problems}")
endif()
message(STATUS "test_cmake_diagnostics: the strict configure flags ${strict_text}: ${behaviour}")
