# check_read_only_text_fixtures.cmake — test_read_only_text_fixtures: the read-only text check accepts what it should and refuses
# what it should.
#
# Run by ctest as `cmake -DSCRATCH_ROOT=<dir> -P check_read_only_text_fixtures.cmake`. It needs no configure and no build tree.
# It makes small checkouts in SCRATCH_ROOT and runs check_read_only_text.cmake over each in a child run, because a refusal is a
# FATAL_ERROR and that ends a `cmake -P` run. A case that must be accepted has to exit 0 and say what it counted. A case that must
# be refused has to exit non-zero with a message that names each file and line it refuses, because that is what the person who
# wrote the line reads.
#
# The check script is the one beside this script, so a hand-made change to a scratch copy of the repo must fail on the case it
# breaks. The scratch directory is made fresh and removed at the end.

cmake_minimum_required(VERSION 4.0)

if(NOT DEFINED SCRATCH_ROOT)
    message(FATAL_ERROR "usage: cmake -DSCRATCH_ROOT=<dir> -P check_read_only_text_fixtures.cmake")
endif()

set(CHECKER "${CMAKE_CURRENT_LIST_DIR}/check_read_only_text.cmake")
if(NOT EXISTS "${CHECKER}")
    message(FATAL_ERROR "found no ${CHECKER}: this test runs the read-only text check, which is missing")
endif()
set(SCRATCH "${SCRATCH_ROOT}/read_only_text")
file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")

# A file of a checkout: its text is the arguments after the path, joined (directories are made). Each is read as ARGV<n>, which
# keeps its semicolons; a list of them would not.
function(write_file checkout relative)
    set(text "")
    math(EXPR last "${ARGC} - 1")
    foreach(index RANGE 2 ${last})
        string(APPEND text "${ARGV${index}}")
    endforeach()
    set(path "${SCRATCH}/${checkout}/${relative}")
    get_filename_component(dir "${path}" DIRECTORY)
    file(MAKE_DIRECTORY "${dir}")
    file(WRITE "${path}" "${text}")
endfunction()

set(failures "")

# Run the check over a checkout. ACCEPT must exit 0 and print every word of WORDS; REFUSE must exit non-zero and say every word
# of WORDS in its error, and none of NOT_WORDS. CMake word-wraps a FATAL_ERROR, so the words are compared and not where the lines
# break.
function(expect_check checkout verdict)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "WORDS;NOT_WORDS")
    execute_process(
        COMMAND "${CMAKE_COMMAND}" "-DSOURCE_DIR=${SCRATCH}/${checkout}" -P "${CHECKER}"
        RESULT_VARIABLE status
        OUTPUT_VARIABLE printed
        ERROR_VARIABLE message)
    string(REGEX REPLACE "[ \t\r\n]+" " " words "${printed} ${message}")
    if(verdict STREQUAL "ACCEPT")
        if(NOT "${status}" STREQUAL "0")
            string(APPEND failures "\n  ${checkout}: was refused (${status}), want accepted:\n${message}")
        endif()
    elseif("${status}" STREQUAL "0")
        string(APPEND failures "\n  ${checkout}: was accepted, want refused")
    endif()
    foreach(word IN LISTS arg_WORDS)
        string(FIND "${words}" "${word}" at)
        if(at EQUAL -1)
            string(APPEND failures "\n  ${checkout}: the output does not say '${word}':\n${printed}${message}")
        endif()
    endforeach()
    foreach(word IN LISTS arg_NOT_WORDS)
        string(FIND "${words}" "${word}" at)
        if(NOT at EQUAL -1)
            string(APPEND failures "\n  ${checkout}: the output says '${word}', and must not:\n${printed}${message}")
        endif()
    endforeach()
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# ── accepted ─────────────────────────────────────────────────────────────────────────────────────────────────────────
# Text read through a view, in each kind of file and each directory the check reads.
write_file(views src/views.cpp "double num(const json& j, const std::string_view key) { return 0.0; }\n")
write_file(views include/exchange/common/views.hpp "std::string_view method_str(int m);\n")
write_file(views include/exchange/common/views.inl "inline constexpr std::string_view kPrefix = \"/v1/\";\n")
write_file(views tests/unit/views.cpp "constexpr std::string_view kKey = \"test-key\";\n")
expect_check(views ACCEPT WORDS "files read: 4" "but 0 lines of a C interface" "and 0 of the constants")

# A line that names the C function whose type it is.
write_file(c_interfaces src/env.cpp "const char* home = std::getenv(\"HOME\");\n")
write_file(c_interfaces include/exchange/common/slist.hpp
           "using SlistAppend = std::function<curl_slist*(curl_slist*, const char*)>;\n")
write_file(c_interfaces tests/unit/env.cpp "    const char* saved = ::getenv(\"HOME\");\n")
expect_check(c_interfaces ACCEPT WORDS "3 lines of a C interface (getenv, curl_slist)")

# The constant that waits for a major release.
write_file(until_a_major include/exchange/cryptocom/rest_api.hpp
           "inline constexpr const char* EXEC_INST_POST_ONLY = \"POST_ONLY\";\n")
expect_check(until_a_major ACCEPT WORDS "1 of the constants that wait for a major release")

# Bytes, a buffer that is written to, a char and a reference to one: none is text that is read. Nor is a type whose name only ends
# in char.
write_file(bytes_and_buffers src/bytes.cpp
           "std::string base64_encode(const unsigned char* data, size_t len);\n"
           "unsigned char const* p = nullptr;\n"
           "const signed char* q = nullptr;\n"
           "using uchar = unsigned char;\n"
           "uchar const* u = nullptr;\n"
           "size_t write_cb(char* ptr, size_t size, size_t nmemb, void* userdata);\n"
           "int main(int argc, char* argv[]);\n"
           "const char c = 'x';\n"
           "const char& r = c;\n")
expect_check(bytes_and_buffers ACCEPT WORDS "files read: 1")

# What is not a .hpp, .inl or .cpp under include/, src/ or tests/ is not read: a build tree, docs, another kind of file.
write_file(outside_what_it_reads src/ok.cpp "int x = 0;\n")
write_file(outside_what_it_reads build/debug-macos-arm64/_deps/dep-src/a.cpp "void f(const char* s);\n")
write_file(outside_what_it_reads docs/a.cpp "void f(const char* s);\n")
write_file(outside_what_it_reads src/notes.txt "void f(const char* s);\n")
write_file(outside_what_it_reads src/a.h "void f(const char* s);\n")
expect_check(outside_what_it_reads ACCEPT WORDS "files read: 1")

# ── refused ──────────────────────────────────────────────────────────────────────────────────────────────────────────
write_file(parameter_in_src src/a.cpp "namespace {\ndouble num(const json& j, const char* key) { return 0.0; }\n}\n")
expect_check(parameter_in_src REFUSE WORDS "src/a.cpp:2:" "const char* key" "std::string_view" "C_INTERFACES")

write_file(return_in_include include/exchange/x/a.hpp "char const * method_str(int m);\n")
expect_check(return_in_include REFUSE WORDS "include/exchange/x/a.hpp:1: char const * method_str")

write_file(constant_in_tests tests/unit/fixtures.hpp "#pragma once\n\nnamespace f {\ninline constexpr const char* kJson = \"{}\";\n}\n")
expect_check(constant_in_tests REFUSE WORDS "tests/unit/fixtures.hpp:4:")

# A public constant is held as any other is: the path prefix of the Crypto.com REST API is a view.
write_file(api_prefix include/exchange/cryptocom/rest_api.hpp
           "inline constexpr const char* API_PREFIX = \"/exchange/v1/\";\n"
           "inline constexpr const char* EXEC_INST_POST_ONLY = \"POST_ONLY\";\n")
expect_check(api_prefix REFUSE WORDS "include/exchange/cryptocom/rest_api.hpp:1: inline constexpr const char* API_PREFIX"
             NOT_WORDS "rest_api.hpp:2:")

write_file(in_an_inl include/exchange/x/a.inl "void f(const char* s);\n")
expect_check(in_an_inl REFUSE WORDS "include/exchange/x/a.inl:1:")

# Any spacing, a tab, a const pointer, a pointer to pointer, and a type at the very start of a file.
write_file(spelled_apart src/spacing.cpp
           "const\tchar  *p = nullptr;\n"
           "const char*const q = nullptr;\n"
           "const char** r = nullptr;\n"
           "void g(int, char const*s);\n")
expect_check(spelled_apart REFUSE WORDS "src/spacing.cpp:1:" "src/spacing.cpp:2:" "src/spacing.cpp:3:" "src/spacing.cpp:4:")

# A comment is text like any other.
write_file(in_a_comment src/comment.cpp "// key: a const char* that names the field\nint x = 0;\n")
expect_check(in_a_comment REFUSE WORDS "src/comment.cpp:1:")

# The line numbers survive what a CMake list treats as its own: a line that ends in a backslash, brackets that close on a later
# line, and semicolons.
write_file(line_numbers src/lines.cpp
           "#define TWO_LINES(a) \\\n"
           "    (a)\n"
           "constexpr std::string_view k = R\"({\"data\":[{\n"
           "    \"a\":1}]})\";\n"
           "int a = 0; int b = 0;\n"
           "void f(const char* s);\n"
           "\n"
           "void g(const char* s);\n")
expect_check(line_numbers REFUSE WORDS "src/lines.cpp:6: void f(const char* s)" "src/lines.cpp:8: void g(const char* s)")

# An exception holds for its own line only.
write_file(exception_on_another_line src/env.cpp "const char* home = nullptr;\nvoid set() { home = std::getenv(\"HOME\"); }\n")
expect_check(exception_on_another_line REFUSE WORDS "src/env.cpp:1:" NOT_WORDS "src/env.cpp:2:")

# A check that finds nothing to hold is a failure, not a pass.
write_file(no_source README.md "# nothing to read\n")
expect_check(no_source REFUSE WORDS "found no .hpp, .inl or .cpp file")

file(REMOVE_RECURSE "${SCRATCH}")
if(NOT failures STREQUAL "")
    message(FATAL_ERROR "the read-only text check does not behave as specified:${failures}")
endif()
message(STATUS "the read-only text check accepts views, C interfaces and the constant of cryptocogs#87, and refuses a "
               "const char* for text that is read")
