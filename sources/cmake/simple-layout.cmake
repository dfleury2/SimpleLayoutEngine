include(GNUInstallDirs)

# Libraries and executables in build/<config>, whatever the generator. Without a generator expression, a
# multi-configuration generator adds the <config> subfolder itself (build/ + Release); in
# single-configuration, cmake_layout of Conan already sets the build folder to build/<config>. This is the
# path that conanfile.py declares for the editable mode (self.cpp.build, inherited from cmake_layout).
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY "${PROJECT_BINARY_DIR}")

# simple_layout_install(<target>): installs the library and its public headers (include/), for the Conan
# package (conan create).
function(simple_layout_install target)
    install(TARGETS ${target}
            ARCHIVE DESTINATION ${CMAKE_INSTALL_LIBDIR}
            LIBRARY DESTINATION ${CMAKE_INSTALL_LIBDIR}
            RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
    install(DIRECTORY ${CMAKE_CURRENT_SOURCE_DIR}/include/ DESTINATION ${CMAKE_INSTALL_INCLUDEDIR})
endfunction()

# simple_layout_add_test(NAME SOURCES files... LIBS targets...): doctest executable + CTest test of the same
# name, with the common main (sources/tests/test_main.cpp).
function(simple_layout_add_test name)
    cmake_parse_arguments(T "" "" "SOURCES;LIBS" ${ARGN})
    add_executable(${name} ${T_SOURCES} ${PROJECT_SOURCE_DIR}/sources/tests/test_main.cpp)
    target_link_libraries(${name} PRIVATE doctest::doctest ${T_LIBS})
    # Test sources in UTF-8 (non-ASCII characters in messages); the Windows console is set to UTF-8.
    target_compile_options(${name} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
    add_test(NAME ${name} COMMAND ${name})
endfunction()

# simple_layout_embed(<target> <file> <symbol>): embeds the text file <file> (a .layout) in <target>, as the
# std::string <symbol> of the generated header "embedded/<file name>.hpp" (generated/<target>/embedded/ of the build
# folder: one header per target, a file embedded by several targets is generated for each one), rewritten by
# simple-layout-embed.cmake when the file changes. The file is added to the sources of the target, to be seen in the
# IDE.
function(simple_layout_embed target file symbol)
    get_filename_component(input "${file}" ABSOLUTE)
    get_filename_component(name "${file}" NAME)
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}/embedded/${name}.hpp")
    add_custom_command(OUTPUT "${output}"
                       COMMAND ${CMAKE_COMMAND} -DINPUT=${input} -DOUTPUT=${output} -DSYMBOL=${symbol}
                               -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/simple-layout-embed.cmake
                       DEPENDS "${input}" "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/simple-layout-embed.cmake"
                       COMMENT "Embedding ${name}"
                       VERBATIM)
    target_sources(${target} PRIVATE "${output}" "${input}")
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated/${target}")
    # Literals in UTF-8 (non-ASCII characters in the layouts).
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endfunction()

# simple_layout_embed_tree(<target> <root> <symbol> <file>...): embeds the text files <file> in <target> as a
# memory tree for Engine::add_source: <symbol>, a std::vector of {path relative to the folder <root>, text}, in the
# generated header "embedded/<target>.sources.hpp". The files are added to the sources of the target.
function(simple_layout_embed_tree target root symbol)
    get_filename_component(root "${root}" ABSOLUTE)
    set(inputs "")
    set(keys "")
    foreach(file IN LISTS ARGN)
        get_filename_component(input "${file}" ABSOLUTE)
        file(RELATIVE_PATH key "${root}" "${input}")
        list(APPEND inputs "${input}")
        list(APPEND keys "${key}")
    endforeach()
    # Lists passed to the script with "|", a ";" would split the argument.
    string(REPLACE ";" "|" inputs_arg "${inputs}")
    string(REPLACE ";" "|" keys_arg "${keys}")
    set(output "${CMAKE_CURRENT_BINARY_DIR}/generated/embedded/${target}.sources.hpp")
    add_custom_command(OUTPUT "${output}"
                       COMMAND ${CMAKE_COMMAND} "-DINPUTS=${inputs_arg}" "-DKEYS=${keys_arg}" -DOUTPUT=${output}
                               -DSYMBOL=${symbol} -P ${CMAKE_CURRENT_FUNCTION_LIST_DIR}/simple-layout-embed.cmake
                       DEPENDS ${inputs} "${CMAKE_CURRENT_FUNCTION_LIST_DIR}/simple-layout-embed.cmake"
                       COMMENT "Embedding the memory tree of ${target}"
                       VERBATIM)
    target_sources(${target} PRIVATE "${output}" ${inputs})
    target_include_directories(${target} PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/generated")
    target_compile_options(${target} PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endfunction()
