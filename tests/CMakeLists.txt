add_executable(lua_logger_core_tests core_tests.cpp)
target_link_libraries(lua_logger_core_tests PRIVATE lua_logger)
add_test(NAME lua_logger_core_tests COMMAND lua_logger_core_tests)

add_executable(lua_logger_comprehensive_tests comprehensive_tests.cpp)
target_link_libraries(lua_logger_comprehensive_tests PRIVATE lua_logger)
add_test(NAME lua_logger_comprehensive_tests COMMAND lua_logger_comprehensive_tests)

# Find Google Test for new tests
find_package(GTest CONFIG REQUIRED)

add_executable(lua_logger_concurrent_tests test_concurrent_logging.cpp)
target_link_libraries(lua_logger_concurrent_tests PRIVATE lua_logger GTest::gtest GTest::gtest_main)
add_test(NAME lua_logger_concurrent_tests COMMAND lua_logger_concurrent_tests)

add_executable(lua_logger_error_handling_tests test_error_handling.cpp)
target_link_libraries(lua_logger_error_handling_tests PRIVATE lua_logger GTest::gtest GTest::gtest_main)
add_test(NAME lua_logger_error_handling_tests COMMAND lua_logger_error_handling_tests)

# Stress tests (optional, can be run separately)
add_executable(lua_logger_stress_tests test_stress.cpp)
target_link_libraries(lua_logger_stress_tests PRIVATE lua_logger GTest::gtest GTest::gtest_main)
# Note: Stress tests are not added to CTest by default due to long runtime
# Run manually with: ./bin/lua_logger_stress_tests

find_program(LUA_LOGGER_TEST_LUA
    NAMES lua lua5.4 lua54
)

if(LUA_LOGGER_TEST_LUA)
    add_test(
        NAME lua_logger_lua_integration
        COMMAND
            "${LUA_LOGGER_TEST_LUA}"
            "${CMAKE_CURRENT_SOURCE_DIR}/lua_integration_test.lua"
            "${CMAKE_BINARY_DIR}"
            "${CMAKE_SOURCE_DIR}"
    )
else()
    message(WARNING "Lua interpreter not found; skipping Lua integration test")
endif()
