# Invoked on every build; leave the generated header untouched when unchanged.
if(NOT DEFINED SOURCE_DIR OR NOT DEFINED OUTPUT_HEADER)
    message(FATAL_ERROR "SOURCE_DIR and OUTPUT_HEADER are required")
endif()
set(revision "unknown")
# A source archive nested in an unrelated repository must not inherit its HEAD.
if(EXISTS "${SOURCE_DIR}/.git" AND EXISTS "${GIT_EXECUTABLE}")
    execute_process(COMMAND "${GIT_EXECUTABLE}" rev-parse --short=12 HEAD
        WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE result
        OUTPUT_VARIABLE head OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
    if("${result}" STREQUAL "0" AND head MATCHES "^[0-9a-f]+$")
        set(revision "${head}")
        execute_process(COMMAND "${GIT_EXECUTABLE}" status --porcelain --untracked-files=no
            WORKING_DIRECTORY "${SOURCE_DIR}" RESULT_VARIABLE status_result
            OUTPUT_VARIABLE tracked_status OUTPUT_STRIP_TRAILING_WHITESPACE ERROR_QUIET)
        if(NOT "${status_result}" STREQUAL "0")
            string(APPEND revision "-status-unknown")
        elseif(NOT tracked_status STREQUAL "")
            string(APPEND revision "-dirty")
        endif()
    endif()
endif()
set(content "#pragma once\n#define SYNTHCAT_BUILD_REVISION \"${revision}\"\n")
if(EXISTS "${OUTPUT_HEADER}")
    file(READ "${OUTPUT_HEADER}" previous)
    if(previous STREQUAL content)
        return()
    endif()
endif()
get_filename_component(output_dir "${OUTPUT_HEADER}" DIRECTORY)
file(MAKE_DIRECTORY "${output_dir}")
file(WRITE "${OUTPUT_HEADER}" "${content}")
