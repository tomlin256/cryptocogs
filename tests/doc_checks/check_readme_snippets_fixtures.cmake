# check_readme_snippets_fixtures.cmake — test_readme_snippets_fixtures: the README snippet check accepts what it should and
# refuses what it should (plan readme-snippets-and-venue-sections).
#
# Run by ctest as `cmake -DSCRATCH_ROOT=<dir> -P check_readme_snippets_fixtures.cmake`. It needs no configure and no build tree. It
# makes small checkouts in SCRATCH_ROOT, each a README.md and a tests/readme_snippets/ directory, and runs
# check_readme_snippets.cmake over each in a child run, because a refusal is a FATAL_ERROR and that ends a `cmake -P` run. A case
# that must be accepted has to exit 0 and say how many blocks it held. A case that must be refused has to exit non-zero with a
# message that names the line or the file at fault, because that message is what the person who edited a block or a file reads.
# The fixtures' C++ is text and is never compiled; it holds ';', '[', ']' and '\', which mean something to a CMake list.
#
# The check script is the one beside this script, so a hand-made change to a scratch copy of the repo must fail on the case it
# breaks. The scratch directory is made fresh and removed at the end.

cmake_minimum_required(VERSION 4.0)

if(NOT DEFINED SCRATCH_ROOT)
    message(FATAL_ERROR "usage: cmake -DSCRATCH_ROOT=<dir> -P check_readme_snippets_fixtures.cmake")
endif()

set(CHECKER "${CMAKE_CURRENT_LIST_DIR}/check_readme_snippets.cmake")
if(NOT EXISTS "${CHECKER}")
    message(FATAL_ERROR "found no ${CHECKER}: this test runs the README snippet check, which is missing")
endif()
set(SCRATCH "${SCRATCH_ROOT}/readme_snippets")
file(REMOVE_RECURSE "${SCRATCH}")
file(MAKE_DIRECTORY "${SCRATCH}")

# write_file(<checkout> <path> <text>): one file of a checkout, written as given. Each text is one argument, so the ';' of C++ stays.
function(write_file checkout path text)
    get_filename_component(directory "${SCRATCH}/${checkout}/${path}" DIRECTORY)
    file(MAKE_DIRECTORY "${directory}")
    file(WRITE "${SCRATCH}/${checkout}/${path}" "${text}")
endfunction()

set(failures "")

# Run the check over a checkout. ACCEPT must exit 0 and print every word of WORDS; REFUSE must exit non-zero and say every word of
# WORDS in its error. CMake word-wraps a FATAL_ERROR, so the words are compared and not where the lines break.
function(expect_check checkout verdict)
    cmake_parse_arguments(PARSE_ARGV 2 arg "" "" "WORDS")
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
    set(failures "${failures}" PARENT_SCOPE)
endfunction()

# ── the parts of a checkout ──────────────────────────────────────────────────────────────────────────────────────────
# A file that shows its includes, in a region of their own, and its body in a second, more indented one; the body has a blank line,
# and the C++ holds the four characters that a CMake list reads.
set(FILE_SHOWS_INCLUDES [=[
// banner

// README: begin
#include "exchange/kraken/rest_client.hpp"
#include <string>
// README: end

void readme_kraken_rest() {
    // README: begin
    exchange::kraken::rest::KrakenRestClient client;
    auto resp = client.execute(exchange::kraken::rest::GetServerTimeRequest{});

    if (resp.ok) { const char path[] = "a\\b;c"; }
    // README: end
}
]=])
set(BLOCK_SHOWS_INCLUDES [=[
#include "exchange/kraken/rest_client.hpp"
#include <string>

exchange::kraken::rest::KrakenRestClient client;
auto resp = client.execute(exchange::kraken::rest::GetServerTimeRequest{});

if (resp.ok) { const char path[] = "a\\b;c"; }
]=])

# A fragment: its include and the function's parameter are hidden.
set(FILE_FRAGMENT [=[
// banner

#include "exchange/binance/rest_client.hpp"

void readme_binance_ping(exchange::binance::rest::BinanceRestClient& client) {
    // README: begin
    auto resp = client.execute(exchange::binance::rest::BinancePingRequest{});
    // README: end
}
]=])
set(BLOCK_FRAGMENT [=[
auto resp = client.execute(exchange::binance::rest::BinancePingRequest{});
]=])

set(MARK_REST "<!-- snippet: tests/readme_snippets/kraken_rest.cpp -->")
set(MARK_PING "<!-- snippet: tests/readme_snippets/binance_ping.cpp -->")

# README.md: a heading, the two blocks with their markers (the second with a ~~~ fence and the c++ info string), and a bash block,
# which is not held. The markers are at lines 5 and 16, and the fences at 6 and 17.
string(CONCAT README_AGREES
       "# fixture\n\nThe REST client.\n\n" "${MARK_REST}\n" "```cpp\n" "${BLOCK_SHOWS_INCLUDES}" "```\n\n"
       "${MARK_PING}\n" "~~~c++\n" "${BLOCK_FRAGMENT}" "~~~\n\n" "```bash\n./build/bin/rest_client_example time\n```\n")

function(write_agreeing checkout)
    write_file(${checkout} README.md "${README_AGREES}")
    write_file(${checkout} tests/readme_snippets/kraken_rest.cpp "${FILE_SHOWS_INCLUDES}")
    write_file(${checkout} tests/readme_snippets/binance_ping.cpp "${FILE_FRAGMENT}")
endfunction()

# ── accepted ─────────────────────────────────────────────────────────────────────────────────────────────────────────
write_agreeing(agrees)
write_file(agrees tests/readme_snippets/.DS_Store "not a snippet")
expect_check(agrees ACCEPT WORDS "the README's 2 C++ blocks are copies of their files in tests/readme_snippets/ (2 files)")

write_agreeing(trailing_whitespace_is_not_compared)
string(REPLACE "KrakenRestClient client;" "KrakenRestClient client;   " readme "${README_AGREES}")
write_file(trailing_whitespace_is_not_compared README.md "${readme}")
expect_check(trailing_whitespace_is_not_compared ACCEPT WORDS "the README's 2 C++ blocks")

# ── refused: a block that names no file ──────────────────────────────────────────────────────────────────────────────
write_agreeing(block_has_no_marker)
string(REPLACE "${MARK_REST}\n" "" readme "${README_AGREES}")
write_file(block_has_no_marker README.md "${readme}")
expect_check(block_has_no_marker REFUSE
             WORDS "README.md:5: the C++ block here has no <!-- snippet: tests/readme_snippets/<file>.cpp --> line directly above it"
                   "tests/readme_snippets/kraken_rest.cpp: no block of README.md names it")

write_agreeing(cxx_info_string_is_cpp)
string(REPLACE "${MARK_PING}\n~~~c++" "~~~cxx" readme "${README_AGREES}")
write_file(cxx_info_string_is_cpp README.md "${readme}")
expect_check(cxx_info_string_is_cpp REFUSE WORDS "README.md:16: the C++ block here has no")

write_agreeing(marker_names_no_file)
string(REPLACE "kraken_rest.cpp -->" "kraken_missing.cpp -->" readme "${README_AGREES}")
write_file(marker_names_no_file README.md "${readme}")
expect_check(marker_names_no_file REFUSE
             WORDS "README.md:5: the marker names tests/readme_snippets/kraken_missing.cpp, which does not exist")

write_agreeing(marker_names_a_file_elsewhere)
string(REPLACE "tests/readme_snippets/kraken_rest.cpp -->" "tests/unit/kraken_rest.cpp -->" readme "${README_AGREES}")
write_file(marker_names_a_file_elsewhere README.md "${readme}")
expect_check(marker_names_a_file_elsewhere REFUSE
             WORDS "README.md:5: the marker names tests/unit/kraken_rest.cpp, which is not a .cpp file directly in tests/readme_snippets/")

write_agreeing(marker_is_misspelt)
string(REPLACE "${MARK_REST}" "<!--snippet:tests/readme_snippets/kraken_rest.cpp-->" readme "${README_AGREES}")
write_file(marker_is_misspelt README.md "${readme}")
expect_check(marker_is_misspelt REFUSE
             WORDS "README.md:5: a snippet marker is the line <!-- snippet: tests/readme_snippets/<file>.cpp -->, and this is"
                   "README.md:6: the C++ block here has no")

write_agreeing(marker_is_above_another_block)
string(REPLACE "```bash" "${MARK_REST}\n```bash" readme "${README_AGREES}")
write_file(marker_is_above_another_block README.md "${readme}")
expect_check(marker_is_above_another_block REFUSE WORDS "README.md:21: the snippet marker here is not directly above a C++ block")

write_agreeing(marker_is_above_a_blank_line)
string(REPLACE "${MARK_REST}\n" "${MARK_REST}\n\n" readme "${README_AGREES}")
write_file(marker_is_above_a_blank_line README.md "${readme}")
expect_check(marker_is_above_a_blank_line REFUSE
             WORDS "README.md:5: the snippet marker here is not directly above a C++ block" "README.md:7: the C++ block here has no")

# ── refused: a block that is not its file's shown text ───────────────────────────────────────────────────────────────
write_agreeing(block_differs_by_one_line)
string(REPLACE "GetServerTimeRequest{}" "GetSystemStatusRequest{}" readme "${README_AGREES}")
write_file(block_differs_by_one_line README.md "${readme}")
expect_check(block_differs_by_one_line REFUSE
             WORDS "README.md:11: the block of line 6 differs from tests/readme_snippets/kraken_rest.cpp:11"
                   "the README has \"auto resp = client.execute(exchange::kraken::rest::GetSystemStatusRequest{});\""
                   "the file shows \"auto resp = client.execute(exchange::kraken::rest::GetServerTimeRequest{});\"")

write_agreeing(special_characters_are_compared)
string(REPLACE "a\\\\b;c" "a\\\\b,c" readme "${README_AGREES}")
write_file(special_characters_are_compared README.md "${readme}")
expect_check(special_characters_are_compared REFUSE
             WORDS "README.md:13: the block of line 6 differs from tests/readme_snippets/kraken_rest.cpp:13" "b,c")

write_agreeing(regions_are_joined_by_one_blank_line)
string(REPLACE "#include <string>\n\nexchange" "#include <string>\nexchange" readme "${README_AGREES}")
write_file(regions_are_joined_by_one_blank_line README.md "${readme}")
expect_check(regions_are_joined_by_one_blank_line REFUSE
             WORDS "README.md:9: the block of line 6 differs from tests/readme_snippets/kraken_rest.cpp (the blank line that joins two regions)")

write_agreeing(block_has_a_line_more)
string(REPLACE "${BLOCK_FRAGMENT}" "${BLOCK_FRAGMENT}std::ignore = resp;\n" readme "${README_AGREES}")
write_file(block_has_a_line_more README.md "${readme}")
expect_check(block_has_a_line_more REFUSE
             WORDS "README.md:19: the block of line 17 goes on with \"std::ignore = resp"
                   "tests/readme_snippets/binance_ping.cpp shows nothing more")

write_agreeing(block_has_a_line_less)
string(REPLACE "\nif (resp.ok) { const char path[] = \"a\\\\b;c\"; }\n" "" readme "${README_AGREES}")
write_file(block_has_a_line_less README.md "${readme}")
expect_check(block_has_a_line_less REFUSE
             WORDS "README.md:12: the block of line 6 ends here, and tests/readme_snippets/kraken_rest.cpp:12 shows more: (a blank line)")

# ── refused: a file that the README does not hold, or that the build does not compile ────────────────────────────────
write_agreeing(file_is_named_twice)
string(REPLACE "${MARK_PING}" "${MARK_REST}" readme "${README_AGREES}")
write_file(file_is_named_twice README.md "${readme}")
expect_check(file_is_named_twice REFUSE
             WORDS "tests/readme_snippets/kraken_rest.cpp: the blocks of README.md lines 6 and 17 name it"
                   "tests/readme_snippets/binance_ping.cpp: no block of README.md names it")

write_agreeing(file_is_named_by_no_block)
write_file(file_is_named_by_no_block tests/readme_snippets/kraken_orphan.cpp "// README: begin\nint x;\n// README: end\n")
expect_check(file_is_named_by_no_block REFUSE
             WORDS "tests/readme_snippets/kraken_orphan.cpp: no block of README.md names it, so the README does not show it")

write_agreeing(file_has_no_venue_prefix)
string(REPLACE "binance_ping.cpp" "ping.cpp" readme "${README_AGREES}")
write_file(file_has_no_venue_prefix README.md "${readme}")
write_file(file_has_no_venue_prefix tests/readme_snippets/ping.cpp "${FILE_FRAGMENT}")
file(REMOVE "${SCRATCH}/file_has_no_venue_prefix/tests/readme_snippets/binance_ping.cpp")
expect_check(file_has_no_venue_prefix REFUSE
             WORDS "tests/readme_snippets/ping.cpp: is not named <venue>_<what>.cpp for one of kraken, binance, coinbase, cryptocom, revolutx"
                   "so the build never compiles it")

write_agreeing(directory_in_the_directory)
file(MAKE_DIRECTORY "${SCRATCH}/directory_in_the_directory/tests/readme_snippets/kraken_more")
expect_check(directory_in_the_directory REFUSE
             WORDS "tests/readme_snippets/kraken_more: is a directory")

# ── refused: regions that are not well formed ────────────────────────────────────────────────────────────────────────
write_agreeing(region_has_no_end)
string(REPLACE "    // README: end\n}" "}" file_text "${FILE_SHOWS_INCLUDES}")
write_file(region_has_no_end tests/readme_snippets/kraken_rest.cpp "${file_text}")
expect_check(region_has_no_end REFUSE
             WORDS "tests/readme_snippets/kraken_rest.cpp:9: the region that begins here has no // README: end")

write_agreeing(end_has_no_begin)
string(REPLACE "void readme_kraken_rest() {\n    // README: begin" "void readme_kraken_rest() {" file_text "${FILE_SHOWS_INCLUDES}")
write_file(end_has_no_begin tests/readme_snippets/kraken_rest.cpp "${file_text}")
expect_check(end_has_no_begin REFUSE
             WORDS "tests/readme_snippets/kraken_rest.cpp:13: a // README: end with no // README: begin above it")

write_agreeing(regions_are_nested)
string(REPLACE "#include <string>\n// README: end" "#include <string>" file_text "${FILE_SHOWS_INCLUDES}")
write_file(regions_are_nested tests/readme_snippets/kraken_rest.cpp "${file_text}")
expect_check(regions_are_nested REFUSE
             WORDS "tests/readme_snippets/kraken_rest.cpp:8: a // README: begin inside the region that begins at line 3")

write_agreeing(file_has_no_region)
write_file(file_has_no_region tests/readme_snippets/binance_ping.cpp "#include <string>\nvoid f() {}\n")
expect_check(file_has_no_region REFUSE
             WORDS "tests/readme_snippets/binance_ping.cpp: has no region (// README: begin ... // README: end), so it shows nothing")

write_agreeing(hidden_include_beside_shown_ones)
string(REPLACE "// banner\n" "// banner\n#include <vector>\n" file_text "${FILE_SHOWS_INCLUDES}")
write_file(hidden_include_beside_shown_ones tests/readme_snippets/kraken_rest.cpp "${file_text}")
expect_check(hidden_include_beside_shown_ones REFUSE
             WORDS "tests/readme_snippets/kraken_rest.cpp:2: an #include outside the regions, in a file that shows its includes")

# ── refused: blocks that cannot be held ──────────────────────────────────────────────────────────────────────────────
write_agreeing(cpp_fence_is_indented)
string(REPLACE "${MARK_REST}\n```cpp" "${MARK_REST}\n  ```cpp" readme "${README_AGREES}")
string(REPLACE "if (resp.ok) { const char path[] = \"a\\\\b;c\"; }\n```" "if (resp.ok) { const char path[] = \"a\\\\b;c\"; }\n  ```"
       readme "${readme}")
write_file(cpp_fence_is_indented README.md "${readme}")
expect_check(cpp_fence_is_indented REFUSE WORDS "README.md:6: the C++ block here is indented; a held block starts at column 0")

write_agreeing(block_has_no_closing_fence)
string(REPLACE "~~~\n\n```bash" "\n\n```bash" readme "${README_AGREES}")
write_file(block_has_no_closing_fence README.md "${readme}")
expect_check(block_has_no_closing_fence REFUSE WORDS "README.md:17: the block that opens here has no closing fence")

write_file(readme_has_no_cpp_block README.md "# fixture\n\n```bash\nls\n```\n")
write_file(readme_has_no_cpp_block tests/readme_snippets/kraken_rest.cpp "${FILE_SHOWS_INCLUDES}")
expect_check(readme_has_no_cpp_block REFUSE
             WORDS "README.md has no C++ block, so nothing holds the README's code to code that compiles")

write_file(directory_is_empty README.md "${README_AGREES}")
write_file(directory_is_empty tests/readme_snippets/.DS_Store "not a snippet")
expect_check(directory_is_empty REFUSE
             WORDS "tests/readme_snippets holds no file, so no block can be a copy of one"
                   "README.md:5: the marker names tests/readme_snippets/kraken_rest.cpp, which does not exist")

write_file(directory_is_missing README.md "${README_AGREES}")
expect_check(directory_is_missing REFUSE WORDS "found no tests/readme_snippets directory in")

# ── lines that a CMake list would misread, and blank lines at the ends ───────────────────────────────────────────────
# A line that ends in '\' would join the next line, and a '[' that does not close would join every line after it, if the check
# kept them as they are. The block is accepted, and a difference after them is reported at its own line.
set(FILE_LISTS [=[
// README: begin
#define READ_ME_TWICE(x) \
    x; x
int list_bracket[2]; // [ opens here and closes nowhere on this line
int after_both = 0;
// README: end
]=])
string(CONCAT README_LISTS "# fixture\n\n" "<!-- snippet: tests/readme_snippets/kraken_lists.cpp -->\n" "```cpp\n"
       "#define READ_ME_TWICE(x) \\\n    x; x\nint list_bracket[2]; // [ opens here and closes nowhere on this line\n"
       "int after_both = 0;\n" "```\n")
write_file(lines_that_a_list_misreads README.md "${README_LISTS}")
write_file(lines_that_a_list_misreads tests/readme_snippets/kraken_lists.cpp "${FILE_LISTS}")
expect_check(lines_that_a_list_misreads ACCEPT WORDS "the README's 1 C++ blocks are copies of their files")

string(REPLACE "int after_both = 0;" "int after_both = 1;" readme "${README_LISTS}")
write_file(lines_that_a_list_misreads_are_numbered README.md "${readme}")
write_file(lines_that_a_list_misreads_are_numbered tests/readme_snippets/kraken_lists.cpp "${FILE_LISTS}")
expect_check(lines_that_a_list_misreads_are_numbered REFUSE
             WORDS "README.md:8: the block of line 4 differs from tests/readme_snippets/kraken_lists.cpp:5")

# Blank lines at the ends of a block, and of a region, are not compared.
write_agreeing(blank_lines_at_the_ends)
string(REPLACE "```cpp\n#include" "```cpp\n\n#include" readme "${README_AGREES}")
string(REPLACE "BinancePingRequest{});\n~~~" "BinancePingRequest{});\n\n~~~" readme "${readme}")
write_file(blank_lines_at_the_ends README.md "${readme}")
string(REPLACE "    // README: begin\n    auto resp" "    // README: begin\n\n    auto resp" file_text "${FILE_FRAGMENT}")
string(REPLACE "BinancePingRequest{});\n    // README: end" "BinancePingRequest{});\n\n    // README: end" file_text "${file_text}")
write_file(blank_lines_at_the_ends tests/readme_snippets/binance_ping.cpp "${file_text}")
expect_check(blank_lines_at_the_ends ACCEPT WORDS "the README's 2 C++ blocks")

# A marker on the last line of the README is above nothing.
write_agreeing(marker_at_the_end)
write_file(marker_at_the_end README.md "${README_AGREES}${MARK_REST}\n")
expect_check(marker_at_the_end REFUSE WORDS "README.md:24: the snippet marker here is not directly above a C++ block")

# ── refused: every problem is named, so that one run puts the README right ───────────────────────────────────────────
write_agreeing(every_problem_is_named)
string(REPLACE "GetServerTimeRequest{}" "GetSystemStatusRequest{}" readme "${README_AGREES}")
string(REPLACE "${MARK_PING}\n" "" readme "${readme}")
write_file(every_problem_is_named README.md "${readme}")
write_file(every_problem_is_named tests/readme_snippets/kraken_orphan.cpp "int x;\n")
expect_check(every_problem_is_named REFUSE
             WORDS "README.md:11: the block of line 6 differs from tests/readme_snippets/kraken_rest.cpp:11"
                   "README.md:16: the C++ block here has no"
                   "tests/readme_snippets/binance_ping.cpp: no block of README.md names it"
                   "tests/readme_snippets/kraken_orphan.cpp: has no region"
                   "tests/readme_snippets/kraken_orphan.cpp: no block of README.md names it")

file(REMOVE_RECURSE "${SCRATCH}")
if(NOT failures STREQUAL "")
    message(FATAL_ERROR "the README snippet check does not behave as specified:${failures}")
endif()
message(STATUS "the README snippet check accepts the checkouts whose blocks are copies of their files and refuses the ones where "
               "they are not")
