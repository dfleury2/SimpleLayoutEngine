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
