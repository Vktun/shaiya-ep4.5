cmake_minimum_required(VERSION 3.20)
project(Ep45Independent LANGUAGES CXX)
# The default root build contains only independently implemented modules.
# Reference-linked adapters use src/server/login_compat in a separate build.
include(CTest)
add_subdirectory(src/server/auth)
add_subdirectory(src/server/runtime)
add_subdirectory(src/client)
if(BUILD_TESTING)
    find_package(Python3 REQUIRED COMPONENTS Interpreter)
    foreach(test_file IN ITEMS test_preflight_ep45.py test_original_client.py test_online_evidence.py test_character_persistence.py test_sql_contract.py test_bind_test_account.py test_launch_local.py test_world_catalog.py)
        add_test(NAME ${test_file}
            COMMAND "${Python3_EXECUTABLE}" -m unittest discover
            -s "${CMAKE_CURRENT_SOURCE_DIR}/tests" -p "${test_file}" -v)
        set_tests_properties(${test_file} PROPERTIES
            WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}")
    endforeach()
    add_test(NAME ep45-account-cli-smoke
        COMMAND "${Python3_EXECUTABLE}" "${CMAKE_CURRENT_SOURCE_DIR}/tests/account_cli_smoke.py"
        "$<TARGET_FILE:ep45-account>")
    set_tests_properties(ep45-account-cli-smoke PROPERTIES TIMEOUT 30)
endif()
