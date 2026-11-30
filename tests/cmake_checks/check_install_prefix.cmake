# check_install_prefix.cmake — test_install_prefix: `cmake --install` puts nothing into the prefix but this project's own
# files.
#
# Run by ctest as
#   cmake -DBUILD_DIR=<tree> -DSCRATCH_ROOT=<dir> -DINCLUDEDIR=<dir> -DLIBDIR=<dir> -DLIBRARIES=<file>|<file>|...
#         [-DCONFIG=<configuration>] -P check_install_prefix.cmake
# INCLUDEDIR and LIBDIR are the tree's CMAKE_INSTALL_FULL_INCLUDEDIR and CMAKE_INSTALL_FULL_LIBDIR, LIBRARIES the file name of
# each library built in src/, and CONFIG the configuration to install, when the tree has one.
#
# This project's files are, under INCLUDEDIR, exchange/ (its headers) and nlohmann/ (nlohmann_json's headers, which the root's
# install block vendors), and under LIBDIR, cmake/cryptocogs/ (the package config, version and export files) and each of
# LIBRARIES. A directory matches at a /, so include/exchange.hpp and include/exchangeX/ are not the project's, and a library
# matches by its whole name. Anything else an install writes comes from a fetched dependency's own install() rules, which run
# because FetchContent_MakeAvailable adds the dependency's directory to this build: one that has an option for them has it set
# OFF before it is made available, and one that has none is declared EXCLUDE_FROM_ALL, since a directory added that way
# contributes no install rules. A dependency added later, or a new tag of one that renames that option or changes its default,
# would put its files into every prefix this project is installed into, and nothing else in the suite installs the tree.
#
# The tree is installed with DESTDIR set to SCRATCH_ROOT/install_prefix, so that every file lands under it, one with an absolute
# destination included, and what landed there is what is read. The check fails, naming each path relative to DESTDIR, for a
# file that is not the project's and for an empty directory that is not on the way to one of the project's files. It fails too
# when the install fails, and when the package config or a library is missing, so that an install that wrote nothing, or wrote
# it somewhere else, does not pass. The caller's DESTDIR and CMAKE_INSTALL_MODE are not passed on. What the install wrote is
# removed when the check passes and kept, and its directory named, when it fails.
#
# An install also writes BUILD_DIR/install_manifest.txt, the list of what it installed, which is how a person who installed the
# tree removes it again (`xargs rm < install_manifest.txt`). It names the files without DESTDIR, so this install's list would
# name files that the person never installed. The tree's list is therefore moved to SCRATCH_ROOT/install_prefix_manifest for the
# install and moved back after it, or the install's list is removed if the tree had none, whatever the verdict. A run that ends
# before then leaves the tree's list there, and the next run moves it back before anything else.
#
# The parameters are what make this script usable on any tree: check_install_prefix_fixtures.cmake runs it over small projects
# whose installs it must accept and refuse.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS BUILD_DIR SCRATCH_ROOT INCLUDEDIR LIBDIR LIBRARIES)
    if("${${required}}" STREQUAL "")
        message(FATAL_ERROR "usage: cmake -DBUILD_DIR=<tree> -DSCRATCH_ROOT=<dir> -DINCLUDEDIR=<dir> -DLIBDIR=<dir> "
                            "-DLIBRARIES=<file>|<file>|... [-DCONFIG=<configuration>] -P check_install_prefix.cmake")
    endif()
endforeach()
if(NOT EXISTS "${BUILD_DIR}/cmake_install.cmake")
    message(FATAL_ERROR "found no cmake_install.cmake in ${BUILD_DIR}: BUILD_DIR is the configured tree to install")
endif()

# Where PATH, a directory of the prefix, lands below DESTDIR: normalised and without its leading /.
function(below_destdir path out)
    if(NOT IS_ABSOLUTE "${path}")
        message(FATAL_ERROR "'${path}' is not an absolute path: INCLUDEDIR and LIBDIR are the tree's "
                            "CMAKE_INSTALL_FULL_INCLUDEDIR and CMAKE_INSTALL_FULL_LIBDIR")
    endif()
    cmake_path(NORMAL_PATH path)
    string(REGEX REPLACE "^/+|/+$" "" path "${path}")
    set(${out} "${path}" PARENT_SCOPE)
endfunction()

below_destdir("${INCLUDEDIR}" includedir)
below_destdir("${LIBDIR}" libdir)
set(project_dirs "${includedir}/exchange" "${includedir}/nlohmann" "${libdir}/cmake/cryptocogs")
string(REPLACE "|" ";" libraries "${LIBRARIES}")
set(project_files "")
foreach(library IN LISTS libraries)
    list(APPEND project_files "${libdir}/${library}")
endforeach()
set(package_config "${libdir}/cmake/cryptocogs/cryptocogsConfig.cmake")

set(destdir "${SCRATCH_ROOT}/install_prefix")
set(manifest "${BUILD_DIR}/install_manifest.txt")
set(saved "${SCRATCH_ROOT}/install_prefix_manifest")

# Move the tree's list back from `saved`, where it is install_manifest.txt, or `none` when the tree had no list.
function(move_manifest_back)
    if(EXISTS "${saved}/install_manifest.txt")
        file(RENAME "${saved}/install_manifest.txt" "${manifest}")
    elseif(EXISTS "${saved}/none")
        file(REMOVE "${manifest}")
    endif()
    file(REMOVE_RECURSE "${saved}")
endfunction()

move_manifest_back()
file(REMOVE_RECURSE "${destdir}")
file(MAKE_DIRECTORY "${destdir}" "${saved}")
if(EXISTS "${manifest}")
    file(RENAME "${manifest}" "${saved}/install_manifest.txt")
else()
    file(TOUCH "${saved}/none")
endif()

set(install_command "${CMAKE_COMMAND}" --install "${BUILD_DIR}")
if(NOT "${CONFIG}" STREQUAL "")
    list(APPEND install_command --config "${CONFIG}")
endif()
set(ENV{DESTDIR} "${destdir}")
unset(ENV{CMAKE_INSTALL_MODE})
execute_process(
    COMMAND ${install_command}
    RESULT_VARIABLE status
    OUTPUT_VARIABLE printed
    ERROR_VARIABLE message)
move_manifest_back()
if(NOT "${status}" STREQUAL "0")
    message(FATAL_ERROR "the install failed (${status}); what it wrote is kept in ${destdir}:\n${printed}${message}")
endif()

# TEXT begins with PREFIX.
function(begins_with text prefix out)
    string(FIND "${text}" "${prefix}" at)
    if(at EQUAL 0)
        set(${out} TRUE PARENT_SCOPE)
    else()
        set(${out} FALSE PARENT_SCOPE)
    endif()
endfunction()

# A file is the project's if it is one of its libraries or is inside one of its directories. A directory is if it is one of
# them, is inside one, or is on the way to one or to a library; one that is not is named only when it is empty, since one that
# holds anything is named through what it holds.
file(GLOB_RECURSE entries LIST_DIRECTORIES true RELATIVE "${destdir}" "${destdir}/*")
set(foreign "")
set(file_count 0)
foreach(entry IN LISTS entries)
    set(path "${destdir}/${entry}")
    set(is_directory FALSE)
    if(IS_DIRECTORY "${path}" AND NOT IS_SYMLINK "${path}")
        set(is_directory TRUE)
    else()
        math(EXPR file_count "${file_count} + 1")
    endif()
    set(is_projects FALSE)
    if(NOT is_directory AND entry IN_LIST project_files)
        set(is_projects TRUE)
    endif()
    foreach(dir IN LISTS project_dirs)
        begins_with("${entry}/" "${dir}/" inside)
        if(inside)
            set(is_projects TRUE)
        endif()
    endforeach()
    if(is_directory)
        foreach(target IN LISTS project_dirs project_files)
            begins_with("${target}" "${entry}/" on_the_way)
            if(on_the_way)
                set(is_projects TRUE)
            endif()
        endforeach()
    endif()
    if(is_projects)
        continue()
    endif()
    if(NOT is_directory)
        list(APPEND foreign "${entry}")
    else()
        file(GLOB held LIST_DIRECTORIES true "${path}/*")
        if(held STREQUAL "")
            list(APPEND foreign "${entry}/ (an empty directory)")
        endif()
    endif()
endforeach()

set(missing "")
foreach(wanted IN LISTS package_config project_files)
    if(NOT EXISTS "${destdir}/${wanted}" OR IS_DIRECTORY "${destdir}/${wanted}")
        list(APPEND missing "${wanted}")
    endif()
endforeach()

set(report "")
list(LENGTH foreign foreign_count)
if(foreign_count GREATER 0)
    if(foreign_count EQUAL 1)
        set(count_phrase "1 path into the prefix that is")
    else()
        set(count_phrase "${foreign_count} paths into the prefix that are")
    endif()
    list(JOIN foreign "\n  " listing)
    list(JOIN libraries ", " library_names)
    string(APPEND report
        "the install writes ${count_phrase} not this project's:\n  ${listing}\n"
        "This project installs only ${includedir}/exchange/, ${includedir}/nlohmann/ (nlohmann_json's headers, vendored by the "
        "root's install block), ${libdir}/cmake/cryptocogs/ and the libraries built in src/ (${library_names}) in ${libdir}/. The "
        "others come from a fetched dependency's own install() rules: set its option for them OFF before its "
        "FetchContent_MakeAvailable or, if it has none, add EXCLUDE_FROM_ALL to its FetchContent_Declare.\n")
endif()
if(NOT missing STREQUAL "")
    list(JOIN missing "\n  " listing)
    string(APPEND report
        "the install does not write the package config and every library built in src/ where the tree's install directories "
        "say; missing:\n  ${listing}\n")
endif()
if(NOT report STREQUAL "")
    message(FATAL_ERROR "${report}What the install wrote is kept in ${destdir}.")
endif()

file(REMOVE_RECURSE "${destdir}")
message(STATUS "the install writes ${file_count} files into the prefix, all of them this project's")
