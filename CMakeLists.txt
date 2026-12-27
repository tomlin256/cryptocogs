# 4.0 is the floor: this project is CMake 4 (plan cmake4-cxx23, cryptocogs#32). It is a plain minimum, not a
# <min>...<max> range: a range lets an older CMake run the project, and sets every policy up to <max> to NEW,
# which needs its own audit. The 3.15...4.2 range that stood here generated the same files as a plain 4.0
# (plan cmake4-cxx23). test_cmake_floor holds every other minimum in the tree, and the README, to this one.
cmake_minimum_required(VERSION 4.0)

#-------------------------------------------------------------------------------
# One build tree per platform (plan platform-build-dirs)
#
# A CMake build tree belongs to one OS and one architecture, and one checkout is built on the Mac and in a Linux container that
# mounts it. Trees are named <kind>-<os>-<arch> and kept under build/ (build/release-macos-arm64, build/asan-linux-arm64). The
# guard is build_tools_guard_tree, of the copy of build-tools in cmake/shared/ (modules/build_tools_platform.cmake, whose header
# has the rules). It refuses a tree whose name says that it is for another platform than this host's, an asan-... or tsan-...
# tree that is not configured for that sanitizer, and a tree that was first configured on another platform, whatever it is
# called; each refusal says what to use instead. A tree that it accepts records its platform in CRYPTOCOGS_TREE_PLATFORM. The
# mode is CRYPTOCOGS_SANITIZE as the cache holds it, from the command line, a preset or an earlier configure, since the option is
# declared below, and it is quoted so that an empty one is still a value. The guard sits before project(), so that a refused
# configure leaves no compiler detected, and runs only where this is the top-level project, so that a consumer's tree is the
# consumer's. test_tree_name (the copy's checks/check_tree_name.cmake) holds this call, by configuring the project.
#-------------------------------------------------------------------------------

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shared/modules/build_tools_platform.cmake)
    build_tools_guard_tree(RECORD CRYPTOCOGS_TREE_PLATFORM SANITIZE "${CRYPTOCOGS_SANITIZE}" SANITIZE_OPTION CRYPTOCOGS_SANITIZE)
endif()

project(CRYPTOCOGS VERSION 5.2.0 LANGUAGES CXX)

# Allow fetched dependencies that ask for less than CMake 3.5: CMake 4 removed compatibility below it and
# stops on them. backward-cpp v1.6 says 3.0 and ixwebsocket v13.0.0 says 3.4.1...3.17.2 (plan cmake4-cxx23). This stays
# with the floor at 4.0: the floor is this project's, not theirs.
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# CMake 4.5 reports a directory-wide option, definition or include path as a non-target-directive, and -Werror=author (or its older
# spelling -Werror=dev) makes that an error. Three of the fetched dependencies make such calls and are not this project's to
# change: googletest (include_directories, google/googletest#5176), IXWebSocket (add_definitions) and google benchmark
# (add_definitions, add_compile_definitions, include_directories). So what this project fetches reports them as warnings, and its
# own files still get the error. A macro runs with the diagnostics that were in force where it was defined, and
# FetchContent_MakeAvailable adds a subdirectory through macros that include(FetchContent) defines, so the demotion is in force for
# this include and not for the later calls. The module has no include guard, so an include defines the macros again for every call
# after it: no other file of this project includes it, and only the top level demotes, so that a subproject's include cannot
# carry the demotion to its parent's later calls. Before 4.5 the category does not exist. test_strict_configure holds all of this.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND NOT CMAKE_VERSION VERSION_LESS 4.5)
    block(SCOPE_FOR DIAGNOSTICS)
        cmake_diagnostic(DEMOTE CMD_NON_TARGET_DIRECTIVE WARN)
        include(FetchContent)
    endblock()
else()
    include(FetchContent)
endif()
include(GNUInstallDirs)

set(CMAKE_CXX_STANDARD 23)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

#-------------------------------------------------------------------------------
# Library options
#-------------------------------------------------------------------------------

option(CRYPTOCOGS_BUILD_KRAKEN    "Build the Kraken exchange adapter"    ON)
option(CRYPTOCOGS_BUILD_BINANCE   "Build the Binance exchange adapter"   ON)
option(CRYPTOCOGS_BUILD_COINBASE  "Build the Coinbase exchange adapter"  ON)
option(CRYPTOCOGS_BUILD_CRYPTOCOM "Build the Crypto.com exchange adapter" ON)
option(CRYPTOCOGS_BUILD_REVOLUTX  "Build the Revolut X exchange adapter" ON)
option(CRYPTOCOGS_BUILD_TESTS "Build tests" ON)
option(CRYPTOCOGS_BUILD_BENCHMARKS "Build the performance benchmarks of each exchange adapter that is enabled" OFF)

# Dependency rules between the exchange/feature flags, checked at configure time.
if(NOT CRYPTOCOGS_BUILD_KRAKEN AND NOT CRYPTOCOGS_BUILD_BINANCE AND
   NOT CRYPTOCOGS_BUILD_COINBASE AND NOT CRYPTOCOGS_BUILD_CRYPTOCOM AND
   NOT CRYPTOCOGS_BUILD_REVOLUTX)
    message(WARNING
        "All of CRYPTOCOGS_BUILD_KRAKEN, CRYPTOCOGS_BUILD_BINANCE, "
        "CRYPTOCOGS_BUILD_COINBASE, CRYPTOCOGS_BUILD_CRYPTOCOM and "
        "CRYPTOCOGS_BUILD_REVOLUTX are OFF — nothing will be built.")
endif()

# Generate install + package-config rules by default for a top-level build;
# off when cryptocogs is pulled in as a subproject (e.g. via FetchContent), so it
# never pollutes a parent project's install.
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_kapi_install_default ON)
else()
    set(_kapi_install_default OFF)
endif()
option(CRYPTOCOGS_INSTALL "Generate install rules and a CMake package config" ${_kapi_install_default})

#-------------------------------------------------------------------------------
# Sanitizers (opt-in; plan sanitizer-option-and-presets, #30)
#
#   -DCRYPTOCOGS_SANITIZE=asan    AddressSanitizer + UndefinedBehaviorSanitizer
#   -DCRYPTOCOGS_SANITIZE=tsan    ThreadSanitizer
#
# The default, OFF, changes nothing. Any other value is a configure error that lists the modes. The options of each mode, and
# the reasons for them, are those of build_tools_get_sanitizer_flags, in modules/build_tools_sanitizers.cmake of the copy of
# build-tools in cmake/shared/. Use a tree of its own, which the sanitizer presets make (build/asan-<os>-<arch>,
# build/tsan-<os>-<arch>): the options reach every target, so a tree is one mode or none.
#
# The mode is read and checked here, before anything is fetched, so a mistyped value stops the configure at once. The options
# are given to the targets at the end of this file ("Options for targets"), the fetched dependencies' included, because
# ThreadSanitizer needs the dependencies instrumented too (a hand-rolled handshake inside uninstrumented code reads as a race on
# our side). A target made below that call would be quietly uninstrumented: test_sanitizer_coverage (the copy's
# checks/check_sanitizer_coverage.cmake) fails, in a sanitizer tree, if any compile unit or executable is.
#
# The copy's module is included at the top level, and below it only where CRYPTOCOGS_SANITIZE is neither "" nor OFF, compared as
# text and not as a truth value, so that a value such as off or adress still reaches the module and is refused there; where it is
# not included, the two lists are empty. A parent that sets no mode so never meets this project's copy. One that sets a mode, and
# has a copy of build-tools of its own whose build_tools_sanitizers.cmake is another or that has none, as every release before
# 0.3.0, is stopped by build-tools, which names the module ("Options for targets" says why). test_sanitize_option holds both.
#-------------------------------------------------------------------------------

set(CRYPTOCOGS_SANITIZE "OFF" CACHE STRING "Sanitizer: OFF, asan (address + undefined) or tsan (thread)")
set_property(CACHE CRYPTOCOGS_SANITIZE PROPERTY STRINGS OFF asan tsan)
set(_cryptocogs_sanitize_compile "")
set(_cryptocogs_sanitize_link "")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR OR
   NOT ("${CRYPTOCOGS_SANITIZE}" STREQUAL "" OR "${CRYPTOCOGS_SANITIZE}" STREQUAL "OFF"))
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shared/modules/build_tools_sanitizers.cmake)
    build_tools_get_sanitizer_flags(_cryptocogs_sanitize_compile _cryptocogs_sanitize_link "${CRYPTOCOGS_SANITIZE}"
                                    OPTION_NAME CRYPTOCOGS_SANITIZE)
endif()
if(_cryptocogs_sanitize_compile)
    message(STATUS "cryptocogs: sanitizer '${CRYPTOCOGS_SANITIZE}' (${_cryptocogs_sanitize_link})")
endif()

#-------------------------------------------------------------------------------
# clang-tidy (opt-in; plan clang-tidy-opt-in-test-step)
#
#   -DCRYPTOCOGS_CLANG_TIDY=clang-tidy    the tool that holds the project's own sources to .clang-tidy: a command on PATH, or a path
#   -DCRYPTOCOGS_CLANG_TIDY_ARGS="..."    extra arguments for every run, a list
#
# The default, empty, leaves the clang_tidy_ tests out and changes nothing. With a tool named, ctest runs it over every unit of the
# project, one test each, and the six tests that prove the gate bites; the tests are registered at the end of this file, after the
# last target is made, because the units are read from the targets. The gate is the copy's: build_tools_get_clang_tidy here and
# build_tools_add_clang_tidy_tests at the end, of modules/build_tools_clang_tidy.cmake in the copy of build-tools in cmake/shared/,
# whose header has the rules and the reasons. A tool that was asked for and cannot be run is an error, never a gate that is
# silently absent, and so is any other value that if() reads as false or as true (OFF among them: only the empty value is off), a
# generator that writes no compile_commands.json of one configuration, and the tests off, which this file refuses itself. The tool
# is resolved HERE, before the first dependency is fetched, so that a refusal needs no network (test_clang_tidy_wiring holds that).
# Top level only: in a parent project's tree the variables are inert, and the parent never meets this module of the copy.
#
# CRYPTOCOGS_CLANG_TIDY_MAJOR is the one LLVM major, 23: Homebrew's llvm on the Mac, apt.llvm.org's clang-tidy-23 in the
# ubuntu-dev container and in CI. clang_tidy_version holds the tool to it, so that the hosts that run the gate cannot drift apart
# unseen, and test_ci_clang_tidy holds the LLVM_MAJOR of .github/workflows/clang-tidy.yml to it. Moving to another is one commit:
# this number, LLVM_MAJOR, and whatever the new major reports.
#-------------------------------------------------------------------------------

set(CRYPTOCOGS_CLANG_TIDY "" CACHE STRING
    "clang-tidy command that holds the project's sources to .clang-tidy; empty leaves the clang_tidy_ tests out")
set(CRYPTOCOGS_CLANG_TIDY_ARGS "" CACHE STRING "Extra arguments for every clang-tidy run, a list")
set(CRYPTOCOGS_CLANG_TIDY_MAJOR 23)
set(_cryptocogs_clang_tidy "")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shared/modules/build_tools_clang_tidy.cmake)
    build_tools_get_clang_tidy(_cryptocogs_clang_tidy REQUESTED "${CRYPTOCOGS_CLANG_TIDY}" GENERATOR "${CMAKE_GENERATOR}"
                               OPTION_NAME CRYPTOCOGS_CLANG_TIDY)
    if(_cryptocogs_clang_tidy AND NOT CRYPTOCOGS_BUILD_TESTS)
        message(FATAL_ERROR
            "CRYPTOCOGS_CLANG_TIDY is set, and the clang_tidy_ tests are registered with the tests: turn "
            "CRYPTOCOGS_BUILD_TESTS on")
    endif()
endif()

#-------------------------------------------------------------------------------
# Compiler warnings (plan warnings-as-errors)
#
#   -DCRYPTOCOGS_WARNINGS_AS_ERRORS=OFF    do not make warnings errors (the default is ON)
#
# The project's own targets compile with -Wall -Wextra -Wpedantic -Werror=deprecated-declarations and, by default, -Werror, so
# every build is strict: yours, CI's and the sanitizer jobs'. The list is build_tools_get_warning_flags's, in
# modules/build_tools_warnings.cmake of the copy of build-tools in cmake/shared/, whose header has the flags, the compilers that get
# them (GNU, Clang and AppleClang; any other gets none) and the reasons; a compiler that CMake cannot identify stops the configure
# there. The flags reach this project's targets only: never a dependency's, and never a project that fetches this one, which keeps
# its own. So the module is included, the option declared and the list made at the top level only: a consumer's cache never shows a
# switch that does nothing, and a consumer whose own copy of build-tools has another build_tools_warnings.cmake never meets this
# one's, which build-tools would refuse ("Options for targets" says why); test_sanitize_option holds that. A newer compiler's new
# warning is an error: the fix is the code, or one narrow suppression with a comment that names the compiler bug (CLAUDE.md has the
# rule). OFF is the way out for a build that cannot wait for the fix; the deprecation error stays. An existing tree keeps the value
# it was configured with (the cache holds it): cmake --preset <tree> -UCRYPTOCOGS_WARNINGS_AS_ERRORS adopts the default.
#
# This block only works out the list. The flags are given at the end of this file ("Options for targets") to the targets of src/,
# tests/ and tests/benchmarks/ and of the directories they add, which are the project's own, and to no dependency, not even one
# that tests/ fetches itself. A directory of the project's own that the root adds later is named there too, and test_warning_flags
# and test_warning_option fail if it is not.
#-------------------------------------------------------------------------------

set(_cryptocogs_top_level OFF)
set(_cryptocogs_warning_options "")
if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR)
    set(_cryptocogs_top_level ON)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shared/modules/build_tools_warnings.cmake)
    option(CRYPTOCOGS_WARNINGS_AS_ERRORS "Make every compiler warning an error in this project's own targets" ON)
    build_tools_get_warning_flags(_cryptocogs_warning_options "${CMAKE_CXX_COMPILER_ID}" "${CRYPTOCOGS_WARNINGS_AS_ERRORS}")
endif()

#-------------------------------------------------------------------------------
# Find OpenSSL
#-------------------------------------------------------------------------------

find_package(OpenSSL REQUIRED)

#-------------------------------------------------------------------------------
# Find CURL
#
# 7.80.0 is the first libcurl that has CURLOPT_PREREQFUNCTION, which
# src/exchange/common/http_client.cpp sets so that a POST is written at most
# once. Against an older libcurl that file does not compile, and the version
# here says so at configure time. The package config and the README name the
# same version (test_curl_floor).
#-------------------------------------------------------------------------------

find_package(CURL 7.80.0 REQUIRED)

#-------------------------------------------------------------------------------
# A sensible json library
#
# JSON_Install OFF: nlohmann ships its own install rules; we don't want them
# polluting a cryptocogs install — its headers are vendored explicitly from the
# install block below.
#-------------------------------------------------------------------------------

set(JSON_Install OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    nlohmann_json
    GIT_REPOSITORY https://github.com/nlohmann/json.git
    GIT_TAG v3.12.0
)
FetchContent_MakeAvailable(nlohmann_json)

#-------------------------------------------------------------------------------
# toml++ — header-only TOML parser (plan credentials-from-file)
#
# Used ONLY inside src/exchange/common/credentials_file.cpp (the shared
# Credentials::from_file loader). It never appears in a public header, so it is a
# pure build-time implementation detail: exchange_common links it
# PRIVATE $<BUILD_INTERFACE:...>, keeping it out of the cryptocogsTargets export
# and needing no vendoring. It needs no install switch: toml++ adds its install
# rules only as the top-level project, so fetched here it installs nothing.
# test_install_prefix holds the prefix to this project's files.
#-------------------------------------------------------------------------------

FetchContent_Declare(
    tomlplusplus
    GIT_REPOSITORY https://github.com/marzer/tomlplusplus.git
    GIT_TAG        v3.4.0
)
FetchContent_MakeAvailable(tomlplusplus)

#-------------------------------------------------------------------------------
# Subdirectories
#-------------------------------------------------------------------------------

add_subdirectory(src)

if(CRYPTOCOGS_BUILD_TESTS)
  #-----------------------------------------------------------------------------
  # ixwebsocket — used only by examples + tests (no core library links it), so
  # it is fetched here and kept out of the cryptocogs install via
  # IXWEBSOCKET_INSTALL OFF below (plan cmake-install-nits).
  #-----------------------------------------------------------------------------
  FetchContent_Declare(
    ixwebsocket
    GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
    GIT_TAG        v13.0.0
  )
  set(USE_TLS ON CACHE BOOL "" FORCE)
  set(USE_OPEN_SSL ON CACHE BOOL "" FORCE)
  # ixwebsocket defaults IXWEBSOCKET_INSTALL ON, which would drop its lib,
  # headers, cmake config and pkgconfig into our prefix. Suppress it — same
  # treatment as INSTALL_GTEST / JSON_Install (plan cmake-install-nits).
  set(IXWEBSOCKET_INSTALL OFF CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(ixwebsocket)

  #-----------------------------------------------------------------------------
  # Google Test (INSTALL_GTEST OFF — never install gtest/gmock from here)
  #-----------------------------------------------------------------------------
  set(INSTALL_GTEST OFF CACHE BOOL "" FORCE)
  FetchContent_Declare(
    googletest
    GIT_REPOSITORY https://github.com/google/googletest.git
    GIT_TAG        v1.18.0
  )
  set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
  FetchContent_MakeAvailable(googletest)

  enable_testing()
  add_subdirectory(tests)
endif()

#-------------------------------------------------------------------------------
# Performance benchmarks (plan kraken-performance-profiling: Kraken; plan remaining-adapters-reserve-vector-growth:
# Binance/Coinbase/Crypto.com) — off by default, independent of CRYPTOCOGS_BUILD_TESTS: each adapter's
# benchmark binary needs only that adapter's lib and some shared test fixture
# headers (included directly, not linked), not gtest/ixwebsocket. Per-adapter
# gating happens inside tests/benchmarks/CMakeLists.txt, the same convention
# tests/CMakeLists.txt already uses for unit tests.
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_BENCHMARKS)
  if(NOT CRYPTOCOGS_BUILD_KRAKEN AND NOT CRYPTOCOGS_BUILD_BINANCE AND
     NOT CRYPTOCOGS_BUILD_COINBASE AND NOT CRYPTOCOGS_BUILD_CRYPTOCOM AND
     NOT CRYPTOCOGS_BUILD_REVOLUTX)
    message(WARNING
        "CRYPTOCOGS_BUILD_BENCHMARKS is ON but all of CRYPTOCOGS_BUILD_KRAKEN, "
        "CRYPTOCOGS_BUILD_BINANCE, CRYPTOCOGS_BUILD_COINBASE, "
        "CRYPTOCOGS_BUILD_CRYPTOCOM and CRYPTOCOGS_BUILD_REVOLUTX are OFF — "
        "nothing to benchmark; skipping.")
  else()
    set(BENCHMARK_ENABLE_TESTING OFF CACHE BOOL "" FORCE)
    set(BENCHMARK_ENABLE_INSTALL OFF CACHE BOOL "" FORCE)
    FetchContent_Declare(
      googlebenchmark
      GIT_REPOSITORY https://github.com/google/benchmark.git
      GIT_TAG        v1.9.5
    )
    FetchContent_MakeAvailable(googlebenchmark)

    add_subdirectory(tests/benchmarks)
  endif()
endif()

#-------------------------------------------------------------------------------
# Options for targets
#
# The sanitizer options and the warning flags are given to targets, not to a directory: add_compile_options() and
# add_link_options() are non-target directives, which CMake 4.5 reports and a strict configure (-Werror=author) refuses, and
# test_non_target_directives holds every CMake file of the checkout to none. One function visits the finished tree,
# build_tools_add_target_options of the copy of build-tools in cmake/shared/, so this sits after the last target is made, and a
# target made below it has none of the options: test_warning_flags, test_warning_option and test_sanitizer_coverage fail on its
# units.
#
# The sanitizer options go to every target of this project's tree, the fetched dependencies' included, whenever a mode is set: at
# the top level that is the whole build, and a project that fetches cryptocogs and sets CRYPTOCOGS_SANITIZE has cryptocogs's
# targets and the dependencies that cryptocogs fetches instrumented, and its own targets left to itself. The warning flags go to
# the targets of src/, tests/ and tests/benchmarks/ and of the directories they add, less the dependencies that FetchContent adds
# there (tests/ fetches backward-cpp, spdlog and CLI11 itself); below the top level the list is empty and nothing is called. The
# sanitizer's call comes first, so that a unit carries the sanitizer's options before the warning flags.
#
# So the copy is included at the top level, and below it only where a mode is set, and then only for the sanitizer's options: its
# build_tools_sanitizers.cmake and build_tools_target_options.cmake, never its build_tools_warnings.cmake or
# build_tools_clang_tidy.cmake. A parent with a copy of build-tools of its own then holds two, and build-tools takes a module of the
# second only where it is byte for byte the first's; where it is not, the configure stops and names both. A parent that sets no mode
# never meets this project's copy. test_sanitize_option holds the uses of the include, test_clang_tidy_wiring the clang-tidy
# module's, and test_sanitizer_coverage, test_warning_flags and test_warning_option the two calls.
#-------------------------------------------------------------------------------

if(_cryptocogs_top_level OR _cryptocogs_sanitize_compile)
    include(${CMAKE_CURRENT_SOURCE_DIR}/cmake/shared/modules/build_tools_target_options.cmake)
endif()
if(_cryptocogs_sanitize_compile)
    build_tools_add_target_options(COMPILE ${_cryptocogs_sanitize_compile} LINK ${_cryptocogs_sanitize_link})
endif()
if(_cryptocogs_warning_options)
    build_tools_add_target_options(IN src tests tests/benchmarks COMPILE ${_cryptocogs_warning_options})
endif()

#-------------------------------------------------------------------------------
# clang-tidy tests (opt-in; plan clang-tidy-opt-in-test-step) — registered HERE, after the last target of the project is made: the
# units are the sources of the targets, and clang_tidy_units fails if a target is made after this call. Nothing is registered and
# nothing is copied unless CRYPTOCOGS_CLANG_TIDY named a tool (above), and the copy's build_tools_add_clang_tidy_tests checks its
# arguments whatever the tool, so a call that cannot work stops every top-level configure with the tests on.
#
# The units are the C++ sources of the targets below the root, outside the build tree and every _deps, and outside
# tests/sanitize_checks/canaries, whose defects are deliberate and which only the sanitizer trees compile. Each unit's test is
# clang_tidy_<path>, so that two directories may hold a file of one name. Every run reads the root's .clang-tidy, with the items of
# CRYPTOCOGS_CLANG_TIDY_ARGS last. The own header's canary goes to <tree>/clang_tidy_canary/include/exchange/, a path like that of
# the project's headers, which test_clang_tidy_config holds the header filter to. Top level only, where the module is included,
# and with the tests on: the clang_tidy_ tests are registered with the tests, and a directory that EXCLUDE names must exist, which
# a tree configured with the tests off need not hold (test_strict_configure configures one).
#-------------------------------------------------------------------------------

if(CMAKE_SOURCE_DIR STREQUAL CMAKE_CURRENT_SOURCE_DIR AND CRYPTOCOGS_BUILD_TESTS)
    build_tools_add_clang_tidy_tests(TOOL "${_cryptocogs_clang_tidy}" MAJOR ${CRYPTOCOGS_CLANG_TIDY_MAJOR} OWN_HEADER_DIR exchange
                                     ARGS ${CRYPTOCOGS_CLANG_TIDY_ARGS} EXCLUDE tests/sanitize_checks/canaries)
endif()

#-------------------------------------------------------------------------------
# Install + CMake package config (plan install-and-package-config)
#
# Lets a downstream project `find_package(cryptocogs)` and link
# `cryptocogs::kraken` / `cryptocogs::binance` against an installed prefix.
# The library targets are added to the cryptocogsTargets export in src/.
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_INSTALL)
  include(CMakePackageConfigHelpers)

  install(EXPORT cryptocogsTargets
          NAMESPACE   cryptocogs::
          FILE        cryptocogsTargets.cmake
          DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cryptocogs)

  # Public headers — component-gated to match the build flags.
  install(DIRECTORY include/exchange/common
          DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  if(CRYPTOCOGS_BUILD_KRAKEN)
    install(DIRECTORY include/exchange/kraken
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  endif()
  if(CRYPTOCOGS_BUILD_BINANCE)
    install(DIRECTORY include/exchange/binance
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  endif()
  if(CRYPTOCOGS_BUILD_COINBASE)
    install(DIRECTORY include/exchange/coinbase
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  endif()
  if(CRYPTOCOGS_BUILD_CRYPTOCOM)
    install(DIRECTORY include/exchange/cryptocom
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  endif()
  if(CRYPTOCOGS_BUILD_REVOLUTX)
    install(DIRECTORY include/exchange/revolutx
            DESTINATION ${CMAKE_INSTALL_INCLUDEDIR}/exchange)
  endif()
  # Vendor the header-only nlohmann_json into our prefix. It is FetchContent'd
  # (a non-installable local target), so it cannot be an export dependency;
  # shipping its headers here makes the installed package self-contained — the
  # public headers' #include <nlohmann/json.hpp> resolves with no separate
  # nlohmann_json install on the consumer side.
  install(DIRECTORY ${nlohmann_json_SOURCE_DIR}/include/nlohmann
          DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})

  configure_package_config_file(
      ${CMAKE_CURRENT_SOURCE_DIR}/cmake/cryptocogsConfig.cmake.in
      ${CMAKE_CURRENT_BINARY_DIR}/cryptocogsConfig.cmake
      INSTALL_DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cryptocogs)
  write_basic_package_version_file(
      ${CMAKE_CURRENT_BINARY_DIR}/cryptocogsConfigVersion.cmake
      VERSION       ${PROJECT_VERSION}
      COMPATIBILITY SameMajorVersion)
  install(FILES
          ${CMAKE_CURRENT_BINARY_DIR}/cryptocogsConfig.cmake
          ${CMAKE_CURRENT_BINARY_DIR}/cryptocogsConfigVersion.cmake
          DESTINATION ${CMAKE_INSTALL_LIBDIR}/cmake/cryptocogs)
endif()
