cmake_minimum_required(VERSION 3.20)
project(Ep45Independent LANGUAGES CXX)
# The default root build contains only independently implemented modules.
# Reference-linked adapters use src/server/login_compat in a separate build.
include(CTest)
add_subdirectory(src/server/auth)
add_subdirectory(src/server/runtime)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(test_file IN ITEMS test_preflight_ep45.py test_character_persistence.py)
        add_test(NAME ${test_file}
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover
            -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "${test_file}" -v)
    endforeach()
endif()
