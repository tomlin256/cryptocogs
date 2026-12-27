# check_install_prefix_fixtures.cmake — test_install_prefix_fixtures: the install prefix check accepts the installs it should,
# refuses the ones it should, and leaves the tree's install_manifest.txt as it found it.
#
# Run by ctest as `cmake -DSCRATCH_ROOT=<dir> -DGENERATOR=<generator> -P check_install_prefix_fixtures.cmake`. It writes small
# projects in SCRATCH_ROOT, configures each with GENERATOR and runs check_install_prefix.cmake over its tree in a child run,
# because a refusal is a FATAL_ERROR and that ends a `cmake -P` run. A project is `project(fixture NONE)` and install() rules
# for files it writes, so no compiler is needed; its dependency is a directory of its own, made available by FetchContent from
# that directory, so nothing is downloaded. A project's install prefix is in its own directory and outside the check's DESTDIR,
# so a check that lost DESTDIR would find nothing installed and refuse the cases it must accept. The DESTDIR and
# CMAKE_INSTALL_MODE of this run's environment are set, and the check must not use them.
#
# A case that must be accepted has to exit 0 and remove what it installed. A case that must be refused has to exit non-zero,
# keep what it installed and say where. Either has to name each path of FOREIGN, as a word of its own, and say how many paths
# are not the project's (or say nothing of the kind when there are none), name each path of MISSING (or say nothing missing),
# print every word of WORDS, and leave the tree's install_manifest.txt as it was, byte for byte, or absent if the tree had none.
#
# The check script is the one beside this script, so a hand-made change to a scratch copy of the repo must fail on the case it
# breaks. The scratch directory is made fresh and removed at the end.

cmake_minimum_required(VERSION 4.0)

foreach(required IN ITEMS SCRATCH_ROOT GENERATOR)
    if("${${required}}" STREQUAL "")
        message(FATAL_ERROR "usage: cmake -DSCRATCH_ROOT=<dir> -DGENERATOR=<generator> -P check_install_prefix_fixtures.cmake")
    endif()
endforeach()

set(CHECKER "${CMAKE_CURRENT_LIST_DIR}/check_install_prefix.cmake")
if(NOT EXISTS "${CHECKER}")
    message(FATAL_ERROR "found no ${CHECKER}: this test runs the install prefix check, which is missing")
endif()
set(SCRATCH "${SCRATCH_ROOT}/install_prefix_fixtures")
file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")

set(ENV{DESTDIR} "${SCRATCH}/callers_destdir")
set(ENV{CMAKE_INSTALL_MODE} "SYMLINK")

# The name of the call that declares a dependency, kept out of this file's text: test_ci_cache_key and test_readme_dependencies
# read a file that contains the call as one that pins a dependency.
set(DECLARE "FetchContent_Declare")

# What a project of the right shape installs, as paths under its prefix, and the file names of its libraries.
set(PROJECT_FILES
    include/exchange/common/a.hpp include/exchange/kraken/b.hpp include/nlohmann/json.hpp
    lib/cmake/cryptocogs/cryptocogsConfig.cmake lib/libexchange_common.a lib/libkraken.a)
set(PROJECT_LIBRARIES "libexchange_common.a|libkraken.a")

# A project in SCRATCH/<case>/project. Each of FILES, EMPTY_DIRS and LINKS (paths under the prefix; a link is a symbolic link to
# the project's own include/, a directory) is installed by install(DIRECTORY), and a project given none has no rule of its own.
# DEPENDENCY adds a dependency whose own rules install two files (those that backward-cpp v1.6's do), declared EXCLUDE_FROM_ALL
# when that is given too. RULES is more of the project's CMake code.
function(write_project case)
    cmake_parse_arguments(PARSE_ARGV 1 arg "DEPENDENCY;EXCLUDE_FROM_ALL" "RULES" "FILES;EMPTY_DIRS;LINKS")
    set(dir "${SCRATCH}/${case}/project")
    file(MAKE_DIRECTORY "${dir}")
    set(text "cmake_minimum_required(VERSION 4.0)\nproject(fixture NONE)\n")
    if(arg_FILES OR arg_EMPTY_DIRS OR arg_LINKS)
        foreach(path IN LISTS arg_FILES)
            file(WRITE "${dir}/payload/${path}" "${path}\n")
        endforeach()
        foreach(path IN LISTS arg_EMPTY_DIRS)
            file(MAKE_DIRECTORY "${dir}/payload/${path}")
        endforeach()
        foreach(path IN LISTS arg_LINKS)
            cmake_path(GET path PARENT_PATH parent)
            file(MAKE_DIRECTORY "${dir}/payload/${parent}")
            file(CREATE_LINK "${dir}/payload/include" "${dir}/payload/${path}" SYMBOLIC)
        endforeach()
        string(APPEND text "install(DIRECTORY payload/ DESTINATION .)\n")
    endif()
    if(arg_DEPENDENCY)
        file(WRITE "${dir}/dependency/CMakeLists.txt"
             "install(FILES backward.hpp DESTINATION include)\ninstall(FILES BackwardConfig.cmake DESTINATION lib/backward)\n")
        file(WRITE "${dir}/dependency/backward.hpp" "")
        file(WRITE "${dir}/dependency/BackwardConfig.cmake" "")
        set(keyword "")
        if(arg_EXCLUDE_FROM_ALL)
            set(keyword " EXCLUDE_FROM_ALL")
        endif()
        string(APPEND text "include(FetchContent)\n"
                           "${DECLARE}(dependency SOURCE_DIR \"${dir}/dependency\"${keyword})\n"
                           "FetchContent_MakeAvailable(dependency)\n")
    endif()
    file(WRITE "${dir}/CMakeLists.txt" "${text}${arg_RULES}")
endfunction()

set(failures "")

# Configure the case's project and run the check over its tree. Before the run the tree's install_manifest.txt is MANIFEST (none
# if not given), and the check's scratch holds what a run that ended before moving the tree's list back would have left: that
# list (SAVED), or the note that the tree had none (SAVED_NONE). INCLUDEDIR and LIBDIR are the install directories under the
# prefix (include and lib if not given), LIBRARIES the file names of the libraries (PROJECT_LIBRARIES if not given) and CONFIG
# the configuration to install.
function(expect_check case verdict)
    cmake_parse_arguments(PARSE_ARGV 2 arg "SAVED_NONE" "INCLUDEDIR;LIBDIR;LIBRARIES;CONFIG;MANIFEST;SAVED"
                          "FOREIGN;MISSING;WORDS")
    if(NOT DEFINED arg_INCLUDEDIR)
        set(arg_INCLUDEDIR include)
    endif()
    if(NOT DEFINED arg_LIBDIR)
        set(arg_LIBDIR lib)
    endif()
    if(NOT DEFINED arg_LIBRARIES)
        set(arg_LIBRARIES "${PROJECT_LIBRARIES}")
    endif()
    set(dir "${SCRATCH}/${case}")
    set(prefix "${dir}/never")
    set(tree "${dir}/build")
    set(destdir "${dir}/install_prefix")
    set(saved "${dir}/install_prefix_manifest")
    set(manifest "${tree}/install_manifest.txt")

    execute_process(
        COMMAND "${CMAKE_COMMAND}" -S "${dir}/project" -B "${tree}" -G "${GENERATOR}" "-DCMAKE_INSTALL_PREFIX=${prefix}"
                -DCMAKE_BUILD_TYPE=
        RESULT_VARIABLE status
        OUTPUT_VARIABLE printed
        ERROR_VARIABLE message)
    if(NOT "${status}" STREQUAL "0")
        string(APPEND failures "\n  ${case}: the project does not configure (${status}):\n${printed}${message}")
        set(failures "${failures}" PARENT_SCOPE)
        return()
    endif()

    set(want_manifest FALSE)
    if(DEFINED arg_MANIFEST)
        file(WRITE "${manifest}" "${arg_MANIFEST}")
        set(want_manifest TRUE)
        set(want_text "${arg_MANIFEST}")
    endif()
    if(DEFINED arg_SAVED)
        file(WRITE "${saved}/install_manifest.txt" "${arg_SAVED}")
        set(want_manifest TRUE)
        set(want_text "${arg_SAVED}")
    elseif(arg_SAVED_NONE)
        file(WRITE "${saved}/none" "")
        set(want_manifest FALSE)
    endif()

    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DBUILD_DIR=${tree}" "-DSCRATCH_ROOT=${dir}" "-DINCLUDEDIR=${prefix}/${arg_INCLUDEDIR}"
                "-DLIBDIR=${prefix}/${arg_LIBDIR}" "-DLIBRARIES=${arg_LIBRARIES}" "-DCONFIG=${arg_CONFIG}" -P "${CHECKER}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE printed
        ERROR_VARIABLE message)
    string(REGEX REPLACE "[ \t\r\n]+" " " words " ${printed} ${message} ")

    if(verdict STREQUAL "ACCEPT")
        if(NOT "${status}" STREQUAL "0")
            string(APPEND failures "\n  ${case}: was refused (${status}), want accepted:\n${message}")
        endif()
        if(EXISTS "${destdir}")
            string(APPEND failures "\n  ${case}: was accepted and left what it installed in ${destdir}")
        endif()
        list(APPEND arg_WORDS "all of them this project's")
    else()
        if("${status}" STREQUAL "0")
            string(APPEND failures "\n  ${case}: was accepted, want refused")
        endif()
        if(NOT IS_DIRECTORY "${destdir}")
            string(APPEND failures "\n  ${case}: was refused and removed what it installed, want it kept")
        endif()
        list(APPEND arg_WORDS "kept in ${destdir}")
    endif()

    # The check names a path relative to DESTDIR: the prefix, without its leading /, and the path under it.
    string(REGEX REPLACE "^/+" "" below "${prefix}")
    set(unsaid "")
    list(LENGTH arg_FOREIGN foreign_count)
    if(foreign_count EQUAL 0)
        list(APPEND unsaid "not this project's")
    elseif(foreign_count EQUAL 1)
        list(APPEND arg_WORDS "writes 1 path into the prefix that is not this project's")
    else()
        list(APPEND arg_WORDS "writes ${foreign_count} paths into the prefix that are not this project's")
    endif()
    if(arg_MISSING STREQUAL "")
        list(APPEND unsaid "missing:")
    endif()
    foreach(path IN LISTS arg_FOREIGN arg_MISSING)
        list(APPEND arg_WORDS " ${below}/${path} ")
    endforeach()
    foreach(word IN LISTS arg_WORDS)
        string(FIND "${words}" "${word}" at)
        if(at EQUAL -1)
            string(APPEND failures "\n  ${case}: the output does not say '${word}':\n${printed}${message}")
        endif()
    endforeach()
    foreach(word IN LISTS unsaid)
        string(FIND "${words}" "${word}" at)
        if(NOT at EQUAL -1)
            string(APPEND failures "\n  ${case}: the output says '${word}', want it not to:\n${printed}${message}")
        endif()
    endforeach()

    if(want_manifest)
        if(NOT EXISTS "${manifest}")
            string(APPEND failures "\n  ${case}: the tree's install_manifest.txt is gone")
        else()
            file(READ "${manifest}" got)
            if(NOT got STREQUAL want_text)
                string(APPEND failures "\n  ${case}: the tree's install_manifest.txt is now:\n${got}\nwant:\n${want_text}")
            endif()
        endif()
    elseif(EXISTS "${manifest}")
        string(APPEND failures "\n  ${case}: left an install_manifest.txt in the tree, which had none")
    endif()
    if(EXISTS "${saved}")
        string(APPEND failures "\n  ${case}: left ${saved}")
    endif()
    if(EXISTS "${prefix}")
        string(APPEND failures "\n  ${case}: installed into the prefix itself, ${prefix}, and not below DESTDIR")
    endif()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

set(PERSONS_LIST "/usr/local/include/exchange/common/a.hpp\n/usr/local/lib/libkraken.a")
set(CHECKS_LIST "/usr/local/include/backward.hpp\n")

# ── accepted ─────────────────────────────────────────────────────────────────────────────────────────────────────────────────
# The project's own files, in a tree that holds a person's list of their own install: it is the same afterwards.
write_project(only_the_project FILES ${PROJECT_FILES})
expect_check(only_the_project ACCEPT MANIFEST "${PERSONS_LIST}")

# A dependency whose own install() rules are unconditional, declared EXCLUDE_FROM_ALL: its rules do not run. It is the way to
# keep out a dependency that has no option for its rules, and this proves it on the CMake that runs the suite.
write_project(dependency_excluded_from_all FILES ${PROJECT_FILES} DEPENDENCY EXCLUDE_FROM_ALL)
expect_check(dependency_excluded_from_all ACCEPT)

# An empty directory on the way to the project's files is the project's: here include/, which holds no headers.
write_project(an_empty_directory_on_the_way
    FILES lib/cmake/cryptocogs/cryptocogsConfig.cmake lib/libexchange_common.a lib/libkraken.a EMPTY_DIRS include)
expect_check(an_empty_directory_on_the_way ACCEPT)

# The install directories are the tree's, whatever they are called.
write_project(other_install_dirs
    FILES inc/exchange/common/a.hpp inc/nlohmann/json.hpp lib64/cmake/cryptocogs/cryptocogsConfig.cmake
          lib64/libexchange_common.a lib64/libkraken.a)
expect_check(other_install_dirs ACCEPT INCLUDEDIR inc LIBDIR lib64)

# CONFIG reaches the install: a library installed only for one configuration, which no install picks by default, is there when
# CONFIG names it and missing when no configuration is given.
set(files_but_one_library ${PROJECT_FILES})
list(REMOVE_ITEM files_but_one_library lib/libkraken.a)
set(library_for_one_configuration [=[
file(WRITE ${CMAKE_CURRENT_BINARY_DIR}/libkraken.a "")
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/libkraken.a DESTINATION lib CONFIGURATIONS Packaged)
]=])
write_project(configuration_given FILES ${files_but_one_library} RULES "${library_for_one_configuration}")
expect_check(configuration_given ACCEPT CONFIG Packaged)

# A run that ended after moving the tree's list aside and before moving it back left the list in the check's scratch, and its
# own install's list in the tree: the next run moves the person's list back first. When the tree had none, it removes the list.
write_project(earlier_run_ended_with_the_list_aside FILES ${PROJECT_FILES})
expect_check(earlier_run_ended_with_the_list_aside ACCEPT MANIFEST "${CHECKS_LIST}" SAVED "${PERSONS_LIST}")

write_project(earlier_run_ended_when_there_was_no_list FILES ${PROJECT_FILES})
expect_check(earlier_run_ended_when_there_was_no_list ACCEPT MANIFEST "${CHECKS_LIST}" SAVED_NONE)

# ── refused ──────────────────────────────────────────────────────────────────────────────────────────────────────────────────
# The same dependency, not declared EXCLUDE_FROM_ALL: both of its files are named, they are copies (the caller's
# CMAKE_INSTALL_MODE asks for symbolic links), and the tree, which had no list, has none afterwards.
write_project(dependency_installs_files FILES ${PROJECT_FILES} DEPENDENCY)
expect_check(dependency_installs_files REFUSE FOREIGN include/backward.hpp lib/backward/BackwardConfig.cmake)
string(REGEX REPLACE "^/+" "" below "${SCRATCH}/dependency_installs_files/never")
set(kept "${SCRATCH}/dependency_installs_files/install_prefix/${below}/include/backward.hpp")
if(NOT EXISTS "${kept}" OR IS_SYMLINK "${kept}")
    string(APPEND failures "\n  dependency_installs_files: ${kept} is not a file that the install copied")
endif()

write_project(configuration_not_given FILES ${files_but_one_library} RULES "${library_for_one_configuration}")
expect_check(configuration_not_given REFUSE MISSING lib/libkraken.a)

write_project(foreign_library FILES ${PROJECT_FILES} lib/libixwebsocket.a)
expect_check(foreign_library REFUSE FOREIGN lib/libixwebsocket.a)

write_project(foreign_package
    FILES ${PROJECT_FILES} lib/cmake/ixwebsocket/ixwebsocket-config.cmake lib/pkgconfig/ixwebsocket.pc share/doc/x/README)
expect_check(foreign_package REFUSE
             FOREIGN lib/cmake/ixwebsocket/ixwebsocket-config.cmake lib/pkgconfig/ixwebsocket.pc share/doc/x/README)

# Paths that begin like the project's: a directory matches at a /, and a library by its whole name and only in LIBDIR.
set(near_misses
    include/exchange.hpp include/exchangeX/a.hpp lib/cmake/cryptocogs2/x.cmake lib/libexchange_common.a.orig lib/x/libkraken.a)
write_project(near_misses FILES ${PROJECT_FILES} ${near_misses})
expect_check(near_misses REFUSE FOREIGN ${near_misses})

write_project(an_empty_directory FILES ${PROJECT_FILES} EMPTY_DIRS share/x)
expect_check(an_empty_directory REFUSE FOREIGN "share/x/")

# A symbolic link to a directory is named itself: what it points to is not in the prefix.
write_project(a_link_to_a_directory FILES ${PROJECT_FILES} LINKS share/headers)
expect_check(a_link_to_a_directory REFUSE FOREIGN share/headers)

write_project(a_library_is_missing FILES ${PROJECT_FILES})
expect_check(a_library_is_missing REFUSE LIBRARIES "${PROJECT_LIBRARIES}|libbinance.a" MISSING lib/libbinance.a)

write_project(installs_nothing)
expect_check(installs_nothing REFUSE
             MISSING lib/cmake/cryptocogs/cryptocogsConfig.cmake lib/libexchange_common.a lib/libkraken.a)

# The install fails: its message is shown, and the person's list is still put back.
write_project(install_fails FILES ${PROJECT_FILES} RULES "install(FILES no-such-file.txt DESTINATION share)\n")
expect_check(install_fails REFUSE MANIFEST "${PERSONS_LIST}" WORDS "the install failed" "no-such-file.txt")

if(EXISTS "${SCRATCH}/callers_destdir")
    string(APPEND failures "\n  the check installed into the DESTDIR of its caller's environment")
endif()
file(REMOVE_RECURSE "${SCRATCH}")
if(NOT failures STREQUAL "")
    message(FATAL_ERROR "the install prefix check does not behave as specified:${failures}")
endif()
message(STATUS "the install prefix check accepts the installs of the project's files only, refuses the others, and leaves the "
               "tree's install_manifest.txt as it found it")
