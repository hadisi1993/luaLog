# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

luaLog is a high-performance logging library for Lua with a C++20 backend using spdlog. It provides Lua bindings via sol2 and supports both synchronous and asynchronous logging with multiple sinks, JSON configuration loading, and Lua 5.4 `<close>` auto-flush.

## Build System

This project uses CMake with vcpkg for dependency management.

### Building on Windows

```powershell
cmake -S . -B build `
  -DCMAKE_TOOLCHAIN_FILE="$env:VCPKG_ROOT\scripts\buildsystems\vcpkg.cmake" `
  -DBUILD_TESTS=ON `
  -DBUILD_EXAMPLES=ON

cmake --build build --config Debug
```

### Building on Linux

```bash
cmake -S . -B build \
  -G 'Unix Makefiles' \
  -DCMAKE_TOOLCHAIN_FILE=~/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DBUILD_TESTS=ON \
  -DBUILD_EXAMPLES=ON

cmake --build build -j2
```

### Build Artifacts

- `build/lib/liblua_logger.so` (Linux) or `build/bin/lua_logger.dll` (Windows) - Main shared library
- `build/bin/lua_logger_basic` - Basic usage example
- Test executables in `build/bin/`

## Testing

### Running All Tests

```bash
ctest --test-dir build --output-on-failure
```

### Test Suites

- `lua_logger_core_tests` - Core functionality (config validation, concurrent creation, logger reuse)
- `lua_logger_comprehensive_tests` - 15 test scenarios covering multi-threading, rotation, level filtering, large data volumes
- `lua_logger_concurrent_tests` - Multi-threaded concurrent writes, parallel loggers, concurrent flushing
- `lua_logger_error_handling_tests` - Invalid configs, error paths, JSON parsing errors
- `lua_logger_lua_integration` - Lua-side API completeness verification

### Running Individual Tests

```bash
# Run specific test suite
ctest --test-dir build -R lua_logger_core_tests --output-on-failure

# Run Lua integration test directly
lua tests/lua_integration_test.lua
```

### Stress Tests (Manual)

Stress tests are not included in CTest due to long runtime. Run manually:

```bash
./build/bin/lua_logger_stress_tests
```

Includes 5 scenarios: high concurrency (50 threads, 500K messages), sustained writes (100K messages), multi-logger (20 loggers, 100 threads), queue pressure (small queue 1024), large messages (1KB each).

## Architecture

### Core Components

**LogManager** (`include/lua_logger/log_manager.hpp`, `src/log_manager.cpp`)
- Singleton managing all logger instances
- Handles async thread pool initialization
- Creates loggers from configuration
- Thread-safe registry with shared_mutex

**LuaLogger** (`include/lua_logger/lua_logger.hpp`, `src/lua_logger.cpp`)
- Wrapper around spdlog::logger exposed to Lua
- Provides trace/debug/info/warn/error/critical methods
- Supports Lua 5.4 `<close>` for automatic flush on scope exit
- Non-copyable, movable

**ConfigLoader** (`include/lua_logger/config_loader.hpp`, `src/config_loader.cpp`)
- Loads and validates JSON configuration files
- Parses GlobalConfig → AsyncConfig + LoggerConfig[] + ArchiveConfig
- Validates queue sizes (must be power of 2, max 1MB), thread counts (1-16), sink configurations
- Supports environment variable overrides (LUA_LOG_QUEUE_SIZE, LUA_LOG_THREAD_COUNT, LUA_LOG_LEVEL, LUA_LOG_DIR)

**Lua Bindings** (`include/lua_logger/lua_bindings.hpp`, `src/lua_bindings.cpp`)
- sol2-based bindings exposing C++ API to Lua
- Implements Lua-style format strings via `string.format`
- Exports `luaopen_lua_logger` for `require("lua_logger")`
- Converts Lua tables to C++ config structs

### Data Flow

1. Lua calls `require("lua_logger")` → loads shared library
2. `load_config("config.json")` → ConfigLoader parses JSON → LogManager creates loggers
3. `get_logger("name")` → returns LuaLogger wrapper
4. `logger:info("msg")` → formats via Lua string.format → spdlog::logger → sinks (async or sync)
5. Scope exit with `<close>` → automatic flush

### Configuration Structure

JSON config has three sections:
- `async`: queue_size, thread_count, overflow_policy
- `loggers[]`: name, level, pattern, async flag, sinks[]
- `archive`: retention_days, compress, archive_dir (structure only, not implemented)

Each logger can have multiple sinks: console, basic_file, rotating_file, daily_file, null_sink.

## Dependencies

Managed via vcpkg manifest (`vcpkg.json`):
- **lua** 5.4.8 (pinned to avoid ABI mismatches)
- **spdlog** (logging backend)
- **sol2** (Lua/C++ bindings)
- **nlohmann-json** (JSON parsing)
- **gtest** (C++ unit tests)

## Common Development Tasks

### Adding a New Sink Type

1. Add sink creation logic in `LogManager::create_sink()` in `src/log_manager.cpp`
2. Update `SinkConfig` validation in `ConfigLoader::validate()` in `src/config_loader.cpp`
3. Add test case in `tests/comprehensive_tests.cpp` or create new test file
4. Update `config/logging.json` example if needed

### Adding a New Log Level Method

1. Add method to `LuaLogger` class in `include/lua_logger/lua_logger.hpp`
2. Implement in `src/lua_logger.cpp`
3. Bind to Lua in `src/lua_bindings.cpp` in the `make_module()` function
4. Add test in `tests/lua_integration_test.lua`

### Modifying Configuration Validation

1. Update validation logic in `ConfigLoader::validate()` in `src/config_loader.cpp`
2. Add corresponding test in `tests/test_error_handling.cpp`
3. Update constants in `include/lua_logger/constants.hpp` if adding new limits

## Code Style

- C++20 standard required
- Use `constants.hpp` for all magic numbers
- Doxygen-style comments for public APIs
- RAII patterns (no manual memory management)
- Thread-safe by default (use mutexes where needed)

## Platform Notes

### Windows
- Shared library exports via `WINDOWS_EXPORT_ALL_SYMBOLS`
- Use PowerShell for build commands
- DLL output in `build/bin/`

### Linux
- Tested on CentOS Stream 10 with GCC 14.3.1
- Shared library output in `build/lib/`
- Remote test script available: `remote_test.sh`

## Performance Characteristics

Verified on CentOS Stream 10:
- Async logging: 714,285 msg/s (comprehensive tests)
- High concurrency: 190,403 msg/s (50 threads)
- Single-thread peak: 456,621 msg/s
- Multi-logger: 147,275 msg/s (20 loggers, 100 threads)
- Large messages: 238 MB/s (1KB messages)

## Known Limitations

- Archive functionality is configured but not implemented
- Lua 5.4 required for `<close>` support (earlier versions lack this feature)
- Queue size must be power of 2 for async logging
- Thread count limited to 1-16 for async pool
