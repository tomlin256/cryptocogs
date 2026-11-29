# check_read_only_text.cmake — test_read_only_text: text that code reads is a std::string_view, not a const char*, except where a
# C function has that type.
#
# Run by ctest as `cmake -DSOURCE_DIR=<repo> -P check_read_only_text.cmake`. It fails when
#   - a .hpp, .inl or .cpp file under include/, src/ or tests/ has a line that says const char* or char const* (in any spacing;
#     const char* const and const char** too), and the line names none of the exceptions below, or
#   - it finds no such file at all (a tree that moved must not pass by checking nothing).
#
# Why. A const char* carries no length: every use of it counts to the terminator, and a std::string handed to it is made a C
# string first. A std::string_view carries its length, takes a std::string or a literal as it is, and is what nlohmann::json takes
# as a key. So a parameter that reads text is a const std::string_view in the definition, a function that returns a literal
# returns a std::string_view, and a text constant is a constexpr std::string_view. Where a std::string is wanted, the call
# converts: std::string(view).
#
# The exceptions. A line may say const char* where it names the C function that has that type: getenv, and curl_slist_append,
# whose signature curl_header_list.hpp spells with curl_slist. A new C interface goes into C_INTERFACES, by the name its line says.
# API_PREFIX and EXEC_INST_POST_ONLY, the two public constants of include/exchange/cryptocom/rest_api.hpp, are in UNTIL_A_MAJOR:
# as views they break their callers' source, so they wait for a major release (cryptocogs#87).
#
# What it does not see. It reads lines of text, not C++: a const char* in a comment fails it as one in code does (a comment can say
# "C string"), and a type split over two lines escapes it, as does one spelled through a macro. Bytes (const unsigned char*,
# unsigned char const*) and a buffer that is written to (char*) are not text that is read, and are not matched.
#
# Where it looks. include/, src/ and tests/, found by glob, so a file added later is held too; a build tree is not under them. The
# lines of a file are taken as a CMake list only after the characters that a list treats as its own (';', '[', ']' and '\') are
# swapped out, so that every line is one element and the line numbers are right.
#
# SOURCE_DIR is a parameter so that a hand-made change can be made to a scratch copy of the repo and must fail here.

cmake_minimum_required(VERSION 4.0)

if(NOT DEFINED SOURCE_DIR)
    message(FATAL_ERROR "usage: cmake -DSOURCE_DIR=<repo> -P check_read_only_text.cmake")
endif()

set(C_INTERFACES getenv curl_slist)
set(UNTIL_A_MAJOR API_PREFIX EXEC_INST_POST_ONLY)

# const char* or char const*, where neither word is the end of a longer name. A line is tested with a space in front, so that a
# type at the start of a line has a character before it, and with signed and unsigned char taken out, which are bytes.
set(TEXT_POINTER "[^A-Za-z0-9_](const[ \t]+char|char[ \t]+const)[ \t]*\\*")
set(BYTES "(un)?signed[ \t]+char")

set(files "")
foreach(dir IN ITEMS include src tests)
    file(GLOB_RECURSE found RELATIVE "${SOURCE_DIR}"
         "${SOURCE_DIR}/${dir}/*.hpp" "${SOURCE_DIR}/${dir}/*.inl" "${SOURCE_DIR}/${dir}/*.cpp")
    list(APPEND files ${found})
endforeach()
list(SORT files)
list(LENGTH files file_count)
if(file_count EQUAL 0)
    message(FATAL_ERROR "found no .hpp, .inl or .cpp file under include/, src/ or tests/ of ${SOURCE_DIR}: a check that finds "
                        "nothing to hold would pass")
endif()

set(problems "")
set(c_interface_lines 0)
set(until_a_major_lines 0)
foreach(file IN LISTS files)
    file(READ "${SOURCE_DIR}/${file}" text)
    string(REGEX REPLACE "${BYTES}" "" bare " ${text}")
    if(NOT bare MATCHES "${TEXT_POINTER}")
        continue()
    endif()

    # The file says it somewhere: find the lines.
    string(REPLACE "\\" "<backslash>" text "${text}")
    string(REPLACE ";" "<semicolon>" text "${text}")
    string(REPLACE "[" "<open>" text "${text}")
    string(REPLACE "]" "<close>" text "${text}")
    string(REPLACE "\n" ";" lines "${text}")
    list(LENGTH lines line_count)
    math(EXPR last "${line_count} - 1")
    foreach(index RANGE ${last})
        list(GET lines ${index} line)
        string(REGEX REPLACE "${BYTES}" "" bare " ${line}")
        if(NOT bare MATCHES "${TEXT_POINTER}")
            continue()
        endif()
        set(excepted "")
        foreach(name IN LISTS C_INTERFACES)
            string(FIND "${line}" "${name}" at)
            if(NOT at EQUAL -1)
                set(excepted "c_interface")
            endif()
        endforeach()
        foreach(name IN LISTS UNTIL_A_MAJOR)
            string(FIND "${line}" "${name}" at)
            if(NOT at EQUAL -1)
                set(excepted "until_a_major")
            endif()
        endforeach()
        if(excepted STREQUAL "c_interface")
            math(EXPR c_interface_lines "${c_interface_lines} + 1")
            continue()
        elseif(excepted STREQUAL "until_a_major")
            math(EXPR until_a_major_lines "${until_a_major_lines} + 1")
            continue()
        endif()
        math(EXPR number "${index} + 1")
        string(STRIP "${line}" shown)
        string(REPLACE "<close>" "]" shown "${shown}")
        string(REPLACE "<open>" "[" shown "${shown}")
        string(REPLACE "<semicolon>" ";" shown "${shown}")
        string(REPLACE "<backslash>" "\\" shown "${shown}")
        string(APPEND problems "  ${file}:${number}: ${shown}\n")
    endforeach()
endforeach()

list(JOIN C_INTERFACES ", " c_interface_names)
if(NOT problems STREQUAL "")
    message(FATAL_ERROR "a line says const char* for text that is read:\n${problems}"
                        "Read text through a std::string_view: a const std::string_view parameter in the definition, a "
                        "std::string_view return type for a literal, a constexpr std::string_view constant, and std::string(view) "
                        "where a std::string is wanted. A line may say const char* only where it names the C function that has "
                        "that type (${c_interface_names}); a new one goes into C_INTERFACES in "
                        "tests/cmake_checks/check_read_only_text.cmake.")
endif()
message(STATUS "files read: ${file_count}; no const char* for text that is read, but ${c_interface_lines} lines of a C interface "
               "(${c_interface_names}) and ${until_a_major_lines} of the constants that wait for a major release (cryptocogs#87)")
