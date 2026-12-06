file(REMOVE "${CHESS_UI_REPORT}")
execute_process(
    COMMAND "${CHESS_UI_TEST}" -o "${CHESS_UI_REPORT},txt"
    RESULT_VARIABLE status
    OUTPUT_VARIABLE stdout
    ERROR_VARIABLE stderr
    TIMEOUT 120)
if(NOT status STREQUAL "0")
    set(report "")
    if(EXISTS "${CHESS_UI_REPORT}")
        file(READ "${CHESS_UI_REPORT}" report)
    endif()
    message(FATAL_ERROR "Qt UI tests failed (${status}).\n${report}\n${stdout}\n${stderr}")
endif()
