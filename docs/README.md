# luaLog 项目 README

luaLog 是一个面向 Lua 的高性能日志库。项目使用 C++20 编写，底层基于 spdlog，Lua/C++ 绑定 基于 sol2，支持同步与异步日志、多个 logger、多个 sink、配置文件加载以及 Lua 5.4 `<close>` 自动 flush。

## 主要特性

- Lua 侧通过 `require("lua_logger")` 使用
- 支持 `trace/debug/info/warn/error/critical` 日志级别
- 支持 console、basic_file、rotating_file、daily_file、null_sink
- 支持单 logger 多 sink 输出
- 支持异步日志线程池
- 支持 JSON 配置文件加载
- 支持同名 logger 复用，适合多 Lua VM 场景
- 支持 Lua 5.4 `<close>` 作用域退出自动 flush

## 项目结构

```text
luaLog/
├── include/lua_logger/       # 公共头文件
├── src/                      # C++ 实现
├── config/                   # 示例配置
├── examples/                 # C++ / Lua 示例
├── tests/                    # C++ 与 Lua 测试
├── doc/                      # 方案、评审、测试报告
└── docs/                     # 项目说明文档
```

## 系统架构与流程

### 1. 初始化与配置流程
```mermaid
graph TD
    A[Lua 脚本] -->|require| B(lua_logger 模块)
    B -->|init_async| C[LogManager C++]
    B -->|load_config| D[ConfigLoader C++]
    D -->|解析 JSON| E[spdlog Sinks/Loggers]
    E -->|注册| C
    B -->|get_logger/create| C
    C -->|返回| F[LuaLogger 对象]
    F -->|trace/debug/info...| G[spdlog Logger]
    G -->|异步/同步| H[Sinks: File/Console/etc.]
```

### 2. 日志记录时序
```mermaid
sequenceDiagram
    participant Lua as Lua Script
    participant Bind as Lua Bindings (C++/sol2)
    participant LM as LogManager (C++)
    participant Wrapper as LuaLogger Wrapper
    participant spd as spdlog::logger

    Lua->>Bind: load_config(path)
    Bind->>LM: init_async & create_loggers
    LM-->>Bind: OK
    Lua->>Bind: get_logger(name)
    Bind->>LM: get_logger(name)
    LM-->>Bind: shared_ptr<spdlog::logger>
    Bind-->>Lua: LuaLogger Instance

    Lua->>Wrapper: info("msg: %d", 123)
    Wrapper->>Bind: format_lua_message("msg: %d", 123)
    Bind-->>Wrapper: "msg: 123"
    Wrapper->>spd: info("msg: 123")
    spd-->>Wrapper: Done
    
    Note over Lua, spd: Lua 5.4 Scope End (<close>)
    Lua->>Wrapper: __close()
    Wrapper->>spd: flush()
```

## 依赖

推荐使用 vcpkg manifest 安装依赖。

当前 `vcpkg.json` 固定依赖如下：

| 依赖 | 版本说明 |
|------|----------|
| lua | 固定为 5.4.8 |
| spdlog | vcpkg 当前 baseline |
| sol2 | vcpkg 当前 baseline |
| nlohmann-json | vcpkg 当前 baseline |
| gtest | vcpkg 当前 baseline（用于 C++ 单元测试）|
| fmt | spdlog 间接依赖 |

Lua 固定为 5.4.8，是为了避免动态库编译使用的 Lua ABI 与测试解释器版本不一致。

## Linux 构建

```bash
cd luaLog

cmake -S . -B build \
  -G 'Unix Makefiles' \
  -DCMAKE_TOOLCHAIN_FILE=~/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DBUILD_TESTS=ON \
  -DBUILD_EXAMPLES=ON

cmake --build build -j2
```

构建产物示例：

```text
build/lib/liblua_logger.so
build/bin/lua_logger_basic
build/bin/lua_logger_core_tests
build/bin/lua_logger_comprehensive_tests
```

## 运行测试

完整测试：

```bash
ctest --test-dir build --output-on-failure
```

当前测试目标：

```text
lua_logger_core_tests              # 核心功能测试（配置验证、并发创建等）
lua_logger_comprehensive_tests     # 综合功能测试（15个测试场景）
lua_logger_concurrent_tests        # 并发日志测试（多线程写入、并发刷新）
lua_logger_error_handling_tests    # 异常处理测试（无效配置、错误路径）
lua_logger_lua_integration         # Lua 集成测试
```

### 压力测试

压力测试不包含在 CTest 中，需要手动运行：

```bash
./build/bin/lua_logger_stress_tests
```

压力测试包含 5 个测试场景：

| 测试场景 | 数据量 | 并发度 | 测试目标 |
|---------|--------|--------|----------|
| 高并发压力测试 | 500,000 条 | 50 线程 | 测试高并发场景下的稳定性和吞吐量 |
| 持续写入压力测试 | 100,000 条 | 1 线程 | 测试长时间持续写入的稳定性 |
| 多 Logger 压力测试 | 200,000 条 | 100 线程 (20 Logger) | 测试多 Logger 场景下的扩展性 |
| 队列压力测试 | 100,000 条 | 20 线程 (小队列) | 测试队列溢出处理能力 |
| 大消息压力测试 | 10,000 条 (1KB/条) | 1 线程 | 测试大消息处理能力 |

**性能基准（CentOS Stream 10, GCC 14.3.1）：**

```text
高并发压力测试：190,403 msg/s (50 线程, 500,000 条消息)
持续写入压力测试：456,621 msg/s (单线程, 100,000 条消息)
多 Logger 压力测试：147,275 msg/s (100 线程, 20 Logger, 200,000 条消息)
队列压力测试：218,340 msg/s (20 线程, 小队列 1024, 100,000 条消息)
大消息压力测试：243,902 msg/s, 238 MB/s (单线程, 1KB 消息, 10,000 条)
```

Lua 集成测试也可以直接运行：

```bash
lua tests/lua_integration_test.lua
```

该脚本会自动查找项目根目录与 `build` 目录，并加载编译出的 `lua_logger` 动态库。

## Lua 快速开始

```lua
local log = require("lua_logger")

log.init_async(8192, 1, "block")

local app = log.create({
    name = "app",
    level = "debug",
    async = false,
    pattern = "[%Y-%m-%d %T.%e] [%l] [%n] %v",
    sinks = {
        {
            type = "basic_file",
            path = "logs/app.log",
            level = "debug"
        },
        {
            type = "console",
            level = "info"
        }
    }
})

app:info("service started")
app:debug("user_id=%d", 1001)
app:warn("config item missing: %s", "timeout")
app:flush()
```

Lua 5.4 `<close>` 用法：

```lua
do
    local logger <close> = app
    logger:info("scope message")
end
```

离开作用域时会调用 `__close`，内部执行 `flush()`。

## 配置文件使用

示例配置位于：

```text
config/logging.json
```

Lua 侧加载：

```lua
local log = require("lua_logger")

local result = log.validate_config("config/logging.json")
if result ~= true then
    for _, err in ipairs(result) do
        io.stderr:write(err .. "\n")
    end
    os.exit(1)
end

log.load_config("config/logging.json")

local app = log.get_logger("app")
local audit = log.get_logger("audit")

app:info("application started")
audit:warn("sensitive operation")
log.flush_all()
```

### 配置验证

配置加载时会自动进行严格验证，包括：

- **异步配置验证**：
  - `queue_size` 必须是 2 的幂，且不超过 1MB（1048576）
  - `thread_count` 必须在 1-16 之间
  - `overflow_policy` 必须是 `block` 或 `overrun_oldest`

- **归档配置验证**：
  - `retention_days` 必须非负

- **Logger 配置验证**：
  - Logger 名称不能为空且不能重复
  - 日志级别必须有效（trace/debug/info/warn/error/critical/off）
  - 至少需要一个 sink

- **Sink 配置验证**：
  - 文件类型 sink 必须提供 `path`
  - `rotating_file` 必须提供有效的 `max_size`（如 "10MB"）和正整数 `max_files`
  - `daily_file` 必须提供 `hour` 和 `minute`

无效配置会抛出异常并包含详细的错误信息。

## 常量管理

项目使用集中的常量定义文件 `include/lua_logger/constants.hpp` 管理所有配置常量：

```cpp
namespace lua_logger::constants {
    // 缓冲区配置
    constexpr size_t DEFAULT_BUFFER_SIZE = 8192;
    constexpr size_t MIN_BUFFER_SIZE = 1024;
    constexpr size_t MAX_BUFFER_SIZE = 65536;
    
    // 线程池配置
    constexpr size_t DEFAULT_THREAD_POOL_SIZE = 1;
    constexpr size_t MIN_THREAD_POOL_SIZE = 1;
    constexpr size_t MAX_THREAD_POOL_SIZE = 16;
    
    // 日志轮转配置
    constexpr size_t DEFAULT_MAX_FILES = 3;
    constexpr size_t MIN_MAX_FILES = 1;
    constexpr size_t MAX_MAX_FILES = 365;
    
    // 归档配置
    constexpr int DEFAULT_RETENTION_DAYS = 30;
    
    // 队列配置
    constexpr size_t DEFAULT_QUEUE_SIZE = 8192;
}
```

这些常量在整个项目中统一使用，避免了魔法数字的出现，提高了代码的可维护性。

## 支持的 sink 类型

| type | 说明 | 主要参数 |
|------|------|----------|
| `console` / `stdout` | 输出到标准输出 | `level`, `pattern` |
| `stderr` | 输出到标准错误 | `level`, `pattern` |
| `basic_file` / `file` | 普通文件日志 | `path`, `level`, `pattern` |
| `rotating_file` | 按大小轮转文件 | `path`, `max_size`, `max_files` |
| `daily_file` | 按日期轮转文件 | `path`, `hour`, `minute` |
| `null_sink` / `null` | 丢弃日志 | 无 |

## 环境变量覆盖

配置加载时支持以下环境变量：

| 环境变量 | 说明 |
|----------|------|
| `LUA_LOG_QUEUE_SIZE` | 覆盖异步队列大小 |
| `LUA_LOG_THREAD_COUNT` | 覆盖异步线程数 |
| `LUA_LOG_LEVEL` | 覆盖所有 logger 的级别 |
| `LUA_LOG_DIR` | 将文件 sink 输出目录重定向到指定目录 |

非法环境变量值会被忽略，并由最终配置校验兜底。

## 已验证结果

在 Linux VM (CentOS Stream 10) 上完成过完整验证：

```text
Test #1: lua_logger_core_tests ............. Passed (0.00 sec)
Test #2: lua_logger_comprehensive_tests .... Passed (0.05 sec)
Test #3: lua_logger_concurrent_tests ....... Passed (0.03 sec)
Test #4: lua_logger_error_handling_tests ... Passed (0.01 sec)
Test #5: lua_logger_lua_integration ........ Passed (0.01 sec)

100% tests passed, 0 tests failed out of 5

Total Test time (real) = 0.11 sec
```

**测试覆盖：**
- 核心功能测试：配置验证、并发创建、Logger 复用
- 综合功能测试：15个测试场景，覆盖多线程、轮转、级别过滤、大数据量等
- 并发测试：多线程同时写入、多 Logger 并行、并发刷新
- 异常处理测试：无效配置、错误路径、JSON 解析错误
- Lua 集成测试：Lua 侧 API 完整性验证

**性能指标：**
- 异步日志吞吐量：714,285 msg/s（综合测试）
- 高并发吞吐量：190,403 msg/s（50 线程压力测试）
- 单线程峰值吞吐量：456,621 msg/s（持续写入压力测试）
- 多 Logger 吞吐量：147,275 msg/s（100 线程，20 Logger）
- 大消息处理速率：238 MB/s（1KB 消息）
- 并发测试稳定性：10次连续运行 100% 通过

详细测试报告见：

```text
doc/test_report_2026-05-05.md
```

## 后续建议

- 接入 `gcov/lcov` 或 `llvm-cov` 生成覆盖率报告
- 将综合测试拆分成更小的测试文件
- 增加 Windows 构建验证
- 添加性能基准测试（benchmark）
- 添加更多的 Lua 异常路径测试
- 考虑添加日志归档功能的实现（当前只有配置结构）
- 添加 .clang-format 配置文件以统一代码风格

## 最近更新 (2026-05-10)

### 新增功能
- ✅ 添加并发日志测试套件（`test_concurrent_logging.cpp`）
  - 多线程同时写入同一 Logger
  - 多个 Logger 并行写入
  - 并发刷新测试
  
- ✅ 添加异常处理测试套件（`test_error_handling.cpp`）
  - 无效日志级别测试
  - 无效 sink 类型测试
  - 文件路径缺失测试
  - 不可写目录测试
  - 无效 JSON 配置测试
  - 重复 Logger 名称测试
  - 异步队列溢出测试
  - 配置验证错误测试

- ✅ 添加压力测试套件（`test_stress.cpp`）
  - **高并发压力测试**：50 线程并发写入 500,000 条日志
  - **持续写入压力测试**：单线程持续写入 100,000 条日志
  - **多 Logger 压力测试**：20 个 Logger，100 个线程，200,000 条日志
  - **队列压力测试**：小队列（1024）+ 20 线程高压，100,000 条日志
  - **大消息压力测试**：1KB 大消息，10,000 条日志

### 代码改进
- ✅ 添加常量管理文件（`include/lua_logger/constants.hpp`）
  - 集中管理所有配置常量
  - 消除魔法数字
  - 提高代码可维护性

- ✅ 增强配置验证逻辑
  - 添加 `archive.retention_days` 非负验证
  - 添加 `rotating_file` sink 的 `max_size` 字符串格式验证
  - 改进错误信息的详细程度

### 测试覆盖
- 测试用例数量：从 28 个增加到 39 个（功能测试）+ 5 个（压力测试）
- 功能测试通过率：100% (39/39)
- 压力测试通过率：100% (5/5)
- 新增并发稳定性测试：10次连续运行验证
- 跨平台验证：Linux (CentOS Stream 10) 环境完整验证

### 性能验证
- **高并发场景**：50 线程，190,403 msg/s
- **单线程峰值**：456,621 msg/s
- **多 Logger 扩展性**：20 Logger + 100 线程，147,275 msg/s
- **队列压力处理**：小队列 1024 + 20 线程，218,340 msg/s
- **大消息处理**：1KB 消息，238 MB/s
- **稳定性**：所有压力测试场景 100% 通过，无崩溃、无内存泄漏
