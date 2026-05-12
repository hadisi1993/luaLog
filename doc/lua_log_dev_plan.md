# Lua 高性能日志库开发方案

## 1. 项目概述
本项目旨在为 Lua 5.4+ 开发一个高性能、现代化的日志库。该库将通过 C++20 编写，并利用 `spdlog` 作为后端引擎，`sol2` 作为 Lua/C++ 绑定层，支持同步/异步双模式。

## 2. 技术选型
- **语言标准**: C++20 (利用 Concepts, std::format 风格, std::string_view 等)
- **Lua 版本**: Lua 5.4 (支持 `<close>` 特性)
- **日志后端**: [spdlog](https://github.com/gabime/spdlog) v1.12+ (高性能，支持异步，Pattern 自定义)
- **绑定库**: [sol2](https://github.com/The_Sol_Explosion/sol2) v3.3+ (现代 C++ 风格，类型安全，完整支持 Lua 5.4)
- **构建工具**: CMake 3.20+
- **测试框架**: Catch2 v3 (C++ 单元测试) + busted (Lua 集成测试)
- **依赖管理**: vcpkg (推荐) 或 Git Submodules

## 3. 核心架构设计

### 3.1 模块化设计
- **Wrapper Layer (C++)**: 封装 spdlog 的核心逻辑，处理同步与异步切换。
- **Binding Layer (Sol2)**: 将 C++ 类、枚举、方法映射到 Lua 环境。
- **Interface Layer (Lua)**: 提供最终用户 API，处理 Lua 侧的变长参数和格式化逻辑。

### 3.2 多线程与多虚拟机架构

#### 3.2.1 多 Lua 虚拟机支持
- **设计目标**: 支持多个独立的 Lua 虚拟机（lua_State）同时使用日志库，每个虚拟机可独立创建和管理自己的 Logger 实例
- **实现策略**:
  - `LogManager` 采用进程级单例（非 Lua 状态机绑定），使用 `std::mutex` 保护内部注册表
  - Logger 实例通过 `std::shared_ptr<spdlog::logger>` 管理，支持跨虚拟机共享（通过 name 查找）
  - 每个 Lua 虚拟机通过 sol2 绑定获得独立的 `LuaLogger` 用户数据，但底层可共享同一 spdlog logger
  
#### 3.2.2 线程安全保证
- **LogManager 注册表**: 使用 `std::unordered_map<std::string, std::shared_ptr<spdlog::logger>>` + `std::shared_mutex`
  - 读操作（查找 Logger）使用共享锁（`std::shared_lock`）
  - 写操作（创建/删除 Logger）使用独占锁（`std::unique_lock`）
- **spdlog 内部线程安全**: spdlog 的 logger 本身是线程安全的，多个线程可同时调用同一 logger 的日志方法
- **异步线程池**: 全局共享一个 `spdlog::thread_pool`，所有异步 logger 复用该线程池

#### 3.2.3 Logger 命名与隔离策略
- **命名规范**: 建议使用 `<vm_id>.<logger_type>` 格式（如 `vm1.app`, `vm2.network`）
- **共享场景**: 多个虚拟机可通过相同 name 获取同一 logger（如全局审计日志）
- **隔离场景**: 每个虚拟机使用唯一 name 创建独立 logger（如业务日志）

### 3.3 关键类设计
- **`LogManager`**: 全局管理器，负责单例维护、异步线程池初始化及 Logger 实例生命周期。
  - 线程安全：使用 `std::call_once` + `std::shared_ptr` 保证单例安全
  - 支持多 Lua 状态机共享同一 Logger 实例（通过 name 查找）
  - 提供 `get_or_create(name, config)` 接口，支持惰性创建和复用
- **`LuaLogger`**: 暴露给 Lua 的主要对象，持有 `std::shared_ptr<spdlog::logger>`。
  - 内部持有 spdlog logger 的共享指针，自动管理生命周期
  - 支持动态调整日志级别
  - 线程安全：所有方法调用转发到 spdlog logger（已保证线程安全）
- **`LogConfig`**: 参数配置结构体，支持从 Lua Table 映射。
  - 包含 Sink 配置（多 Sink 支持）、格式化模式、异步参数等

### 3.4 类图（UML）

```
┌─────────────────────────────────────────────────────────────────┐
│                         LogManager                              │
│                        (Singleton)                              │
├─────────────────────────────────────────────────────────────────┤
│ - instance: LogManager*                                         │
│ - logger_registry: unordered_map<string, shared_ptr<logger>>   │
│ - registry_mutex: shared_mutex                                  │
│ - thread_pool: shared_ptr<spdlog::thread_pool>                 │
├─────────────────────────────────────────────────────────────────┤
│ + get_instance(): LogManager&                                   │
│ + init_async(queue_size: size_t, thread_count: size_t): void   │
│ + get_or_create(name: string, config: LogConfig): LuaLogger    │
│ + remove_logger(name: string): void                             │
│ + shutdown(): void                                              │
└─────────────────────────────────────────────────────────────────┘
                            │
                            │ manages
                            ▼
┌─────────────────────────────────────────────────────────────────┐
│                         LuaLogger                               │
├─────────────────────────────────────────────────────────────────┤
│ - logger_: shared_ptr<spdlog::logger>                          │
│ - name_: string                                                 │
├─────────────────────────────────────────────────────────────────┤
│ + LuaLogger(logger: shared_ptr<spdlog::logger>)                │
│ + trace(msg: string): void                                      │
│ + debug(msg: string): void                                      │
│ + info(msg: string): void                                       │
│ + warn(msg: string): void                                       │
│ + error(msg: string): void                                      │
│ + critical(msg: string): void                                   │
│ + set_level(level: string): void                                │
│ + flush(): void                                                 │
│ + __close(): void  // Lua 5.4 元方法                           │
└─────────────────────────────────────────────────────────────────┘
                            │
                            │ wraps
                            ▼
┌─────────────────────────────────────────────────────────────────┐
│                    spdlog::logger                               │
│                   (第三方库类)                                   │
├─────────────────────────────────────────────────────────────────┤
│ - sinks_: vector<shared_ptr<spdlog::sinks::sink>>             │
│ - level_: level::level_enum                                     │
├─────────────────────────────────────────────────────────────────┤
│ + log(level, msg): void                                         │
│ + flush(): void                                                 │
│ + set_level(level): void                                        │
└─────────────────────────────────────────────────────────────────┘
                            │
                            │ contains
                            ▼
┌─────────────────────────────────────────────────────────────────┐
│                    spdlog::sinks::sink                          │
│                      (抽象基类)                                  │
├─────────────────────────────────────────────────────────────────┤
│ + log(msg: log_msg): void                                       │
│ + flush(): void                                                 │
│ + set_level(level): void                                        │
└─────────────────────────────────────────────────────────────────┘
                            △
                            │ implements
        ┌───────────────────┼───────────────────┐
        │                   │                   │
┌───────────────┐  ┌────────────────┐  ┌───────────────┐
│ stdout_sink   │  │ rotating_file  │  │  daily_file   │
│               │  │     _sink      │  │     _sink     │
└───────────────┘  └────────────────┘  └───────────────┘

┌─────────────────────────────────────────────────────────────────┐
│                         LogConfig                               │
│                       (配置结构体)                               │
├─────────────────────────────────────────────────────────────────┤
│ + name: string                                                  │
│ + async: bool                                                   │
│ + pattern: string                                               │
│ + level: string                                                 │
│ + sinks: vector<SinkConfig>                                     │
└─────────────────────────────────────────────────────────────────┘
                            │
                            │ contains
                            ▼
┌─────────────────────────────────────────────────────────────────┐
│                        SinkConfig                               │
│                       (配置结构体)                               │
├─────────────────────────────────────────────────────────────────┤
│ + type: string  // "console", "rotating_file", "daily_file"    │
│ + path: string  // 文件路径（文件类型 Sink）                     │
│ + level: string // Sink 级别过滤                                │
│ + max_size: string  // 滚动文件大小                             │
│ + max_files: int    // 滚动文件数量                             │
└─────────────────────────────────────────────────────────────────┘
```

### 3.5 组件交互图

```
┌──────────────┐     ┌──────────────┐     ┌──────────────┐
│  Lua VM 1    │     │  Lua VM 2    │     │  Lua VM 3    │
└──────┬───────┘     └──────┬───────┘     └──────┬───────┘
       │                    │                    │
       │ require("lua_logger")                  │
       ▼                    ▼                    ▼
┌────────────────────────────────────────────────────────┐
│              Sol2 Binding Layer                        │
│  (将 C++ 类和方法绑定到 Lua 环境)                       │
└────────────────────┬───────────────────────────────────┘
                     │
                     ▼
┌─────────────────────────────────────────────────────────┐
│                  LogManager (Singleton)                 │
│  ┌───────────────────────────────────────────────────┐ │
│  │  Logger Registry (thread-safe)                    │ │
│  │  ┌─────────────┬─────────────┬─────────────┐     │ │
│  │  │ "vm1.app"   │ "vm2.app"   │ "global"    │     │ │
│  │  │   Logger    │   Logger    │   Logger    │     │ │
│  │  └─────────────┴─────────────┴─────────────┘     │ │
│  └───────────────────────────────────────────────────┘ │
│                                                         │
│  ┌───────────────────────────────────────────────────┐ │
│  │         Thread Pool (异步模式)                     │ │
│  │  ┌──────────────────────────────────────────┐    │ │
│  │  │  Lock-free Circular Queue (环形队列)     │    │ │
│  │  │  [msg1][msg2][msg3]...[msgN]             │    │ │
│  │  └──────────────────────────────────────────┘    │ │
│  │         │                                          │ │
│  │         ▼                                          │ │
│  │  ┌──────────────┐  ┌──────────────┐              │ │
│  │  │ Worker Thread│  │ Worker Thread│              │ │
│  │  │      1       │  │      2       │              │ │
│  │  └──────────────┘  └──────────────┘              │ │
│  └───────────────────────────────────────────────────┘ │
└─────────────────────────────────────────────────────────┘
                     │
                     ▼
┌─────────────────────────────────────────────────────────┐
│              spdlog::logger instances                   │
│  ┌─────────────┐  ┌─────────────┐  ┌─────────────┐    │
│  │  Logger 1   │  │  Logger 2   │  │  Logger 3   │    │
│  │  ┌────────┐ │  │  ┌────────┐ │  │  ┌────────┐ │    │
│  │  │ Sink 1 │ │  │  │ Sink 1 │ │  │  │ Sink 1 │ │    │
│  │  │ Sink 2 │ │  │  │ Sink 2 │ │  │  │ Sink 2 │ │    │
│  │  └────────┘ │  │  └────────┘ │  │  └────────┘ │    │
│  └─────────────┘  └─────────────┘  └─────────────┘    │
└─────────────────────────────────────────────────────────┘
                     │
                     ▼
┌─────────────────────────────────────────────────────────┐
│                  Output Targets                         │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐             │
│  │ Console  │  │ app.log  │  │error.log │             │
│  └──────────┘  └──────────┘  └──────────┘             │
└─────────────────────────────────────────────────────────┘
```

## 4. 功能特性实现

### 4.1 同步与异步模式
- 通过全局 `LogManager` 初始化线程池。
- 创建 Logger 时，根据 `is_async` 参数选择 `spdlog::async_factory` 或默认工厂。

#### 4.1.1 异步模式的高性能实现
- **无锁环形队列（Lock-free Circular Queue）**:
  - spdlog 内部使用无锁环形队列（基于 `std::atomic` 实现）
  - 生产者（Lua 日志调用）和消费者（后台线程）无锁并发，避免互斥锁开销
  - 队列大小必须是 2 的幂次方（如 8192, 16384, 32768），利用位运算优化索引计算
- **批量写入优化**:
  - 后台线程批量从队列取出多条日志消息，减少 I/O 系统调用次数
  - 默认批量大小可配置（通常 128-256 条消息/批次）
- **内存池技术**:
  - 预分配消息对象池，避免频繁的内存分配/释放
  - 消息对象在队列中循环复用
- **零拷贝传递**:
  - 日志消息通过移动语义（`std::move`）传递，避免字符串拷贝
  - 格式化后的消息直接在队列槽位中构造

#### 4.1.2 同步与异步模式流程图

**同步模式流程**:
```
┌─────────────┐
│ Lua 调用    │
│ log:info()  │
└──────┬──────┘
       │
       ▼
┌─────────────────────┐
│ LuaLogger::info()   │
│ (C++ 绑定层)        │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ spdlog::logger::log │
│ (格式化消息)        │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ 遍历所有 Sink       │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ Sink::log()         │
│ (写入文件/控制台)   │  ← 阻塞 I/O，直到写入完成
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ 返回 Lua            │
└─────────────────────┘
```

**异步模式流程**:
```
┌─────────────┐
│ Lua 调用    │
│ log:info()  │
└──────┬──────┘
       │
       ▼
┌─────────────────────┐
│ LuaLogger::info()   │
│ (C++ 绑定层)        │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ spdlog::logger::log │
│ (格式化消息)        │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────────────────┐
│ 写入环形队列 (无锁操作)          │
│ [msg1][msg2][msg3]...[msgN]     │
└──────┬──────────────────────────┘
       │
       ▼
┌─────────────────────┐
│ 立即返回 Lua        │  ← 非阻塞，延迟 <1μs
└─────────────────────┘

       ║ (异步处理)
       ║
       ▼
┌─────────────────────┐
│ Worker Thread       │
│ (后台线程)          │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ 批量取出消息        │
│ (128-256 条/批)     │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ 遍历所有 Sink       │
└──────┬──────────────┘
       │
       ▼
┌─────────────────────┐
│ Sink::log()         │
│ (批量写入文件)      │
└─────────────────────┘
```

### 4.2 日志级别与格式
- 支持 `TRACE`, `DEBUG`, `INFO`, `WARN`, `ERROR`, `CRITICAL`。
- `set_pattern(string)`：直接透传 spdlog 的格式化占位符。

#### 4.2.1 日志级别枚举（LogLevel）

```cpp
enum class LogLevel {
    TRACE    = 0,  // 最详细的调试信息
    DEBUG    = 1,  // 调试信息
    INFO     = 2,  // 一般信息（默认级别）
    WARN     = 3,  // 警告信息
    ERROR    = 4,  // 错误信息
    CRITICAL = 5,  // 严重错误
    OFF      = 6   // 关闭日志
};
```

**Lua 侧使用**:
```lua
-- 设置 Logger 级别
log:set_level("debug")   -- 字符串形式（推荐）
log:set_level(mylog.Level.DEBUG)  -- 枚举形式

-- 或在创建时指定
local log = mylog.create({
    name = "app",
    level = "info",  -- 只记录 INFO 及以上级别
    sinks = {...}
})
```

**级别过滤规则**:
- Logger 级别：全局过滤，低于该级别的日志调用直接忽略
- Sink 级别：局部过滤，每个 Sink 可独立设置级别
- 最终输出：`Logger级别 <= 日志级别 AND Sink级别 <= 日志级别`

**示例**:
```lua
local log = mylog.create({
    name = "multi_level",
    level = "debug",  -- Logger 级别：DEBUG
    sinks = {
        {type = "console", level = "info"},   -- 控制台只显示 INFO+
        {type = "file", path = "all.log", level = "debug"},  -- 文件记录 DEBUG+
        {type = "file", path = "error.log", level = "error"} -- 错误文件只记录 ERROR+
    }
})

log:debug("Debug message")    -- 输出到: all.log
log:info("Info message")      -- 输出到: console, all.log
log:error("Error message")    -- 输出到: console, all.log, error.log
```

### 4.3 资源管理 (Lua 5.4 特性)
- 绑定 `__close` 元方法到 `LuaLogger::flush()` 和资源清理，支持 `local log <close> = ...` 语法。

### 4.4 多 Sink 支持
- 支持同时输出到多个目标（控制台 + 文件，或多个文件）
- 配置示例：`sinks = { {type="console"}, {type="rotating_file", path="app.log"} }`
- **每个 Logger 独立配置 Sink**: 不同 Logger 可输出到不同文件，实现日志分类

#### 4.4.1 Sink 类型枚举（SinkType）

```cpp
enum class SinkType {
    STDOUT,           // 标准输出（控制台）
    STDERR,           // 标准错误输出
    CONSOLE,          // 彩色控制台输出（自动检测终端支持）
    BASIC_FILE,       // 基础文件输出（单文件，无滚动）
    ROTATING_FILE,    // 按大小滚动的文件
    DAILY_FILE,       // 按日期滚动的文件（每日新文件）
    HOURLY_FILE,      // 按小时滚动的文件
    NULL_SINK         // 空 Sink（用于性能测试或禁用输出）
};
```

**各 Sink 类型详细说明**:

| Sink 类型 | 说明 | 配置参数 | 使用场景 |
|-----------|------|----------|----------|
| **stdout** | 标准输出 | `level` (可选) | 开发调试，输出到控制台 |
| **stderr** | 标准错误输出 | `level` (可选) | 错误信息单独输出 |
| **console** | 彩色控制台 | `level` (可选) | 开发环境，彩色日志便于阅读 |
| **basic_file** | 基础文件 | `path`, `level` (可选) | 简单日志记录，无滚动需求 |
| **rotating_file** | 滚动文件（按大小） | `path`, `max_size`, `max_files`, `level` (可选) | 生产环境，控制单文件大小 |
| **daily_file** | 每日滚动文件 | `path`, `hour`, `minute`, `level` (可选) | 按日期归档日志 |
| **hourly_file** | 每小时滚动文件 | `path`, `level` (可选) | 高频日志，按小时归档 |
| **null_sink** | 空 Sink | 无 | 性能测试或临时禁用 |

**Lua 侧配置示例**:

```lua
local log = mylog.create({
    name = "comprehensive",
    sinks = {
        -- 1. 彩色控制台输出（开发环境）
        {
            type = "console",
            level = "debug"
        },
        
        -- 2. 按大小滚动的文件（最常用）
        {
            type = "rotating_file",
            path = "logs/app.log",
            max_size = "10MB",      -- 单文件最大 10MB
            max_files = 5,          -- 保留 5 个文件（app.log, app.1.log, ..., app.4.log）
            level = "info"
        },
        
        -- 3. 每日滚动文件（按日期归档）
        {
            type = "daily_file",
            path = "logs/daily.log",
            hour = 0,               -- 每天 0 点滚动
            minute = 0,
            level = "info"
        },
        
        -- 4. 错误日志单独输出到 stderr
        {
            type = "stderr",
            level = "error"
        },
        
        -- 5. 基础文件（简单场景）
        {
            type = "basic_file",
            path = "logs/simple.log"
        }
    }
})
```

**Sink 配置参数详解**:

```lua
-- rotating_file 完整配置
{
    type = "rotating_file",
    path = "logs/app.log",        -- 必需：文件路径
    max_size = "10MB",            -- 必需：单文件最大大小（支持 KB/MB/GB）
    max_files = 5,                -- 必需：保留文件数量
    level = "info"                -- 可选：Sink 级别过滤（默认继承 Logger 级别）
}

-- daily_file 完整配置
{
    type = "daily_file",
    path = "logs/daily.log",      -- 必需：文件路径（自动添加日期后缀）
    hour = 0,                     -- 可选：滚动时刻-小时（默认 0）
    minute = 0,                   -- 可选：滚动时刻-分钟（默认 0）
    level = "debug"               -- 可选：Sink 级别过滤
}

-- console/stdout/stderr 配置
{
    type = "console",             -- 或 "stdout", "stderr"
    level = "warn"                -- 可选：Sink 级别过滤
}

-- basic_file 配置
{
    type = "basic_file",
    path = "logs/simple.log",     -- 必需：文件路径
    level = "trace"               -- 可选：Sink 级别过滤
}
```

**文件命名规则**:

- **rotating_file** (按大小滚动): 
  - 当前文件: `app.log`
  - 滚动后: `app.1.log`, `app.2.log`, ..., `app.N.log`
  - 当 `app.log` 达到 `max_size` 时，自动重命名为 `app.1.log`，旧的 `app.1.log` 变成 `app.2.log`，以此类推
  - 超过 `max_files` 数量的旧文件会被自动删除
  
- **daily_file** (按日期滚动):
  - 格式: `daily_YYYY-MM-DD.log`
  - 示例: `daily_2026-05-05.log`, `daily_2026-05-06.log`
  - 每天在指定时刻（`hour:minute`）自动创建新文件
  - 旧文件保留，不会自动删除（需要外部归档脚本）

- **hourly_file** (按小时滚动):
  - 格式: `hourly_YYYY-MM-DD_HH.log`
  - 示例: `hourly_2026-05-05_14.log`, `hourly_2026-05-05_15.log`
  - 每小时自动创建新文件
  - 旧文件保留，不会自动删除（需要外部归档脚本）

**功能对比总结**:

| 功能需求 | 实现方式 | Sink 类型 | 说明 |
|---------|---------|----------|------|
| **1. 单文件大小限制，超出创建新文件并增加下标** | ✅ 已支持 | `rotating_file` | 通过 `max_size` 和 `max_files` 配置 |
| **2. 文件名按日期划分** | ✅ 已支持 | `daily_file`, `hourly_file` | 自动在文件名中添加日期/时间后缀 |
| **3. 日志文件自动归档** | ⚠️ 部分支持 | `rotating_file` (自动删除旧文件) | `daily_file` 需要外部归档脚本 |

### 4.4.2 日志文件归档策略

#### 自动归档（rotating_file）

`rotating_file` 类型自动管理文件数量，超出 `max_files` 的旧文件会被删除：

```lua
{
    type = "rotating_file",
    path = "logs/app.log",
    max_size = "50MB",
    max_files = 10  -- 只保留最新的 10 个文件（app.log + app.1.log ~ app.9.log）
}
```

**工作流程**:
1. `app.log` 达到 50MB
2. `app.log` → `app.1.log`，旧的 `app.1.log` → `app.2.log`，以此类推
3. 当文件数量超过 10 个时，最旧的 `app.9.log` 被删除

#### 手动归档（daily_file / hourly_file）

`daily_file` 和 `hourly_file` 不会自动删除旧文件，需要配合外部归档脚本：

**方案 1: 使用 cron 定期归档**

```bash
#!/bin/bash
# archive_logs.sh - 每周归档 7 天前的日志

LOG_DIR="/path/to/logs"
ARCHIVE_DIR="/path/to/archive"
DAYS_TO_KEEP=7

# 查找 7 天前的日志文件
find "$LOG_DIR" -name "daily_*.log" -mtime +$DAYS_TO_KEEP -exec mv {} "$ARCHIVE_DIR/" \;

# 压缩归档文件
cd "$ARCHIVE_DIR"
gzip *.log 2>/dev/null

# 删除 90 天前的归档文件
find "$ARCHIVE_DIR" -name "*.log.gz" -mtime +90 -delete
```

**方案 2: Lua 脚本定期清理**

```lua
-- cleanup_logs.lua
local lfs = require("lfs")
local os = require("os")

local function cleanup_old_logs(log_dir, days_to_keep)
    local cutoff_time = os.time() - (days_to_keep * 24 * 3600)
    
    for file in lfs.dir(log_dir) do
        if file:match("^daily_%d%d%d%d%-%d%d%-%d%d%.log$") then
            local filepath = log_dir .. "/" .. file
            local attr = lfs.attributes(filepath)
            
            if attr and attr.modification < cutoff_time then
                print("Archiving: " .. file)
                -- 移动到归档目录或压缩
                os.execute(string.format("gzip %s", filepath))
            end
        end
    end
end

-- 每天运行一次
cleanup_old_logs("logs", 7)
```

**方案 3: 集成到应用启动脚本**

```lua
-- main.lua
local mylog = require("lua_logger")

-- 启动时清理旧日志
local function archive_old_logs()
    local max_days = 30
    local log_dir = "logs"
    
    -- 调用系统命令归档
    os.execute(string.format(
        "find %s -name 'daily_*.log' -mtime +%d -exec gzip {} \\;",
        log_dir, max_days
    ))
end

-- 应用启动时执行
archive_old_logs()

-- 初始化日志系统
mylog.init_async(8192, 1)
local log = mylog.create({
    name = "app",
    sinks = {{type = "daily_file", path = "logs/daily.log"}}
})
```

#### 归档最佳实践

1. **rotating_file 场景**（推荐用于生产环境）:
   - 适合日志量大、需要自动管理的场景
   - 通过 `max_files` 控制磁盘占用
   - 无需额外归档脚本

2. **daily_file 场景**（推荐用于审计日志）:
   - 适合需要长期保留、按日期查询的场景
   - 配合 cron 或定时任务定期归档/压缩
   - 建议保留策略：7 天内原始文件，7-90 天压缩文件，90 天后删除

3. **混合策略**:
   ```lua
   local log = mylog.create({
       name = "hybrid",
       sinks = {
           -- 应用日志：按大小滚动，自动清理
           {type = "rotating_file", path = "logs/app.log", max_size = "50MB", max_files = 10},
           
           -- 审计日志：按日期归档，长期保留
           {type = "daily_file", path = "logs/audit.log"}
       }
   })
   ```

### 4.5 多类型日志与输出隔离
- **设计目标**: 在单个 Lua 脚本中支持多种日志类型，每种类型输出到不同文件
- **实现方式**: 创建多个 Logger 实例，每个实例配置不同的 Sink
- **典型场景**:
  - 应用日志（`app.log`）：记录业务逻辑
  - 错误日志（`error.log`）：仅记录 ERROR 及以上级别
  - 审计日志（`audit.log`）：记录敏感操作
  - 性能日志（`perf.log`）：记录性能指标
- **Sink 级别过滤**: 每个 Sink 可独立设置日志级别，实现细粒度控制

### 4.6 格式化策略
- 使用 spdlog 的格式化引擎（基于 fmt 库）
- Lua 侧通过 `string.format` 预处理后传递给 C++，避免跨语言格式化复杂度

#### 4.6.1 日志格式化占位符

spdlog 支持丰富的格式化占位符，用于自定义日志输出格式：

**时间相关**:
- `%Y` - 年份（4 位，如 2026）
- `%m` - 月份（01-12）
- `%d` - 日期（01-31）
- `%H` - 小时（00-23）
- `%M` - 分钟（00-59）
- `%S` - 秒（00-59）
- `%e` - 毫秒（000-999）
- `%f` - 微秒（000000-999999）
- `%T` - 时间（HH:MM:SS）
- `%F` - 日期（YYYY-MM-DD）

**日志内容相关**:
- `%v` - 日志消息内容
- `%l` - 日志级别（小写，如 info, error）
- `%L` - 日志级别（单字符，如 I, E）
- `%^` - 开始颜色（终端支持时）
- `%$` - 结束颜色
- `%n` - Logger 名称
- `%t` - 线程 ID
- `%P` - 进程 ID

**源码位置相关**:
- `%s` - 源文件名
- `%#` - 行号
- `%!` - 函数名
- `%@` - 源文件位置（文件名:行号）

**格式化示例**:

```lua
-- 1. 简洁格式（生产环境）
pattern = "[%Y-%m-%d %T] [%l] %v"
-- 输出: [2026-05-05 14:30:25] [info] User login successful

-- 2. 详细格式（开发环境）
pattern = "[%Y-%m-%d %T.%e] [%^%l%$] [%n] [%t] %v"
-- 输出: [2026-05-05 14:30:25.123] [info] [app] [12345] User login successful

-- 3. 彩色格式（终端）
pattern = "%^[%T] [%l] %v%$"
-- 输出: [14:30:25] [info] User login successful (info 为绿色)

-- 4. 带源码位置（调试）
pattern = "[%T] [%l] [%@] %v"
-- 输出: [14:30:25] [debug] [main.lua:42] Variable x = 10

-- 5. CSV 格式（性能日志）
pattern = "%Y-%m-%d %T,%l,%n,%v"
-- 输出: 2026-05-05 14:30:25,info,perf,api_call,/users,125ms

-- 6. JSON 格式（结构化日志）
pattern = '{"time":"%Y-%m-%dT%T.%eZ","level":"%l","logger":"%n","message":"%v"}'
-- 输出: {"time":"2026-05-05T14:30:25.123Z","level":"info","logger":"app","message":"User login"}
```

**Lua 侧使用**:

```lua
-- 创建时指定格式
local log = mylog.create({
    name = "app",
    pattern = "[%Y-%m-%d %T.%e] [%^%l%$] [%n] %v",
    sinks = {{type = "console"}}
})

-- 运行时修改格式
log:set_pattern("[%T] %v")

-- 不同 Sink 使用不同格式（需要在 C++ 层实现）
local log = mylog.create({
    name = "multi_format",
    sinks = {
        {type = "console", pattern = "%^[%T] [%l] %v%$"},  -- 彩色简洁格式
        {type = "file", path = "app.log", pattern = "[%Y-%m-%d %T.%e] [%l] [%n] %v"}  -- 详细格式
    }
})
```

**颜色支持**:

当使用 `console` 类型 Sink 时，`%^` 和 `%$` 会根据日志级别自动着色：

- **TRACE**: 白色
- **DEBUG**: 青色
- **INFO**: 绿色
- **WARN**: 黄色
- **ERROR**: 红色
- **CRITICAL**: 红色加粗

**性能提示**:
- 格式化在后台线程执行（异步模式），不影响业务性能
- 避免过于复杂的格式（如嵌套 JSON），影响可读性
- 生产环境建议关闭颜色（`%^%$`），减少终端解析开销

## 5. 错误处理与边界情况

### 5.1 异常传播机制
- C++ 异常通过 sol2 自动转换为 Lua error
- 文件打开失败、权限错误等抛出 `std::runtime_error`，Lua 侧可用 `pcall` 捕获

### 5.2 异步模式队列溢出策略
- 默认行为：阻塞等待（`spdlog::async_overflow_policy::block`）
- 可配置为丢弃策略（`overrun_oldest`），并通过回调通知
- 队列大小建议：8192 (默认) 到 65536 (高负载)

#### 5.2.1 队列溢出策略枚举（OverflowPolicy）

```cpp
enum class OverflowPolicy {
    BLOCK,           // 阻塞等待（默认）：队列满时，生产者阻塞直到有空位
    OVERRUN_OLDEST   // 丢弃最旧消息：队列满时，丢弃最旧的消息，写入新消息
};
```

**策略对比**:

| 策略 | 行为 | 优点 | 缺点 | 适用场景 |
|------|------|------|------|----------|
| **BLOCK** | 队列满时阻塞 | 不丢日志，数据完整 | 可能阻塞业务线程 | 日志完整性要求高的场景（审计、金融） |
| **OVERRUN_OLDEST** | 丢弃最旧消息 | 不阻塞业务线程 | 可能丢失日志 | 性能优先场景（游戏、实时系统） |

**Lua 侧配置**:

```lua
-- 配置阻塞策略（默认）
mylog.init_async({
    queue_size = 8192,
    thread_count = 1,
    overflow_policy = "block"  -- 或 mylog.OverflowPolicy.BLOCK
})

-- 配置丢弃策略
mylog.init_async({
    queue_size = 32768,
    thread_count = 2,
    overflow_policy = "overrun_oldest"  -- 或 mylog.OverflowPolicy.OVERRUN_OLDEST
})
```

**溢出监控**:

```lua
-- 注册溢出回调（可选）
mylog.set_overflow_callback(function(dropped_count)
    print(string.format("Warning: %d log messages dropped due to queue overflow", dropped_count))
end)
```

### 5.3 资源清理保证
- `__close` 元方法确保 flush，但 GC 延迟可能导致日志延迟写入
- 提供显式 `flush()` 和 `shutdown()` 接口用于关键路径
- 程序退出时，LogManager 析构函数强制 flush 所有 Logger

## 6. 性能目标与基准

### 6.1 目标指标
- **异步模式吞吐量**: >1,000,000 msg/s (单线程生产者，简单消息)
- **同步模式延迟**: <1μs (控制台输出)
- **内存占用**: 队列大小 8192 时约 1-2MB
- **多虚拟机场景**: 10 个并发 Lua 虚拟机，每个 10,000 msg/s，总吞吐量 >100,000 msg/s

### 6.2 对比基准
- 与纯 Lua 日志库（如 lua-log）对比，预期性能提升 10-50 倍
- 与直接使用 spdlog C++ 接口对比，绑定开销 <5%

### 6.3 多线程性能考量
- **锁竞争**: LogManager 注册表使用读写锁，读操作（查找 Logger）无竞争
- **异步队列**: 多个虚拟机共享线程池，队列大小需根据总负载调整（建议 32768+）
- **Sink 竞争**: 多个 Logger 写入同一文件时，spdlog 内部使用互斥锁保护

### 6.4 环形队列性能优势
- **无锁设计**: 生产者和消费者无需互斥锁，CPU 缓存友好
- **延迟降低**: 日志调用立即返回（仅写入队列），实际 I/O 由后台线程处理
- **吞吐提升**: 批量写入减少系统调用，相比同步模式提升 10-100 倍
- **内存效率**: 固定大小队列，内存占用可预测且可控
- **队列大小选择**:
  - 8192: 适合单虚拟机低负载场景（<100K msg/s）
  - 16384: 适合单虚拟机中等负载（100K-500K msg/s）
  - 32768: 适合多虚拟机或高负载场景（>500K msg/s）
  - 65536+: 极端高负载或突发流量场景

## 7. 开发路线图 (Phase)

### 第一阶段：基础设施 (Infrastructure)
- 配置 CMake 环境，集成第三方库 (spdlog, sol2, lua)。
- 配置 vcpkg 或 submodule 依赖管理
- 实现 `LogManager` 的全局初始化逻辑。
- 搭建 CI/CD 流程（GitHub Actions：Linux/Windows/macOS 编译测试）

### 第二阶段：核心封装 (Core Implementation)
- 实现 `LuaLogger` 类及其对 spdlog 的基础封装。
- 开发 Sink 工厂，支持控制台和滚动文件输出。
- 实现错误处理机制（异常转换）

### 第三阶段：Sol2 绑定 (Binding)
- 注册 `LuaLogger` 到 Lua。
- 注册日志级别枚举。
- 实现 Lua 5.4 `<close>` 适配。
- 绑定配置接口（LogConfig 的 Table 映射）

### 第四阶段：优化与测试 (Optimization & Testing)
- 性能压力测试（异步模式下的吞吐量）。
- 内存泄漏检查（Valgrind/AddressSanitizer + GC 配合测试）。
- 编写 Lua 示例代码和集成测试（busted）
- 编写 C++ 单元测试（Catch2）

### 开发流程图

```
┌─────────────────────────────────────────────────────────────┐
│                    Phase 1: 基础设施                         │
│  ┌────────────┐   ┌────────────┐   ┌────────────┐          │
│  │ CMake 配置 │──▶│ 依赖集成   │──▶│ CI/CD 搭建 │          │
│  └────────────┘   └────────────┘   └────────────┘          │
└────────────────────────┬────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────┐
│                    Phase 2: 核心封装                         │
│  ┌────────────┐   ┌────────────┐   ┌────────────┐          │
│  │ LogManager │──▶│ LuaLogger  │──▶│ Sink 工厂  │          │
│  │   实现     │   │   封装     │   │   实现     │          │
│  └────────────┘   └────────────┘   └────────────┘          │
│                                          │                   │
│                                          ▼                   │
│                                   ┌────────────┐            │
│                                   │ 错误处理   │            │
│                                   └────────────┘            │
└────────────────────────┬────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────┐
│                    Phase 3: Sol2 绑定                        │
│  ┌────────────┐   ┌────────────┐   ┌────────────┐          │
│  │ 类型绑定   │──▶│ 枚举绑定   │──▶│ <close>    │          │
│  │            │   │            │   │  元方法    │          │
│  └────────────┘   └────────────┘   └────────────┘          │
│                                          │                   │
│                                          ▼                   │
│                                   ┌────────────┐            │
│                                   │ Config 映射│            │
│                                   └────────────┘            │
└────────────────────────┬────────────────────────────────────┘
                         │
                         ▼
┌─────────────────────────────────────────────────────────────┐
│                 Phase 4: 优化与测试                          │
│  ┌────────────┐   ┌────────────┐   ┌────────────┐          │
│  │ 性能测试   │   │ 内存检查   │   │ 单元测试   │          │
│  │ Benchmark  │   │ Valgrind   │   │ Catch2     │          │
│  └────────────┘   └────────────┘   └────────────┘          │
│         │                                  │                 │
│         ▼                                  ▼                 │
│  ┌────────────┐                    ┌────────────┐          │
│  │ 集成测试   │                    │ 示例代码   │          │
│  │ busted     │                    │            │          │
│  └────────────┘                    └────────────┘          │
└─────────────────────────────────────────────────────────────┘
                         │
                         ▼
                  ┌────────────┐
                  │  发布 v1.0 │
                  └────────────┘
```

## 8. 构建与分发

### 8.0 配置文件支持

#### 8.0.1 设计原则

**配置读取在 C++ 层完成**，原因如下：
- **性能更优**：避免 Lua/C++ 边界的频繁跨越
- **类型安全**：C++ 编译期类型检查，减少运行时错误
- **依赖更少**：不需要 Lua 侧的 JSON/YAML 解析库
- **验证更严格**：C++ 层可以进行更完善的配置验证
- **错误处理更好**：C++ 异常机制比 Lua 更健壮

#### 8.0.2 C++ 配置读取实现

**依赖库选择**:
- **JSON**: [nlohmann/json](https://github.com/nlohmann/json) (header-only, C++11+)
- **YAML**: [yaml-cpp](https://github.com/jbeder/yaml-cpp) (可选)
- **TOML**: [toml++](https://github.com/marzer/tomlplusplus) (可选, header-only, C++17+)

**C++ 类设计**:

```cpp
// config.hpp
#include <nlohmann/json.hpp>
#include <string>
#include <vector>
#include <optional>

namespace lua_logger {

// Sink 配置
struct SinkConfig {
    std::string type;                    // "console", "rotating_file", etc.
    std::optional<std::string> path;     // 文件路径
    std::optional<std::string> level;    // Sink 级别
    std::optional<std::string> max_size; // "10MB", "50MB"
    std::optional<int> max_files;        // 文件数量
    std::optional<int> hour;             // daily_file 滚动时刻
    std::optional<int> minute;
    std::optional<std::string> pattern;  // Sink 独立格式
};

// Logger 配置
struct LoggerConfig {
    std::string name;                    // Logger 名称
    std::string level = "info";          // 日志级别
    std::string pattern;                 // 格式化模板
    bool async = true;                   // 是否异步
    std::vector<SinkConfig> sinks;       // Sink 列表
};

// 异步配置
struct AsyncConfig {
    bool enabled = true;
    size_t queue_size = 8192;
    size_t thread_count = 1;
    std::string overflow_policy = "block";
};

// 归档配置
struct ArchiveConfig {
    bool enabled = false;
    int retention_days = 30;
    bool compress = true;
    std::string archive_dir = "logs/archive";
};

// 全局配置
struct GlobalConfig {
    AsyncConfig async;
    std::vector<LoggerConfig> loggers;
    ArchiveConfig archive;
};

// 配置加载器
class ConfigLoader {
public:
    // 从文件加载配置
    static GlobalConfig load_from_file(const std::string& filepath);
    
    // 从 JSON 字符串加载
    static GlobalConfig load_from_json_string(const std::string& json_str);
    
    // 验证配置
    static std::vector<std::string> validate(const GlobalConfig& config);
    
private:
    static void parse_sink_config(const nlohmann::json& j, SinkConfig& sink);
    static void parse_logger_config(const nlohmann::json& j, LoggerConfig& logger);
    static size_t parse_size_string(const std::string& size_str); // "10MB" -> bytes
};

} // namespace lua_logger
```

**C++ 实现示例**:

```cpp
// config.cpp
#include "config.hpp"
#include <fstream>
#include <regex>
#include <stdexcept>

namespace lua_logger {

GlobalConfig ConfigLoader::load_from_file(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open config file: " + filepath);
    }
    
    nlohmann::json j;
    try {
        file >> j;
    } catch (const nlohmann::json::exception& e) {
        throw std::runtime_error("JSON parse error: " + std::string(e.what()));
    }
    
    GlobalConfig config;
    
    // 解析异步配置
    if (j.contains("async")) {
        config.async.enabled = j["async"].value("enabled", true);
        config.async.queue_size = j["async"].value("queue_size", 8192);
        config.async.thread_count = j["async"].value("thread_count", 1);
        config.async.overflow_policy = j["async"].value("overflow_policy", "block");
    }
    
    // 解析 Logger 配置
    if (j.contains("loggers")) {
        for (const auto& logger_json : j["loggers"]) {
            LoggerConfig logger;
            parse_logger_config(logger_json, logger);
            config.loggers.push_back(logger);
        }
    }
    
    // 解析归档配置
    if (j.contains("archive")) {
        config.archive.enabled = j["archive"].value("enabled", false);
        config.archive.retention_days = j["archive"].value("retention_days", 30);
        config.archive.compress = j["archive"].value("compress", true);
        config.archive.archive_dir = j["archive"].value("archive_dir", "logs/archive");
    }
    
    // 验证配置
    auto errors = validate(config);
    if (!errors.empty()) {
        std::string error_msg = "Config validation failed:\n";
        for (const auto& err : errors) {
            error_msg += "  - " + err + "\n";
        }
        throw std::runtime_error(error_msg);
    }
    
    return config;
}

void ConfigLoader::parse_logger_config(const nlohmann::json& j, LoggerConfig& logger) {
    logger.name = j.at("name").get<std::string>();
    logger.level = j.value("level", "info");
    logger.pattern = j.value("pattern", "[%Y-%m-%d %T.%e] [%l] %v");
    logger.async = j.value("async", true);
    
    if (j.contains("sinks")) {
        for (const auto& sink_json : j["sinks"]) {
            SinkConfig sink;
            parse_sink_config(sink_json, sink);
            logger.sinks.push_back(sink);
        }
    }
}

void ConfigLoader::parse_sink_config(const nlohmann::json& j, SinkConfig& sink) {
    sink.type = j.at("type").get<std::string>();
    
    if (j.contains("path")) sink.path = j["path"].get<std::string>();
    if (j.contains("level")) sink.level = j["level"].get<std::string>();
    if (j.contains("max_size")) sink.max_size = j["max_size"].get<std::string>();
    if (j.contains("max_files")) sink.max_files = j["max_files"].get<int>();
    if (j.contains("hour")) sink.hour = j["hour"].get<int>();
    if (j.contains("minute")) sink.minute = j["minute"].get<int>();
    if (j.contains("pattern")) sink.pattern = j["pattern"].get<std::string>();
}

std::vector<std::string> ConfigLoader::validate(const GlobalConfig& config) {
    std::vector<std::string> errors;
    
    // 验证队列大小是 2 的幂
    if ((config.async.queue_size & (config.async.queue_size - 1)) != 0) {
        errors.push_back("queue_size must be a power of 2");
    }
    
    // 验证线程数
    if (config.async.thread_count == 0 || config.async.thread_count > 16) {
        errors.push_back("thread_count must be between 1 and 16");
    }
    
    // 验证 Logger 配置
    for (const auto& logger : config.loggers) {
        if (logger.name.empty()) {
            errors.push_back("Logger name cannot be empty");
        }
        
        if (logger.sinks.empty()) {
            errors.push_back("Logger '" + logger.name + "' must have at least one sink");
        }
        
        // 验证 Sink 配置
        for (const auto& sink : logger.sinks) {
            if (sink.type == "rotating_file" || sink.type == "daily_file" || 
                sink.type == "basic_file") {
                if (!sink.path.has_value()) {
                    errors.push_back("Sink type '" + sink.type + "' requires 'path'");
                }
            }
            
            if (sink.type == "rotating_file") {
                if (!sink.max_size.has_value()) {
                    errors.push_back("rotating_file sink requires 'max_size'");
                }
                if (!sink.max_files.has_value()) {
                    errors.push_back("rotating_file sink requires 'max_files'");
                }
            }
        }
    }
    
    return errors;
}

size_t ConfigLoader::parse_size_string(const std::string& size_str) {
    std::regex size_regex(R"((\d+)\s*(KB|MB|GB))", std::regex::icase);
    std::smatch match;
    
    if (!std::regex_match(size_str, match, size_regex)) {
        throw std::invalid_argument("Invalid size format: " + size_str);
    }
    
    size_t value = std::stoull(match[1].str());
    std::string unit = match[2].str();
    
    // 转换为小写
    std::transform(unit.begin(), unit.end(), unit.begin(), ::tolower);
    
    if (unit == "kb") return value * 1024;
    if (unit == "mb") return value * 1024 * 1024;
    if (unit == "gb") return value * 1024 * 1024 * 1024;
    
    throw std::invalid_argument("Unknown size unit: " + unit);
}

} // namespace lua_logger
```
#### 8.0.3 Sol2 绑定配置加载接口

**将 C++ 配置加载功能绑定到 Lua**:

```cpp
// lua_bindings.cpp
void bind_config_loader(sol::state& lua) {
    // 绑定配置加载函数
    lua.set_function("load_config", [](const std::string& filepath) {
        try {
            auto config = ConfigLoader::load_from_file(filepath);
            
            // 初始化异步环境
            if (config.async.enabled) {
                LogManager::get_instance().init_async(
                    config.async.queue_size,
                    config.async.thread_count,
                    config.async.overflow_policy
                );
            }
            
            // 创建所有配置的 Logger
            for (const auto& logger_config : config.loggers) {
                auto logger = LogManager::get_instance().create_logger(logger_config);
                // Logger 会自动注册到 LogManager
            }
            
            return true;
        } catch (const std::exception& e) {
            throw std::runtime_error("Failed to load config: " + std::string(e.what()));
        }
    });
    
    // 绑定配置验证函数
    lua.set_function("validate_config", [](const std::string& filepath) -> sol::object {
        try {
            auto config = ConfigLoader::load_from_file(filepath);
            auto errors = ConfigLoader::validate(config);
            
            if (errors.empty()) {
                return sol::make_object(lua, true);
            } else {
                return sol::make_object(lua, errors);
            }
        } catch (const std::exception& e) {
            return sol::make_object(lua, std::vector<std::string>{e.what()});
        }
    });
}
```

#### 8.0.4 Lua 侧使用（简化版）

**配置文件在 C++ 层读取和解析，Lua 侧只需调用简单接口**:

```lua
local mylog = require("lua_logger")

-- 方式 1: 从配置文件加载（推荐）
-- C++ 层自动完成：读取文件 -> 解析 JSON -> 验证配置 -> 初始化异步环境 -> 创建所有 Logger
mylog.load_config("config/logging.json")

-- 获取已配置的 Logger（已在 C++ 层创建好）
local app_log = mylog.get_logger("app")
local error_log = mylog.get_logger("error")
local audit_log = mylog.get_logger("audit")

-- 直接使用
app_log:info("Application started")
error_log:error("Database connection failed")
audit_log:warn("Sensitive operation performed")
```

**配置验证**:

```lua
-- 加载前验证配置（可选）
local result = mylog.validate_config("config/logging.json")

if result == true then
    print("Config is valid")
    mylog.load_config("config/logging.json")
else
    -- result 是错误列表
    print("Config validation failed:")
    for _, err in ipairs(result) do
        print("  - " .. err)
    end
    os.exit(1)
end
```

**环境变量覆盖（C++ 层实现）**:

```cpp
// config.cpp - 在 load_from_file 中添加环境变量支持
GlobalConfig ConfigLoader::load_from_file(const std::string& filepath) {
    // ... 读取 JSON ...
    
    // 环境变量覆盖
    if (const char* env_queue_size = std::getenv("LUA_LOG_QUEUE_SIZE")) {
        config.async.queue_size = std::stoull(env_queue_size);
    }
    
    if (const char* env_level = std::getenv("LUA_LOG_LEVEL")) {
        for (auto& logger : config.loggers) {
            logger.level = env_level;
        }
    }
    
    if (const char* env_log_dir = std::getenv("LUA_LOG_DIR")) {
        for (auto& logger : config.loggers) {
            for (auto& sink : logger.sinks) {
                if (sink.path.has_value()) {
                    // 替换路径前缀
                    sink.path = std::string(env_log_dir) + "/" + 
                                std::filesystem::path(sink.path.value()).filename().string();
                }
            }
        }
    }
    
    return config;
}
```

```lua
-- Lua 侧无需关心环境变量，C++ 层自动处理
mylog.load_config("config/logging.json")
```

#### 8.0.5 配置文件格式（JSON 推荐）

**完整配置示例**:

```json
{
  "async": {
    "enabled": true,
    "queue_size": 32768,
    "thread_count": 2,
    "overflow_policy": "block"
  },
  "loggers": [
    {
      "name": "app",
      "level": "info",
      "pattern": "[%Y-%m-%d %T.%e] [%^%l%$] [%n] %v",
      "sinks": [
        {
          "type": "rotating_file",
          "path": "logs/app.log",
          "max_size": "50MB",
          "max_files": 10,
          "level": "debug"
        },
        {
          "type": "console",
          "level": "info"
        }
      ]
    },
    {
      "name": "error",
      "level": "error",
      "pattern": "[%Y-%m-%d %T] [%l] %v",
      "sinks": [
        {
          "type": "rotating_file",
          "path": "logs/error.log",
          "max_size": "10MB",
          "max_files": 5
        }
      ]
    },
    {
      "name": "audit",
      "level": "info",
      "async": false,
      "pattern": "[%Y-%m-%d %T] [%n] %v",
      "sinks": [
        {
          "type": "daily_file",
          "path": "logs/audit.log",
          "hour": 0,
          "minute": 0
        }
      ]
    }
  ],
  "archive": {
    "enabled": true,
    "retention_days": 30,
    "compress": true,
    "archive_dir": "logs/archive"
  }
}
```

#### 8.0.6 配置项详解

**全局配置**:

| 配置项 | 类型 | 默认值 | 说明 |
|--------|------|--------|------|
| `async.enabled` | boolean | true | 是否启用异步模式 |
| `async.queue_size` | number | 8192 | 队列大小（必须是 2 的幂） |
| `async.thread_count` | number | 1 | 后台线程数量 |
| `async.overflow_policy` | string | "block" | 队列溢出策略（block/overrun_oldest） |

**Logger 配置**:

| 配置项 | 类型 | 默认值 | 说明 |
|--------|------|--------|------|
| `name` | string | 必需 | Logger 名称（唯一标识） |
| `level` | string | "info" | Logger 日志级别 |
| `pattern` | string | 默认格式 | 日志格式化模板 |
| `async` | boolean | 继承全局 | 是否异步（可覆盖全局设置） |

**Sink 配置**:

| 配置项 | 类型 | 适用 Sink | 说明 |
|--------|------|-----------|------|
| `type` | string | 所有 | Sink 类型（必需） |
| `path` | string | 文件类 | 文件路径（必需） |
| `level` | string | 所有 | Sink 级别过滤（可选） |
| `max_size` | string | rotating_file | 单文件最大大小（如 "10MB"） |
| `max_files` | number | rotating_file | 保留文件数量 |
| `hour` | number | daily_file | 滚动时刻-小时（0-23） |
| `minute` | number | daily_file | 滚动时刻-分钟（0-59） |

**归档配置**:

| 配置项 | 类型 | 默认值 | 说明 |
|--------|------|--------|------|
| `archive.enabled` | boolean | false | 是否启用自动归档 |
| `archive.retention_days` | number | 30 | 保留天数 |
| `archive.compress` | boolean | true | 是否压缩归档文件 |
| `archive.archive_dir` | string | "logs/archive" | 归档目录 |

#### 8.0.4 配置文件优先级

配置加载优先级（从高到低）：

1. **代码中显式设置** - 运行时调用 API 设置的参数
2. **环境变量覆盖** - 通过环境变量覆盖配置文件
3. **本地配置文件** - `logging.local.json`（不提交到版本控制）
4. **默认配置文件** - `logging.json`（提交到版本控制）
5. **内置默认值** - 库的默认配置

**环境变量覆盖示例**:

```bash
# 覆盖队列大小
export LUA_LOG_QUEUE_SIZE=65536

# 覆盖日志级别
export LUA_LOG_LEVEL=debug

# 覆盖日志目录
export LUA_LOG_DIR=/var/log/myapp
```

```lua
-- 自动读取环境变量
mylog.load_config("config/logging.json", {
    use_env = true  -- 启用环境变量覆盖
})
```

#### 8.0.5 配置验证

库提供配置验证功能，在加载前检查配置合法性：

```lua
-- 验证配置文件
local ok, errors = mylog.validate_config("config/logging.json")
if not ok then
    for _, err in ipairs(errors) do
        print("Config error: " .. err)
    end
    os.exit(1)
end

-- 加载配置
mylog.load_config("config/logging.json")
```

**常见验证错误**:

- 队列大小不是 2 的幂
- 文件路径包含非法字符
- max_size 格式错误（应为 "10MB" 而非 "10M"）
- 日志级别拼写错误
- Sink 类型不支持
- 必需参数缺失

#### 8.0.6 配置文件最佳实践

1. **分环境配置**:
   ```
   config/
   ├── logging.json          # 默认配置
   ├── logging.dev.json      # 开发环境
   ├── logging.prod.json     # 生产环境
   └── logging.local.json    # 本地覆盖（不提交）
   ```

2. **使用环境变量选择配置**:
   ```lua
   local env = os.getenv("APP_ENV") or "dev"
   local config_file = string.format("config/logging.%s.json", env)
   mylog.load_config(config_file)
   ```

3. **敏感信息使用环境变量**:
   ```json
   {
     "loggers": [{
       "sinks": [{
         "type": "syslog",
         "host": "${SYSLOG_HOST}",
         "port": "${SYSLOG_PORT}"
       }]
     }]
   }
   ```

4. **配置文件模板化**:
   ```lua
   -- 使用模板引擎处理配置
   local template = require("template")
   local config_str = template.render("config/logging.json.tmpl", {
       log_dir = "/var/log/myapp",
       max_size = "100MB"
   })
   mylog.load_config_from_string(config_str, "json")
   ```

### 8.1 CMake 配置关键点
```cmake
cmake_minimum_required(VERSION 3.20)
project(lua_logger CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# 依赖查找
find_package(spdlog REQUIRED)
find_package(sol2 REQUIRED)
find_package(Lua 5.4 REQUIRED)

# 构建共享库
add_library(lua_logger SHARED src/lua_logger.cpp)
target_link_libraries(lua_logger PRIVATE spdlog::spdlog sol2::sol2 ${LUA_LIBRARIES})
```

### 8.2 跨平台支持
- **Windows**: 生成 `lua_logger.dll`，需要 MSVC 2019+ 或 Clang 14+
- **Linux**: 生成 `lua_logger.so`，需要 GCC 10+ 或 Clang 12+
- **macOS**: 生成 `lua_logger.dylib`，需要 Xcode 13+ (Apple Clang 13+)

### 8.3 分发形式
- 二进制包：预编译的 .so/.dll/.dylib + Lua 模块文件
- 源码包：完整源码 + CMakeLists.txt，用户自行编译
- LuaRocks 包：发布到 LuaRocks 仓库（可选）

## 9. 预期 API 示例 (Lua)

### 9.1 基础使用
```lua
local mylog = require("lua_logger")

-- 初始化异步环境（队列大小 8192，1 个后台线程）
mylog.init_async(8192, 1)

-- 创建 Logger（支持错误处理）
local ok, log = pcall(function()
    return mylog.create({
        name = "main",
        sinks = {
            {type = "console", level = "debug"},
            {type = "rotating_file", path = "logs/app.log", max_size = "10MB", max_files = 3}
        },
        async = true,
        pattern = "[%Y-%m-%d %T.%e] [%^%l%$] [%n] %v"
    })
end)

if not ok then
    print("Failed to create logger: " .. tostring(log))
    os.exit(1)
end

-- 使用 Lua 5.4 的 <close> 特性自动 flush
do
    local logger <close> = log
    logger:info("Service started successfully")
    logger:warn("Configuration file not found, using defaults")
    logger:error("Database connection failed: %s", "timeout")
end -- 自动调用 flush

-- 动态调整日志级别
log:set_level("trace")
log:trace("Detailed debug information")

-- 显式 flush（关键路径）
log:flush()
```

### 9.2 多类型日志输出（单脚本多 Logger）
```lua
local mylog = require("lua_logger")
mylog.init_async(32768, 2)  -- 更大队列，2 个后台线程

-- 应用日志：记录所有级别
local app_log = mylog.create({
    name = "app",
    sinks = {{type = "rotating_file", path = "logs/app.log", max_size = "50MB"}},
    async = true
})

-- 错误日志：仅记录 ERROR 及以上
local error_log = mylog.create({
    name = "error",
    sinks = {{type = "rotating_file", path = "logs/error.log", max_size = "10MB", level = "error"}},
    async = true
})

-- 审计日志：同步写入，确保不丢失
local audit_log = mylog.create({
    name = "audit",
    sinks = {{type = "daily_file", path = "logs/audit.log"}},
    async = false  -- 同步模式
})

-- 性能日志：CSV 格式
local perf_log = mylog.create({
    name = "perf",
    sinks = {{type = "basic_file", path = "logs/perf.csv"}},
    pattern = "%Y-%m-%d %T,%v",  -- CSV 格式
    async = true
})

-- 使用不同 Logger
app_log:info("User login: user_id=123")
error_log:error("Database connection timeout")
audit_log:warn("Sensitive operation: delete_user, user_id=456")
perf_log:info("api_call,/users,125")  -- 记录性能数据
```

### 9.3 多虚拟机场景（跨虚拟机共享 Logger）

#### 时序图：多虚拟机初始化与日志记录

```
Lua VM 1          LogManager        spdlog          Lua VM 2
    │                  │                │                │
    │ init_async()     │                │                │
    ├─────────────────▶│                │                │
    │                  │ create thread_pool              │
    │                  ├───────────────▶│                │
    │                  │                │                │
    │ create("global") │                │                │
    ├─────────────────▶│                │                │
    │                  │ new logger     │                │
    │                  ├───────────────▶│                │
    │                  │ register       │                │
    │                  │ "global"       │                │
    │◀─────────────────┤                │                │
    │ LuaLogger        │                │                │
    │                  │                │                │
    │ info("VM1 msg")  │                │                │
    ├─────────────────▶│                │                │
    │                  ├───────────────▶│                │
    │                  │  enqueue msg   │                │
    │◀─────────────────┤                │                │
    │ return           │                │                │
    │                  │                │                │
    │                  │                │  create("global")
    │                  │                │◀───────────────┤
    │                  │ find "global"  │                │
    │                  │ (already exists)                │
    │                  ├────────────────────────────────▶│
    │                  │   return existing logger        │
    │                  │                │                │
    │                  │                │ info("VM2 msg")│
    │                  │                │◀───────────────┤
    │                  │  enqueue msg   │                │
    │                  │◀───────────────┤                │
    │                  │                ├───────────────▶│
    │                  │                │  return        │
    │                  │                │                │
    │                  │  Worker Thread │                │
    │                  │  (background)  │                │
    │                  │       │        │                │
    │                  │       ▼        │                │
    │                  │  dequeue batch │                │
    │                  │  write to file │                │
    │                  │  (global.log)  │                │
```

**代码示例**:

```lua
-- 虚拟机 1 (vm1.lua)
local mylog = require("lua_logger")
mylog.init_async(32768, 2)

-- 创建共享的全局日志
local global_log = mylog.create({
    name = "global.audit",  -- 全局命名
    sinks = {{type = "rotating_file", path = "logs/global_audit.log"}},
    async = true
})

-- 创建虚拟机专属日志
local vm1_log = mylog.create({
    name = "vm1.app",  -- 虚拟机专属命名
    sinks = {{type = "rotating_file", path = "logs/vm1_app.log"}},
    async = true
})

global_log:info("[VM1] System initialized")
vm1_log:info("VM1 specific operation")

-- 虚拟机 2 (vm2.lua) - 在另一个 lua_State 中运行
local mylog = require("lua_logger")
-- 注意：不需要再次 init_async，LogManager 是进程级单例

-- 获取共享的全局日志（通过相同 name）
local global_log = mylog.create({
    name = "global.audit",  -- 相同 name，获取已存在的 logger
    sinks = {{type = "rotating_file", path = "logs/global_audit.log"}},
    async = true
})

-- 创建虚拟机专属日志
local vm2_log = mylog.create({
    name = "vm2.app",
    sinks = {{type = "rotating_file", path = "logs/vm2_app.log"}},
    async = true
})

global_log:info("[VM2] System initialized")  -- 写入同一个 global_audit.log
vm2_log:info("VM2 specific operation")
```

### 9.4 多 Sink 配置（单 Logger 多输出）
```lua
local log = mylog.create({
    name = "multi_sink",
    sinks = {
        {type = "stdout", level = "info"},           -- 控制台只输出 info 及以上
        {type = "stderr", level = "error"},          -- 错误输出到 stderr
        {type = "daily_file", path = "logs/daily.log", hour = 0, minute = 0}  -- 每日滚动
    },
    pattern = "[%T] %v"
})
```

### 9.5 错误处理示例
```lua
-- 捕获文件权限错误
local ok, err = pcall(function()
    return mylog.create({
        name = "restricted",
        sinks = {{type = "file", path = "/root/protected.log"}}
    })
end)

if not ok then
    print("Logger creation failed: " .. err)
    -- 降级到控制台日志
    log = mylog.create({name = "fallback", sinks = {{type = "console"}}})
end
```

## 10. 风险与缓解措施

### 10.1 技术风险
- **sol2 与 Lua 5.4 兼容性**: sol2 v3.3+ 已完整支持 Lua 5.4，风险较低
- **spdlog 异步队列溢出**: 默认使用阻塞策略，避免丢日志；高负载场景可配置更大队列
- **GC 延迟导致资源泄漏**: 提供显式 `shutdown()` 接口，在程序退出前强制清理

### 10.2 性能风险
- **绑定层开销**: sol2 的类型转换开销预期 <5%，通过 benchmark 验证
- **格式化性能**: 使用 spdlog 的 fmt 引擎，避免 Lua 字符串拼接开销
- **多虚拟机锁竞争**: LogManager 注册表使用读写锁，读操作（查找 Logger）无竞争，写操作（创建 Logger）仅在初始化时发生

### 10.3 多线程风险
- **Logger 命名冲突**: 多个虚拟机使用相同 name 创建 Logger 时，后创建的会复用已存在的实例（需文档明确说明）
- **Sink 文件竞争**: 多个 Logger 写入同一文件时，spdlog 内部使用互斥锁保护，但可能影响性能（建议每个 Logger 使用独立文件）
- **异步队列饱和**: 多虚拟机共享线程池时，需根据总负载调整队列大小（建议 32768+ for 10+ VMs）

### 10.4 维护风险
- **依赖库更新**: 固定 spdlog 和 sol2 的主版本号，避免破坏性更新
- **跨平台兼容性**: 通过 CI 持续验证三大平台的编译和测试

## 11. 后续扩展方向
- 支持结构化日志（JSON 格式输出）
- 集成分布式追踪（OpenTelemetry）
- 支持日志采样和过滤规则
- 提供 Lua 5.1/5.2/5.3 兼容版本（移除 `<close>` 特性）
- 支持自定义 Sink（用户可通过 Lua 回调实现自定义输出目标）
- 支持日志轮转策略配置（基于时间、大小、数量的组合策略）

## 12. 最佳实践建议

### 12.1 多虚拟机场景
- **命名规范**: 使用 `<vm_id>.<category>` 格式（如 `vm1.app`, `vm2.network`）避免冲突
- **共享 vs 隔离**: 
  - 全局审计日志使用共享 Logger（相同 name）
  - 业务日志使用独立 Logger（唯一 name）
- **初始化顺序**: 仅在第一个虚拟机中调用 `init_async()`，后续虚拟机直接创建 Logger

### 12.2 多类型日志输出
- **按用途分类**: 应用日志、错误日志、审计日志、性能日志使用不同 Logger
- **文件隔离**: 每种日志类型输出到独立文件，便于分析和归档
- **级别过滤**: 在 Sink 级别设置过滤，避免在应用层判断

### 12.3 性能优化
- **异步模式**: 高吞吐场景优先使用异步模式
- **队列大小**: 根据总负载调整（单 VM: 8192, 10+ VMs: 32768+）
  - 队列大小必须是 2 的幂次方（利用位运算优化）
  - 过小会导致频繁阻塞或丢弃，过大会增加内存占用和延迟
- **线程池大小**: 通常 1-2 个后台线程足够，避免过多线程竞争
  - 单个后台线程可处理 >1M msg/s 的吞吐
  - 多个后台线程适用于多 Sink 场景（并行写入不同文件）
- **批量 flush**: 避免频繁调用 `flush()`，仅在关键路径使用
- **环形队列优化**:
  - 利用无锁设计，避免在热路径上使用互斥锁
  - 消息对象复用，减少内存分配开销
  - 批量处理减少系统调用次数

### 12.4 错误处理
- **使用 pcall**: 创建 Logger 时使用 `pcall` 捕获异常
- **降级策略**: 文件日志失败时降级到控制台日志
- **监控队列**: 异步模式下监控队列溢出情况，及时调整配置
