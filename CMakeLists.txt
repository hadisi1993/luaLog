cmake_minimum_required(VERSION 3.20)
project(lua_logger VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Options
option(BUILD_TESTS "Build test suite" ON)
option(BUILD_EXAMPLES "Build examples" ON)
option(USE_VCPKG "Use vcpkg for dependency management" ON)

# Set output directories
set(CMAKE_RUNTIME_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/bin)
set(CMAKE_LIBRARY_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)
set(CMAKE_ARCHIVE_OUTPUT_DIRECTORY ${CMAKE_BINARY_DIR}/lib)

# Find dependencies
if(USE_VCPKG)
    find_package(spdlog CONFIG REQUIRED)
    find_package(nlohmann_json CONFIG REQUIRED)
    find_package(Lua REQUIRED)
else()
    # Manual dependency paths
    find_package(spdlog REQUIRED)
    find_package(nlohmann_json REQUIRED)
    find_package(Lua REQUIRED)
endif()

# sol2 is header-only, add as subdirectory or find_package
if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sol2")
    add_subdirectory(third_party/sol2)
else()
    find_package(sol2 CONFIG REQUIRED)
endif()

# Library target
add_library(lua_logger SHARED
    src/log_manager.cpp
    src/lua_logger.cpp
    src/config_loader.cpp
    src/lua_bindings.cpp
)

target_include_directories(lua_logger
    PUBLIC
        $<BUILD_INTERFACE:${CMAKE_CURRENT_SOURCE_DIR}/include>
        $<INSTALL_INTERFACE:include>
    PRIVATE
        ${CMAKE_CURRENT_SOURCE_DIR}/src
        ${LUA_INCLUDE_DIR}
)

target_link_libraries(lua_logger
    PUBLIC
        spdlog::spdlog
        nlohmann_json::nlohmann_json
        sol2::sol2
    PRIVATE
        ${LUA_LIBRARIES}
)

set_target_properties(lua_logger PROPERTIES
    WINDOWS_EXPORT_ALL_SYMBOLS ON
)

# Compiler warnings
if(MSVC)
    target_compile_options(lua_logger PRIVATE /W4)
else()
    target_compile_options(lua_logger PRIVATE -Wall -Wextra -Wpedantic)
endif()

# Tests
if(BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()

# Examples
if(BUILD_EXAMPLES)
    add_subdirectory(examples)
endif()

# Install rules
install(TARGETS lua_logger
    EXPORT lua_logger-targets
    LIBRARY DESTINATION lib
    ARCHIVE DESTINATION lib
    RUNTIME DESTINATION bin
)

install(DIRECTORY include/lua_logger
    DESTINATION include
)

install(EXPORT lua_logger-targets
    FILE lua_logger-targets.cmake
    NAMESPACE lua_logger::
    DESTINATION lib/cmake/lua_logger
)
