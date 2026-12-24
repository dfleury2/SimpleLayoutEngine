# Test example-fonts-utf8: sle-example-fonts loads fonts whose names have characters out of the code page of the system,
# given one by one, with a family, and by their folder. A font that is not found is left out by the example, with
# an error on the standard output: a failure here.
#   cmake -DEXAMPLE=<sle-example-fonts> -DFONT=<file.ttf> -DDIRECTORY=<folder written> -P example-fonts-utf8.cmake
set(font "${DIRECTORY}/été-日本.ttf")
file(MAKE_DIRECTORY "${DIRECTORY}")
configure_file("${FONT}" "${font}" COPYONLY)

foreach (arguments IN ITEMS "${font}" "écran=${font}" "--dir;${DIRECTORY}")
    execute_process(COMMAND "${EXAMPLE}" --check ${arguments} RESULT_VARIABLE result OUTPUT_VARIABLE errors)
    if (NOT result EQUAL 0 OR NOT errors STREQUAL "")
        message(FATAL_ERROR "sle-example-fonts ${arguments}: ${result}\n${errors}")
    endif ()
endforeach ()
