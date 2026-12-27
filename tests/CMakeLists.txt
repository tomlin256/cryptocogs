#-------------------------------------------------------------------------------
# backward-cpp (stack traces on crash for example programs)
#
# The source is fetched and its project is not added: SOURCE_SUBDIR names a directory that backward-cpp does not have, and
# FetchContent adds nothing where it finds no CMakeLists.txt. backward-cpp's own CMakeLists.txt asks for CMake 3.0, which CMake
# reports as a deprecation, and its install() rules, which no option turns off, would put backward.hpp and BackwardConfig.cmake
# into this project's prefix (test_install_prefix holds the prefix to this project's files). BackwardConfig.cmake, the file that
# CMakeLists.txt itself includes, is included here instead: it looks for the optional libraries and defines add_backward(), which
# below gives example_backward backward-cpp's include directory, definitions and link libraries.
#-------------------------------------------------------------------------------

FetchContent_Declare(
  backward
  GIT_REPOSITORY https://github.com/bombela/backward-cpp.git
  GIT_TAG        v1.6
  SOURCE_SUBDIR  not-added-as-a-project
)
FetchContent_MakeAvailable(backward)
include(${backward_SOURCE_DIR}/BackwardConfig.cmake)

#-------------------------------------------------------------------------------
# Find spdlog
#-------------------------------------------------------------------------------

FetchContent_Declare(
  spdlog
  GIT_REPOSITORY https://github.com/gabime/spdlog.git
  GIT_TAG        v1.17.0
)
FetchContent_MakeAvailable(spdlog)

#-------------------------------------------------------------------------------
# CLI11
#-------------------------------------------------------------------------------

FetchContent_Declare(
  CLI11
  GIT_REPOSITORY https://github.com/CLIUtils/CLI11.git
  GIT_TAG        v2.7.2
)
FetchContent_MakeAvailable(CLI11)

# Backward-cpp's stack traces for the example programs; the object library is this project's own code (examples/backward_init.cpp).
add_library(example_backward OBJECT examples/backward_init.cpp)
add_backward(example_backward)

#-------------------------------------------------------------------------------
# Kraken example apps (+ the legacy KAPI reference library they depend on)
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_KRAKEN)
    # Legacy KAPI library (lives in examples/, not installed/exported)
    add_library(kapi STATIC examples/kapi.cpp)
    target_include_directories(kapi PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/examples)
    target_link_libraries(kapi CURL::libcurl OpenSSL::SSL)

    add_executable(private_rest examples/private_rest.cpp)
    target_link_libraries(private_rest kraken spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable(get_balance examples/get_balance.cpp)
    target_link_libraries(get_balance kraken spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable (public_rest examples/public_rest.cpp)
    target_link_libraries(public_rest kraken spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable (public_ws examples/public_ws.cpp)
    target_link_libraries(public_ws kraken ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable (private_ws examples/private_ws.cpp)
    target_link_libraries(private_ws kraken ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable (kraken_example examples/kraken_example.cpp)
    target_link_libraries(kraken_example kraken ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward)

    # The one example that is run: its stub transport prints the WebSocket frames it builds, and nothing else looked at them
    # (plan kraken-example-ws-frames, #50 and #52). Registered here, so a tree without the Kraken adapter has no example and no
    # test. The check needs the example built, as every test needs its executable.
    add_test(NAME test_kraken_example
             COMMAND ${CMAKE_COMMAND}
                     -DEXAMPLE=$<TARGET_FILE:kraken_example>
                     -DGOLDEN=${CMAKE_CURRENT_SOURCE_DIR}/example_checks/kraken_example_ws_frames.txt
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/example_checks/check_kraken_example.cmake)

    add_executable (ws_client_example examples/ws_client_example.cpp)
    target_link_libraries(ws_client_example kraken ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward)

    add_executable (rest_client_example examples/rest_client_example.cpp)
    target_link_libraries(rest_client_example kraken spdlog::spdlog CLI11::CLI11 example_backward)
endif()

#-------------------------------------------------------------------------------
# Binance example apps
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_BINANCE)
    add_executable(binance_rest_client_example examples/binance/binance_rest_client_example.cpp)
    target_link_libraries(binance_rest_client_example
        binance spdlog::spdlog CLI11::CLI11 example_backward
    )

    # The generic ExchangeWsClient impl comes from exchange_common, reached
    # transitively via binance's PUBLIC link — no kraken reference.
    add_executable(binance_ws_client_example examples/binance/binance_ws_client_example.cpp)
    target_link_libraries(binance_ws_client_example
        binance ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward
    )

    add_executable(binance_ws_api_example examples/binance/binance_ws_api_example.cpp)
    target_link_libraries(binance_ws_api_example
        binance ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward
    )
endif()

#-------------------------------------------------------------------------------
# Coinbase example apps
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_COINBASE)
    add_executable(coinbase_rest_client_example examples/coinbase/coinbase_rest_client_example.cpp)
    target_link_libraries(coinbase_rest_client_example
        coinbase spdlog::spdlog CLI11::CLI11 example_backward
    )

    # The bespoke CoinbaseStreamClient reaches the IWsConnection interface via
    # coinbase's PUBLIC link to exchange_common; the real transport
    # (IxWsConnection) needs ixwebsocket linked here.
    add_executable(coinbase_ws_client_example examples/coinbase/coinbase_ws_client_example.cpp)
    target_link_libraries(coinbase_ws_client_example
        coinbase ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward
    )
endif()

#-------------------------------------------------------------------------------
# Crypto.com example apps
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_CRYPTOCOM)
    add_executable(cryptocom_rest_client_example examples/cryptocom/cryptocom_rest_client_example.cpp)
    target_link_libraries(cryptocom_rest_client_example
        cryptocom spdlog::spdlog CLI11::CLI11 example_backward
    )

    # Reuses the generic ExchangeWsClient (via cryptocom's PUBLIC link to
    # exchange_common); the real transport (IxWsConnection) needs ixwebsocket here.
    add_executable(cryptocom_ws_client_example examples/cryptocom/cryptocom_ws_client_example.cpp)
    target_link_libraries(cryptocom_ws_client_example
        cryptocom ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward
    )
endif()

#-------------------------------------------------------------------------------
# Revolut X example apps
#-------------------------------------------------------------------------------

if(CRYPTOCOGS_BUILD_REVOLUTX)
    add_executable(revolutx_rest_client_example examples/revolutx/revolutx_rest_client_example.cpp)
    target_link_libraries(revolutx_rest_client_example
        revolutx spdlog::spdlog CLI11::CLI11 example_backward
    )

    # The generic ExchangeWsClient comes from exchange_common through revolutx's PUBLIC link; the real transport
    # (IxWsConnection) needs ixwebsocket here.
    add_executable(revolutx_ws_client_example examples/revolutx/revolutx_ws_client_example.cpp)
    target_link_libraries(revolutx_ws_client_example
        revolutx ixwebsocket spdlog::spdlog CLI11::CLI11 example_backward
    )
endif()

#-------------------------------------------------------------------------------
# The README's C++ (plan readme-snippets-and-venue-sections)
#
# Each C++ block of README.md is a copy of a file of readme_snippets/, and test_readme_snippets holds the copies equal. The files
# are compiled here, with this project's warning flags, and never run: they would talk to the venues. One OBJECT library per
# venue, behind that venue's flag, of the files named <venue>_*.cpp, which is the name test_readme_snippets requires, so a new file
# is compiled without an edit here.
#-------------------------------------------------------------------------------

foreach(_readme_venue IN ITEMS kraken binance coinbase cryptocom revolutx)
    string(TOUPPER "${_readme_venue}" _readme_flag)
    if(CRYPTOCOGS_BUILD_${_readme_flag})
        file(GLOB _readme_snippets CONFIGURE_DEPENDS "${CMAKE_CURRENT_SOURCE_DIR}/readme_snippets/${_readme_venue}_*.cpp")
        if(_readme_snippets)
            add_library(readme_snippets_${_readme_venue} OBJECT ${_readme_snippets})
            target_link_libraries(readme_snippets_${_readme_venue} PRIVATE ${_readme_venue} ixwebsocket spdlog::spdlog)
        endif()
    endif()
endforeach()

#-------------------------------------------------------------------------------
# Unit tests
#-------------------------------------------------------------------------------

add_subdirectory(unit)

#-------------------------------------------------------------------------------
# Build-tree naming (plan platform-build-dirs): the copy's checks, plain cmake -P scripts, so they run in every tree
#-------------------------------------------------------------------------------

# The guard in the root CMakeLists.txt, build_tools_guard_tree of the copy of build-tools (cmake/shared/), whose rules build-tools
# holds over a table of its own: the copy's check configures the real project into trees that it names for its cases, with this
# tree's generator, the tests off and the two dependencies that the root still fetches taken from the sources this build fetched,
# so it needs no network and compiles nothing. RECORD is the cache entry in which the guard records a tree's platform.
set(_cryptocogs_tree_name_args
    -DCRYPTOCOGS_BUILD_TESTS=OFF
    -DFETCHCONTENT_FULLY_DISCONNECTED=ON
    -DFETCHCONTENT_SOURCE_DIR_NLOHMANN_JSON=${nlohmann_json_SOURCE_DIR}
    -DFETCHCONTENT_SOURCE_DIR_TOMLPLUSPLUS=${tomlplusplus_SOURCE_DIR})
add_test(NAME test_tree_name
         COMMAND ${CMAKE_COMMAND}
                 -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                 -DSCRATCH_DIR=${CMAKE_CURRENT_BINARY_DIR}/tree_name
                 "-DGENERATOR=${CMAKE_GENERATOR}"
                 -DRECORD=CRYPTOCOGS_TREE_PLATFORM
                 -DKIND=debug
                 -DSANITIZE_OPTION=CRYPTOCOGS_SANITIZE
                 "-DCONFIGURE_ARGS=${_cryptocogs_tree_name_args}"
                 -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_tree_name.cmake)

# CMakePresets.json names one tree for each kind on each platform, in the shape that the copy's check holds: a kind preset sets the
# build type and, for asan and tsan, CRYPTOCOGS_SANITIZE, and nothing else; a hidden preset of each host, in each section, carries
# its condition, and the hidden test preset base the test settings; the visible presets set nothing of their own. It reads the file
# with string(JSON) and asks CMake what it lists for this host. It is given no DOCS: README.md's quick start builds in build/
# itself, on purpose, which the check's R8 refuses. Top level only: a project that fetches this library does not run this repo's
# checks.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_presets
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DHOST_SYSTEM_NAME=${CMAKE_HOST_SYSTEM_NAME}
                     "-DKINDS=release:Release;debug:Debug;asan:RelWithDebInfo:asan;tsan:RelWithDebInfo:tsan"
                     -DSANITIZE_OPTION=CRYPTOCOGS_SANITIZE
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_presets.cmake)
endif()

#-------------------------------------------------------------------------------
# What the project asks of its builders and promises its consumers (plan cmake4-cxx23): plain cmake -P scripts
#-------------------------------------------------------------------------------

# One CMake floor. The root CMakeLists.txt states it, and every other minimum in the checkout and the
# README say the same. The check is the copy's (cmake/shared/), which reads the copy too: its scripts state
# 4.0, this floor, and a higher floor here would pass EXEMPT=cmake/shared. Top level only, where the checkout
# it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_cmake_floor
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_cmake_floor.cmake)
endif()

# One libcurl floor. The root CMakeLists.txt states it where it looks libcurl up, and the package config and the
# README say the same: the library does not compile against an older one. Top level only, where the checkout it
# reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_curl_floor
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_curl_floor.cmake)

    # The check itself: small checkouts whose three files agree, and ones where each disagrees, are made at run time
    # and the check is run over each. A check that accepted everything would pass the test above.
    add_test(NAME test_curl_floor_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/cmake_checks
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_curl_floor_fixtures.cmake)
endif()

# Linking any library built in src/ compiles the consumer as C++23. The export copies a target's
# INTERFACE_COMPILE_FEATURES to a find_package consumer, and nothing else in the suite notices a library that
# loses its target_compile_features: the top-level CMAKE_CXX_STANDARD still compiles it. The features are read
# by generator expression (transitively, so the script takes the highest), which needs no install, no network
# and no compile. The targets are the directory's own, so a library added to src/ later is held to it too.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    get_property(_cryptocogs_libraries DIRECTORY ${PROJECT_SOURCE_DIR}/src PROPERTY BUILDSYSTEM_TARGETS)
    set(_cryptocogs_target_features "")
    foreach(_library IN LISTS _cryptocogs_libraries)
        string(APPEND _cryptocogs_target_features
               "${_library}=$<JOIN:$<TARGET_PROPERTY:${_library},INTERFACE_COMPILE_FEATURES>,+>|")
    endforeach()
    add_test(NAME test_standard_requirement
             COMMAND ${CMAKE_COMMAND}
                     "-DTARGET_FEATURES=${_cryptocogs_target_features}"
                     -DWANT=cxx_std_23
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_standard_requirement.cmake)
endif()

# Every public header refuses to compile below C++23, and says why. The suite builds as C++23, so nothing else
# would notice a guard that stopped working: the copy's check preprocesses each header of exchange/*/ at C++17
# and at C++20 and expects the guard's message. It runs the compiler itself with -std= and -E, so it is
# registered for GCC and Clang, at the top level. The headers' own dependencies (nlohmann/json, ixwebsocket,
# curl) are on its include path, so that the guard is the only thing that can fail; an entry that is not a
# directory fails the test.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
    add_test(NAME test_standard_guard
             COMMAND ${CMAKE_COMMAND}
                     -DCXX=${CMAKE_CXX_COMPILER}
                     -DINCLUDE_DIR=${PROJECT_SOURCE_DIR}/include
                     "-DHEADERS=exchange/*/*.hpp"
                     -DSTANDARD=23
                     "-DINCLUDE_DIRS=${nlohmann_json_SOURCE_DIR}/include;${ixwebsocket_SOURCE_DIR};${CURL_INCLUDE_DIRS}"
                     -DWORK_DIR=${CMAKE_CURRENT_BINARY_DIR}/standard_guard
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_standard_guard.cmake)
endif()

# Which find_package(cryptocogs <version>) requests the package accepts: SameMajorVersion, so that from 1.0.0 a
# consumer that asks for 0.6 is refused rather than handed a library that needs C++23 and CMake 4.0. It reads
# the version file that CMakeLists.txt writes for the install, so nothing is built or installed, and it exists
# only when CRYPTOCOGS_INSTALL is on. The copy's check derives the table from the project's own version, and
# REFUSED adds the requests of consumers of the 0.x series, each of which must be refused too.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND CRYPTOCOGS_INSTALL)
    add_test(NAME test_package_version
             COMMAND ${CMAKE_COMMAND}
                     -DVERSION_FILE=${PROJECT_BINARY_DIR}/cryptocogsConfigVersion.cmake
                     -DPROJECT_VERSION=${PROJECT_VERSION}
                     "-DREFUSED=0.5.6;0.6;0.6.0;0.9"
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_package_version.cmake)
endif()

# What `cmake --install` puts into the prefix is this project's own: its headers, the nlohmann_json headers that the root's install
# block vendors, its package config and the libraries of src/, each by the name of its file (the directory's own targets, as above,
# so that a library added there later is held too). A fetched dependency's own install() rules would add files of theirs. The check
# installs the tree below a DESTDIR of its own and puts the tree's install_manifest.txt back, so it needs the libraries built, and
# exists only when CRYPTOCOGS_INSTALL is on. Its fixtures write and configure small projects with this tree's generator and need no
# compiler. Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    if(CRYPTOCOGS_INSTALL)
        get_property(_cryptocogs_installed_targets DIRECTORY ${PROJECT_SOURCE_DIR}/src PROPERTY BUILDSYSTEM_TARGETS)
        set(_cryptocogs_library_files "")
        foreach(_library IN LISTS _cryptocogs_installed_targets)
            get_target_property(_library_type ${_library} TYPE)
            if(_library_type STREQUAL "STATIC_LIBRARY" OR _library_type STREQUAL "SHARED_LIBRARY")
                list(APPEND _cryptocogs_library_files "$<TARGET_FILE_NAME:${_library}>")
            endif()
        endforeach()
        list(JOIN _cryptocogs_library_files "|" _cryptocogs_library_files)
        add_test(NAME test_install_prefix
                 COMMAND ${CMAKE_COMMAND}
                         -DBUILD_DIR=${PROJECT_BINARY_DIR}
                         -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/cmake_checks
                         -DINCLUDEDIR=${CMAKE_INSTALL_FULL_INCLUDEDIR}
                         -DLIBDIR=${CMAKE_INSTALL_FULL_LIBDIR}
                         "-DLIBRARIES=${_cryptocogs_library_files}"
                         -DCONFIG=$<CONFIG>
                         -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_install_prefix.cmake)
    endif()
    add_test(NAME test_install_prefix_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/cmake_checks
                     "-DGENERATOR=${CMAKE_GENERATOR}"
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_install_prefix_fixtures.cmake)
endif()

#-------------------------------------------------------------------------------
# How the code reads text: plain cmake -P scripts
#-------------------------------------------------------------------------------

# Text that code reads is a std::string_view, never a const char*, except on a line that names the C function that has that
# type (getenv, curl_slist_append). A const char* compiles, and clang-tidy has no check for it, so nothing else would stop one
# coming back. Top level only, where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_read_only_text
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_read_only_text.cmake)

    # The check itself: small checkouts that it must accept, and ones that it must refuse, are made at run time and the check is
    # run over each. A check that accepted everything would pass the test above.
    add_test(NAME test_read_only_text_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/cmake_checks
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_read_only_text_fixtures.cmake)
endif()

#-------------------------------------------------------------------------------
# What CI caches (plan ci-cache): a plain cmake -P script
#-------------------------------------------------------------------------------

# The workflow restores the fetched dependencies under a key that hashes the files pinning them, and on a hit it
# trusts the restored sources completely, so a pin bumped in a file that the key does not hash builds the old version
# in a green run. This holds the key to the checkout: every CMakeLists.txt, *.cmake and *.cmake.in that declares a
# dependency is in it, and every file in it exists. Top level only, where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_ci_cache_key
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/ci_checks/check_cache_key.cmake)
endif()

#-------------------------------------------------------------------------------
# What starts CI (plan ci-skip-docs-only): a plain cmake -P script
#-------------------------------------------------------------------------------

# A workflow does not run for a push or a pull request that changes only the paths in its paths-ignore lists. Those
# must be documentation: an ignored file that a build or a check reads can break in a change that no run looked at.
# This holds the lists of every workflow that a push or a pull request starts to the checkout, and to each other (plan
# clang-tidy-ci-job): with SAME_LISTS, each such workflow has a list under both triggers and every list is the same. The files
# that a check reads are those that a script below CHECK_DIRS names after ${SOURCE_DIR}/: the scripts of this directory and the
# copy's checks, among them check_cmake_floor.cmake, which reads README.md. Top level only, where the checkout it reads is this
# project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_ci_paths
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     "-DCHECK_DIRS=tests;cmake/shared/checks"
                     -DSAME_LISTS=ON
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_ci_paths.cmake)
endif()

#-------------------------------------------------------------------------------
# What the clang-tidy workflow runs (plan clang-tidy-ci-job): the copy's check, a plain cmake -P script
#-------------------------------------------------------------------------------

# The workflow cannot be run here, so the copy's check_clang_tidy_workflow.cmake holds what a run would find out late or not at
# all: that it installs clang-tidy at the LLVM major that the root registers the gate with, CRYPTOCOGS_CLANG_TIDY_MAJOR, written
# in one place; that its one leg, ubuntu-latest with the debug-linux-x86_64 preset, configures with the gate on and the benchmarks
# on, without which the benchmarks' units are no units of the tree; that it runs only the clang_tidy_ tests; and that nothing
# lets it pass by failing. Its header has the rules, and build-tools holds them to its own cases. Top level only, where the
# checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_ci_clang_tidy
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DWORKFLOW=.github/workflows/clang-tidy.yml
                     -DOPTION_NAME=CRYPTOCOGS_CLANG_TIDY
                     -DMAJOR=${CRYPTOCOGS_CLANG_TIDY_MAJOR}
                     -DLEGS=ubuntu-latest:debug-linux-x86_64
                     -DCONFIGURE_WITH=-DCRYPTOCOGS_BUILD_BENCHMARKS=ON
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_clang_tidy_workflow.cmake)
endif()

#-------------------------------------------------------------------------------
# CLAUDE.md stays small (plan claude-md-trim, cryptocogs#60): a plain cmake -P script
#-------------------------------------------------------------------------------

# Claude Code loads the root CLAUDE.md whole at the start of every session, and a CLAUDE.md in a subdirectory when it first reads a
# file there, keeping only the start of one past 40000 characters. The copy's check holds the root to 15750 bytes and every CLAUDE.md
# in the checkout to 38000 characters, a margin below that cut, so that a docs step that appends to the file is stopped by a test. It
# finds CLAUDE.md by glob and names no file, so test_ci_paths does not count it as read: the workflows ignore the root one, and a push that
# changes only that file skips this test. A plain script, so it runs in every tree. Top level only, where the checkout it reads is
# this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_claude_md_budget
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DROOT_BYTES=15750
                     -DFILE_CHARS=38000
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_claude_md_budget.cmake)
endif()

#-------------------------------------------------------------------------------
# The README's Dependencies table says what the build fetches (plan docs-and-headers-accurate): plain cmake -P scripts
#-------------------------------------------------------------------------------

# README.md has a table of the libraries that CMake fetches and the version of each. This holds it to the FetchContent_Declare calls
# of the checkout, so that a pin that moves turns this test red until the table says so, and a library that is fetched has a row.
# A plain script, so it runs in every tree. Top level only, where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_readme_dependencies
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_readme_dependencies.cmake)

    # The check itself: small checkouts whose table agrees with the declarations, and ones where it does not, are made at run time
    # and the check is run over each. A check that accepted everything would pass the test above.
    add_test(NAME test_readme_dependencies_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/doc_checks
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_readme_dependencies_fixtures.cmake)
endif()

#-------------------------------------------------------------------------------
# The README's C++ blocks are copies of files that the build compiles (plan readme-snippets-and-venue-sections): plain cmake -P
# scripts
#-------------------------------------------------------------------------------

# Each C++ block of README.md is a copy of a file of readme_snippets/, which the readme_snippets_<venue> targets above compile. This
# holds the copies equal, so that a header that renames what a block uses turns the build red, and the fix to the file turns this
# test red until the block says the same. A plain script, so it runs in every tree, whichever venues it builds. Top level only,
# where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_readme_snippets
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_readme_snippets.cmake)

    # The check itself: small checkouts whose blocks agree with their files, and ones where they do not, are made at run time and
    # the check is run over each. A check that accepted everything would pass the test above.
    add_test(NAME test_readme_snippets_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/doc_checks
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_readme_snippets_fixtures.cmake)
endif()

#-------------------------------------------------------------------------------
# Plan docs carry no sequence number (plan unnumbered-plan-docs, cryptocogs#65): plain cmake -P scripts
#-------------------------------------------------------------------------------

# A plan doc is docs/plans/<name>.md, named for what it does: a number in front of the name reads as an issue number and is not
# one. This holds the names of the files there, every path in the checkout that points at one, and every relative link between
# them, so that a numbered plan cannot return and a rename cannot leave a dead path. A plain script, so it runs in every tree. Top
# level only, where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_plan_docs
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_plan_docs.cmake)

    # The check itself: small checkouts that follow the rule and that break it in each way are made at run time and the check is
    # run over each. A check that accepted everything would pass the test above.
    add_test(NAME test_plan_docs_fixtures
             COMMAND ${CMAKE_COMMAND}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/doc_checks
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/doc_checks/check_plan_docs_fixtures.cmake)
endif()

#-------------------------------------------------------------------------------
# Sanitizers (plan sanitizer-option-and-presets): plain cmake -P scripts
#-------------------------------------------------------------------------------

# The option in the root CMakeLists.txt reaches the project's own targets. It configures the real project, offline as
# test_tree_name does (the tests off, the two header-only dependencies taken from the sources this build fetched), once
# with no option and once with each mode, and runs the coverage scan of the copy of build-tools (cmake/shared/) over each
# mode's tree; it also configures parent projects that add this one. A plain script, so it runs in every tree: the option
# itself only changes the tree it is set in. The mapping from a mode to its options is the copy's, and build-tools holds its
# cases. Top level only, where the checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_sanitize_option
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/sanitize_checks
                     -DNLOHMANN_JSON_SRC=${nlohmann_json_SOURCE_DIR}
                     -DTOMLPLUSPLUS_SRC=${tomlplusplus_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/sanitize_checks/check_sanitize_option.cmake)
endif()

# In a sanitizer tree only: what proves the options are live. CRYPTOCOGS_SANITIZE is a build option, so only the tree it
# is set in runs these.
#
# A canary commits one deliberate violation and is registered only in the mode that must catch it. The copy's
# check_sanitizer_canary.cmake requires a non-zero exit AND the sanitizer's own report, so a tree whose options never reached
# the compiler goes red here while every real test stays green. The expectation is a regex over the first line of the report,
# the same text from GCC's runtime and Clang's.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND
   (CRYPTOCOGS_SANITIZE STREQUAL "asan" OR CRYPTOCOGS_SANITIZE STREQUAL "tsan"))
    function(cryptocogs_add_canary name expected_report)
        add_executable(${name} sanitize_checks/canaries/${name}.cpp)
        if(ARGN)
            target_link_libraries(${name} PRIVATE ${ARGN})
        endif()
        add_test(NAME sanitizer_${name}
                 COMMAND ${CMAKE_COMMAND}
                         -DCANARY=$<TARGET_FILE:${name}>
                         "-DEXPECT=${expected_report}"
                         -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_sanitizer_canary.cmake)
    endfunction()

    if(CRYPTOCOGS_SANITIZE STREQUAL "asan")
        cryptocogs_add_canary(canary_asan  "AddressSanitizer: heap-use-after-free")
        cryptocogs_add_canary(canary_ubsan "runtime error: signed integer overflow")
    else()
        find_package(Threads REQUIRED)
        cryptocogs_add_canary(canary_tsan  "ThreadSanitizer: data race" Threads::Threads)
    endif()

    # Every compile unit and every executable carries the mode's options. The canaries show the sanitizer works in the
    # executables they are; the copy's coverage scan shows no other unit was left out, the fetched dependencies' included. It
    # reads the compile_commands.json and the link.txt files that the Makefiles generator writes, and its floors are this
    # project's: fewer than 20 units or 5 link lines, as a wrong tree or a layout of CMake's files that it cannot read would
    # give, fail it.
    if(CMAKE_GENERATOR MATCHES "Makefiles")
        add_test(NAME test_sanitizer_coverage
                 COMMAND ${CMAKE_COMMAND}
                         -DBUILD_DIR=${CMAKE_BINARY_DIR}
                         -DMODE=${CRYPTOCOGS_SANITIZE}
                         -DMIN_UNITS=20
                         -DMIN_EXECUTABLES=5
                         -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_sanitizer_coverage.cmake)
    endif()
endif()

#-------------------------------------------------------------------------------
# clang-tidy, opt in (plan clang-tidy-opt-in-test-step): plain cmake -P scripts, one of them the copy's check
#-------------------------------------------------------------------------------

# The gate is the copy's modules/build_tools_clang_tidy.cmake, and build-tools holds its functions, its walk of the targets, its
# units check and its canaries to cases of its own. What the root does with it is this project's: it refuses a tool that it cannot
# run, and a tool with the tests off, before it fetches a dependency; as a subproject it ignores the gate and never includes the
# module; and with a tool it registers the units of every adapter, none of a dependency or of the sanitizer trees' canaries, and
# the six tests that prove the gate bites. The real root is configured six times, over the dependency sources this build already
# fetched, so it needs no network and compiles nothing. Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_clang_tidy_wiring
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/clang_tidy_checks
                     -DNLOHMANN_JSON_SRC=${nlohmann_json_SOURCE_DIR}
                     -DTOMLPLUSPLUS_SRC=${tomlplusplus_SOURCE_DIR}
                     -DIXWEBSOCKET_SRC=${ixwebsocket_SOURCE_DIR}
                     -DGOOGLETEST_SRC=${googletest_SOURCE_DIR}
                     -DBACKWARD_SRC=${backward_SOURCE_DIR}
                     -DSPDLOG_SRC=${spdlog_SOURCE_DIR}
                     -DCLI11_SRC=${cli11_SOURCE_DIR}
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/clang_tidy_checks/check_clang_tidy_wiring.cmake)
endif()

# .clang-tidy and .clangd: the one list of checks that the editor and the gate share, and the header filter that admits every
# header the checkout owns below include/, src/ and tests/ and the own header's canary, which the root's call lays in
# <tree>/clang_tidy_canary/include/exchange/, and excludes _deps. The copy's check_clang_tidy_config.cmake has the rules, among them
# that the root registers the gate after its last add_subdirectory. It runs in every tree, because the editor reads .clang-tidy
# whether or not the gate is on. Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_clang_tidy_config
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     "-DHEADER_DIRS=include;src;tests"
                     -DOWN_HEADER_DIR=exchange
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_clang_tidy_config.cmake)
endif()

#-------------------------------------------------------------------------------
# Compiler warnings (plan warnings-as-errors): plain cmake -P scripts, two of them the copy's checks
#-------------------------------------------------------------------------------

# Every unit of this project in this tree carries the warning flags, -Werror exactly where CRYPTOCOGS_WARNINGS_AS_ERRORS is on, and
# no dependency's carries them: the copy's check_warning_flags.cmake reads this tree's compile_commands.json, with the flags that
# the copy's build_tools_get_warning_flags gives this compiler, as the root does, and build-tools holds the scan and the list to
# cases of its own. Each directory that the root gives the flags holds a unit of the project: src, tests, and tests/benchmarks
# where the root adds it, with the benchmarks on and a venue on. A tree with a single venue holds thirty or more of the project's
# units, and one with none fifteen, so the floor is 10. Registered for the three compiler ids that get the flags (the scan refuses
# any other), at the top level, where the generator writes compile_commands.json: the Makefiles and Ninja generators.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR AND CMAKE_CXX_COMPILER_ID MATCHES "^(GNU|Clang|AppleClang)$" AND
   CMAKE_GENERATOR MATCHES "Makefiles|Ninja")
    set(_cryptocogs_warning_directories src tests)
    if(CRYPTOCOGS_BUILD_BENCHMARKS AND (CRYPTOCOGS_BUILD_KRAKEN OR CRYPTOCOGS_BUILD_BINANCE OR CRYPTOCOGS_BUILD_COINBASE OR
                                        CRYPTOCOGS_BUILD_CRYPTOCOM))
        list(APPEND _cryptocogs_warning_directories tests/benchmarks)
    endif()
    # The option's value as if() reads it, as the copy's module reads the value that the root gives it: ON or OFF, so that an
    # empty value, which is false there, is not one that the scan refuses as not set.
    set(_cryptocogs_warnings_as_errors OFF)
    if(CRYPTOCOGS_WARNINGS_AS_ERRORS)
        set(_cryptocogs_warnings_as_errors ON)
    endif()
    add_test(NAME test_warning_flags
             COMMAND ${CMAKE_COMMAND}
                     -DBINARY_DIR=${PROJECT_BINARY_DIR}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DCOMPILER_ID=${CMAKE_CXX_COMPILER_ID}
                     -DWARNINGS_AS_ERRORS=${_cryptocogs_warnings_as_errors}
                     "-DDIRECTORIES=${_cryptocogs_warning_directories}"
                     -DMIN_UNITS=10
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_warning_flags.cmake)
endif()

# No workflow turns the option off: the copy's check_workflow_options.cmake refuses a line of .github/workflows/, or of a local
# action that one uses, that names CRYPTOCOGS_WARNINGS_AS_ERRORS outside a YAML comment, and, where the environment's
# GITHUB_ACTIONS is true, as in every run of GitHub Actions, a tree whose cache has the option off, which holds the routes that name
# it on no line (a repository variable, a preset, a script). So CI builds what the default builds. Top level only, where the
# checkout it reads is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_workflow_options
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DOPTIONS=CRYPTOCOGS_WARNINGS_AS_ERRORS
                     -DBINARY_DIR=${PROJECT_BINARY_DIR}
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_workflow_options.cmake)
endif()

# The flags reach the project's own targets and nothing else, in the trees that the root makes with each value of the option and
# as a subproject of a parent project. It configures the real root into scratch trees, over the dependency sources this build
# already fetched, so it needs no network and compiles nothing, and runs the copy's scan, as test_warning_flags does, over each
# tree's compile_commands.json: with no option and with the other value, as a subproject of a parent project (the scan's parent
# mode), and (where this build has google benchmark) with the benchmarks. It is given this tree's compiler and generator, so that
# what it reads is what this tree builds. Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    # The root fetches google benchmark after this directory is processed, so its sources are named from the cache here: the
    # override if the tree has one, else where FetchContent puts them.
    set(_cryptocogs_benchmark_src "")
    if(CRYPTOCOGS_BUILD_BENCHMARKS)
        if(FETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK)
            set(_cryptocogs_benchmark_src "${FETCHCONTENT_SOURCE_DIR_GOOGLEBENCHMARK}")
        else()
            set(_cryptocogs_benchmark_src "${FETCHCONTENT_BASE_DIR}/googlebenchmark-src")
        endif()
    endif()
    add_test(NAME test_warning_option
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/warning_checks
                     -DCXX=${CMAKE_CXX_COMPILER}
                     -DCXX_ID=${CMAKE_CXX_COMPILER_ID}
                     "-DGENERATOR=${CMAKE_GENERATOR}"
                     -DNLOHMANN_JSON_SRC=${nlohmann_json_SOURCE_DIR}
                     -DTOMLPLUSPLUS_SRC=${tomlplusplus_SOURCE_DIR}
                     -DIXWEBSOCKET_SRC=${ixwebsocket_SOURCE_DIR}
                     -DGOOGLETEST_SRC=${googletest_SOURCE_DIR}
                     -DBACKWARD_SRC=${backward_SOURCE_DIR}
                     -DSPDLOG_SRC=${spdlog_SOURCE_DIR}
                     -DCLI11_SRC=${cli11_SOURCE_DIR}
                     "-DGOOGLEBENCHMARK_SRC=${_cryptocogs_benchmark_src}"
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/warning_checks/check_warning_option.cmake)
endif()

#-------------------------------------------------------------------------------
# Options go to targets, and no CMake file calls a non-target directive: the checks of the copy of build-tools
#-------------------------------------------------------------------------------

# cmake/shared/ is a copy of build-tools at a tag. It holds the build-tree guard that the root runs before project(), the functions
# that map a sanitizer mode and a compiler to their options and the one that gives options to the targets of a directory tree,
# which the root calls for the sanitizer options and the warning flags, the clang-tidy gate that the root registers, with its units
# check and its canaries, and the checks that tests here run with this project's values: test_non_target_directives below, and
# test_tree_name, test_presets, test_cmake_floor, test_standard_guard, test_package_version, test_ci_paths, test_claude_md_budget,
# test_ci_clang_tidy, the sanitizer canaries, test_sanitizer_coverage, whose coverage scan test_sanitize_option runs too,
# test_clang_tidy_config, test_warning_flags, whose scan test_warning_option runs too, and test_workflow_options above; build-tools
# holds their behaviour to its own tests. This holds the copy to its MANIFEST, offline, and CI holds both to the tag
# (cmake-single-platform.yml). Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_build_tools_copy
             COMMAND ${CMAKE_COMMAND}
                     -DCOPY_DIR=${PROJECT_SOURCE_DIR}/cmake/shared
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_copy.cmake)
endif()

# CMake 4.5 reports add_compile_options() and six like it as non-target directives, and a strict configure (-Werror=author), which a
# project that fetches cryptocogs may run, makes each report an error; a CMake before 4.5 reports nothing, so a configure on such a
# host cannot show one. The copy's check reads the code of every CMakeLists.txt, *.cmake and *.cmake.in of the checkout instead, and
# a hit names file:line and the command. It asks for at least three files, so that a moved layout cannot pass by reading nothing. Two
# places write the commands as text and are not read: the copy, which build-tools holds, and check_strict_configure.cmake, which
# writes them into the projects it configures. A plain script, so it runs in every tree. Top level only, where the checkout it reads
# is this project's own.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_non_target_directives
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DMIN_FILES=3
                     "-DEXEMPT=cmake/shared;tests/cmake_checks/check_strict_configure.cmake"
                     -P ${PROJECT_SOURCE_DIR}/cmake/shared/checks/check_non_target_directives.cmake)
endif()

# A strict configure of the real project. On every CMake the check configures the root offline with -Werror=deprecated, which must
# exit 0: no fetched dependency's project is one that CMake reports as deprecated. On CMake 4.5 or later, which reports a
# directory-wide include path as a non-target-directive and makes that an error under -Werror=author, it configures the root, in the
# default, asan and tsan configurations, the tests on and the benchmarks where this tree has them: each must exit 0 with no CMake
# Error, googletest's own calls must be the warnings that the root's demotion makes of them, and none may be for a file of this
# project. With no flags the configure says nothing about the category. A copy of the root with a directive of its own at the end
# must still get the error, and so must a parent project that adds cryptocogs and then fetches a dependency of its own that makes
# the same call, since only the top level demotes. Before 4.5 those cases are skipped and it says so. It is given this tree's
# compiler, generator and dependency sources, as test_warning_option is (the benchmark's sources are named above), so it compiles nothing and needs no
# network. Top level only.
if(CMAKE_SOURCE_DIR STREQUAL PROJECT_SOURCE_DIR)
    add_test(NAME test_strict_configure
             COMMAND ${CMAKE_COMMAND}
                     -DSOURCE_DIR=${PROJECT_SOURCE_DIR}
                     -DSCRATCH_ROOT=${CMAKE_CURRENT_BINARY_DIR}/cmake_checks
                     "-DGENERATOR=${CMAKE_GENERATOR}"
                     -DCXX=${CMAKE_CXX_COMPILER}
                     -DNLOHMANN_JSON_SRC=${nlohmann_json_SOURCE_DIR}
                     -DTOMLPLUSPLUS_SRC=${tomlplusplus_SOURCE_DIR}
                     -DIXWEBSOCKET_SRC=${ixwebsocket_SOURCE_DIR}
                     -DGOOGLETEST_SRC=${googletest_SOURCE_DIR}
                     -DBACKWARD_SRC=${backward_SOURCE_DIR}
                     -DSPDLOG_SRC=${spdlog_SOURCE_DIR}
                     -DCLI11_SRC=${cli11_SOURCE_DIR}
                     "-DGOOGLEBENCHMARK_SRC=${_cryptocogs_benchmark_src}"
                     -P ${CMAKE_CURRENT_SOURCE_DIR}/cmake_checks/check_strict_configure.cmake)
endif()
