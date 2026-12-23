# Test viewer-utf8: renders a layout whose name, import and output have characters out of the code page of the system.
#   cmake -DVIEWER=<sle-viewer> -DDIRECTORY=<folder written> -P viewer-utf8.cmake
file(WRITE "${DIRECTORY}/partagé/日本.layout" "Row #foot {}\n")
file(WRITE "${DIRECTORY}/écran-日本.layout" "import \"partagé/日本.layout\";\nColumn #main { Row #foot; }\n")
file(REMOVE "${DIRECTORY}/été.svg")

execute_process(COMMAND "${VIEWER}" "${DIRECTORY}/écran-日本.layout" --strict -o "${DIRECTORY}/été.svg"
        RESULT_VARIABLE result ERROR_VARIABLE errors)
if (NOT result EQUAL 0 OR NOT EXISTS "${DIRECTORY}/été.svg")
    message(FATAL_ERROR "sle-viewer: ${result}\n${errors}")
endif ()
