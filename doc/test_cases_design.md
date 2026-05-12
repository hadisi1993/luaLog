# luaLog 测试用例设计文档

**文档版本**: v1.0  
**创建日期**: 2026-05-05  
**测试框架**: Catch2 v3 + 自定义测试工具

---

## 1. 测试概述

### 1.1 测试目标
- 验证各种日志级别的输出正常
- 验证自定义日志格式和内容
- 验证多线程并发安全性
- 验证文件轮转功能
- 验证配置加载和生效
- 验证大数据量下的性能和可靠性
- 验证异步日志模式
- 验证错误处理和边界情况

### 1.2 测试环境
- **操作系统**: Windows 11 / Linux
- **编译器**: MSVC 2022 / GCC 11+
- **C++ 标准**: C++20
- **依赖库**: spdlog, nlohmann_json, sol2, Lua 5.4

### 1.3 测试工具
- **单元测试框架**: Catch2 v3
- **日志验证**: 文件内容读取和行数统计
- **性能测试**: 计时和吞吐量计算
- **并发测试**: 多线程创建和同步

---

## 2. 测试用例详细设计

### 测试 1: 日志级别输出测试

**测试ID**: TC-001  
**测试名称**: 各种级别的日志输出正常  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证 logger 能够正确输出所有日志级别的消息。

**前置条件**:
- LogManager 已初始化
- 创建一个文件 sink 的 logger

**测试步骤**:
1. 创建一个名为 "level_test" 的 logger，输出到 "test_logs/level_test.log"
2. 分别调用 trace(), debug(), info(), warn(), error(), critical() 方法
3. 调用 flush() 确保日志落地
4. 读取日志文件内容

**预期结果**:
- 日志文件包含所有 6 个级别的日志消息
- 每条消息都能正确识别其级别标记

**验证方法**:
```
assert(content.find("trace") != string::npos)
assert(content.find("debug") != string::npos)
assert(content.find("info") != string::npos)
assert(content.find("warn") != string::npos)
assert(content.find("error") != string::npos)
assert(content.find("critical") != string::npos)
```

---

### 测试 2: 自定义日志格式测试

**测试ID**: TC-002  
**测试名称**: 自定义日志的输出内容正常  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证自定义日志格式和内容能够正确输出。

**前置条件**:
- LogManager 已初始化
- 创建一个带自定义格式的 logger

**测试步骤**:
1. 创建 logger，设置自定义 pattern: "[%Y-%m-%d %H:%M:%S] [%l] %v"
2. 输出 3 条不同内容的日志消息
3. 调用 flush() 确保日志落地
4. 读取日志文件内容

**预期结果**:
- 日志文件包含所有 3 条消息
- 每条消息都遵循自定义格式
- 消息内容完整无损

**验证方法**:
```
assert(content.find("Custom message 1") != string::npos)
assert(content.find("Custom message 2") != string::npos)
assert(content.find("Custom message 3") != string::npos)
assert(count_lines(content) >= 3)
```

---

### 测试 3: 多线程并发写入测试

**测试ID**: TC-003  
**测试名称**: 多线程向同一文件写入日志，日志没有丢失  
**优先级**: P0 (关键)  
**测试类型**: 并发测试

**测试目的**:
验证多个线程并发向同一文件写入日志时，日志不会丢失或损坏。

**前置条件**:
- LogManager 已初始化
- 创建一个文件 sink 的 logger

**测试步骤**:
1. 创建 10 个线程
2. 每个线程向同一 logger 写入 100 条消息
3. 所有线程完成后调用 flush()
4. 读取日志文件内容

**预期结果**:
- 日志文件包含 1000 条消息（10 × 100）
- 没有消息丢失或重复
- 日志内容完整

**验证方法** (更严谨的方式):
```cpp
// 方法1: 精确验证（推荐）- 检查每条消息是否都存在
size_t expected_messages = 10 * 100;  // 10 threads × 100 messages
size_t actual_messages = 0;
for (int i = 0; i < 10; ++i) {
    for (int j = 0; j < 100; ++j) {
        std::string msg = "Thread " + std::to_string(i) + " message " + std::to_string(j);
        if (content.find(msg) != std::string::npos) {
            actual_messages++;
        }
    }
}
assert(actual_messages == expected_messages && "消息丢失或重复");

// 方法2: 行数验证（考虑容差）- 每条消息一行，允许少量容差
size_t expected_lines = 10 * 100;
size_t actual_lines = count_lines(content);
size_t tolerance = 10;  // 允许 10 行的容差（系统日志、格式化换行等）
assert(actual_lines >= expected_lines && actual_lines <= expected_lines + tolerance 
       && "日志行数异常");

// 方法3: 边界消息验证 - 检查首尾消息是否存在
assert(content.find("Thread 0 message 0") != std::string::npos && "首条消息丢失");
assert(content.find("Thread 9 message 99") != std::string::npos && "末条消息丢失");
```

**更严谨的验证标准**:
- ✅ 所有 1000 条消息都能在日志中找到（方法1）
- ✅ 没有消息丢失或重复
- ✅ 日志行数在合理范围内（方法2）
- ✅ 首尾消息都存在（方法3）

**性能指标**:
- 预期吞吐量: >10,000 msg/s

---

### 测试 4: 多文件并发写入测试

**测试ID**: TC-004  
**测试名称**: 同一线程向不同文件写入日志，日志内容没有丢失  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证同一线程向多个不同的 logger 写入日志时，每个文件的日志都完整。

**前置条件**:
- LogManager 已初始化
- 创建 3 个不同的 logger，分别输出到不同文件

**测试步骤**:
1. 创建 3 个 logger: file1_test, file2_test, file3_test
2. 循环 50 次，每次向 3 个 logger 各写入 1 条消息
3. 分别调用 flush()
4. 读取 3 个日志文件内容

**预期结果**:
- 每个文件都包含 50 条消息
- 消息内容正确，没有混淆或丢失

**验证方法** (更严谨的方式):
```cpp
// 方法1: 精确验证（推荐）- 检查每个文件中的消息数量
for (int file_idx = 1; file_idx <= 3; ++file_idx) {
    std::string content = read_file("test_logs/file" + std::to_string(file_idx) + "_test.log");
    size_t expected_messages = 50;
    size_t actual_messages = 0;
    
    for (int j = 0; j < 50; ++j) {
        std::string msg = "File" + std::to_string(file_idx) + " message " + std::to_string(j);
        if (content.find(msg) != std::string::npos) {
            actual_messages++;
        }
    }
    assert(actual_messages == expected_messages && 
           ("File" + std::to_string(file_idx) + " 消息丢失").c_str());
}

// 方法2: 行数验证（考虑容差）
for (int file_idx = 1; file_idx <= 3; ++file_idx) {
    std::string content = read_file("test_logs/file" + std::to_string(file_idx) + "_test.log");
    size_t expected_lines = 50;
    size_t actual_lines = count_lines(content);
    size_t tolerance = 5;
    assert(actual_lines >= expected_lines && actual_lines <= expected_lines + tolerance &&
           ("File" + std::to_string(file_idx) + " 行数异常").c_str());
}
```

**更严谨的验证标准**:
- ✅ 每个文件都包含恰好 50 条消息（方法1）
- ✅ 没有消息混淆或丢失
- ✅ 行数在合理范围内（方法2）

---

### 测试 5: 文件轮转功能测试

**测试ID**: TC-005  
**测试名称**: 达到单文件日志上限后换文件写，文件编号正确  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证当日志文件达到大小限制时，能够正确轮转到新文件。

**前置条件**:
- LogManager 已初始化
- 创建一个 rotating_file sink 的 logger，max_size="1KB", max_files=5

**测试步骤**:
1. 创建 rotating logger
2. 写入 100 条较长的消息（每条 ~100 字节）
3. 调用 flush()
4. 检查生成的文件数量和编号

**预期结果**:
- 生成多个轮转文件（至少 2 个）
- 文件编号正确（rotating_test.log, rotating_test.log.1, rotating_test.log.2 等）
- 所有消息都被保存

**验证方法**:
```
int file_count = 0;
for (int i = 0; i < 10; ++i) {
    if (fs::exists("test_logs/rotating_test.log." + to_string(i))) {
        file_count++;
    }
}
assert(file_count > 1)
```

---

### 测试 6: 日志级别过滤测试

**测试ID**: TC-006  
**测试名称**: 日志级别过滤正常  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证日志级别过滤功能正常工作，低于设定级别的日志不会输出。

**前置条件**:
- LogManager 已初始化
- 创建一个 logger，设置级别为 "warn"

**测试步骤**:
1. 创建 logger，设置 level="warn"
2. 分别输出 trace, debug, info, warn, error, critical 级别的消息
3. 调用 flush()
4. 读取日志文件内容

**预期结果**:
- 日志文件不包含 trace, debug, info 级别的消息
- 日志文件包含 warn, error, critical 级别的消息

**验证方法**:
```
assert(content.find("Should not appear") == string::npos)
assert(content.find("Should appear") != string::npos)
```

---

### 测试 7: 配置文件加载测试

**测试ID**: TC-007  
**测试名称**: 各种配置文件读取正确且起了效果  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证配置文件能够正确加载，并且配置参数能够生效。

**前置条件**:
- ConfigLoader 已实现

**测试步骤**:
1. 创建一个 JSON 配置文件，包含：
   - async 配置: enabled=false
   - logger 配置: name="config_test", level="info", pattern="[%l] %v"
   - sink 配置: type="basic_file", path="test_logs/config_test.log"
2. 使用 ConfigLoader::load_from_json_string() 加载配置
3. 验证配置参数
4. 创建 logger 并输出日志
5. 读取日志文件

**预期结果**:
- 配置加载成功
- logger 名称、级别、pattern 都正确
- 日志文件包含预期的消息

**验证方法**:
```
assert(config.loggers.size() == 1)
assert(config.loggers[0].name == "config_test")
assert(config.loggers[0].level == "info")
assert(content.find("Config test message") != string::npos)
```

---

### 测试 8: 大数据量吞吐测试

**测试ID**: TC-008  
**测试名称**: 大数据量情况下，日志吞吐正常，落地正常，没有丢失或阻塞  
**优先级**: P1 (重要)  
**测试类型**: 性能测试

**测试目的**:
验证在大数据量情况下，日志系统能够正常工作，没有丢失或阻塞。

**前置条件**:
- LogManager 已初始化
- 创建一个文件 sink 的 logger

**测试步骤**:
1. 创建 logger
2. 记录开始时间
3. 写入 10,000 条消息
4. 调用 flush()
5. 记录结束时间
6. 读取日志文件内容

**预期结果**:
- 所有 10,000 条消息都被保存
- 没有消息丢失
- 吞吐量 >5,000 msg/s

**验证方法**:
```
assert(actual_lines >= 10000)
auto duration = end - start;
auto throughput = 10000 * 1000 / duration.count();
assert(throughput > 5000)
```

**性能指标**:
- 预期吞吐量: >5,000 msg/s
- 预期耗时: <2 秒

---

### 测试 9: 异步日志模式测试

**测试ID**: TC-009  
**测试名称**: 异步日志模式  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证异步日志模式能够正常工作，日志不会丢失。

**前置条件**:
- LogManager 已初始化

**测试步骤**:
1. 调用 init_async(8192, 2, "block")
2. 创建一个 async=true 的 logger
3. 写入 1,000 条消息
4. 调用 flush()
5. 读取日志文件内容

**预期结果**:
- 所有 1,000 条消息都被保存
- 没有消息丢失

**验证方法**:
```
assert(count_lines(content) >= 1000)
```

---

### 测试 10: 多 Logger 共存测试

**测试ID**: TC-010  
**测试名称**: 多 Logger 共存  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证多个 logger 能够同时存在并正常工作。

**前置条件**:
- LogManager 已初始化

**测试步骤**:
1. 创建 5 个不同名称的 logger
2. 每个 logger 写入 100 条消息
3. 分别调用 flush()
4. 读取每个日志文件

**预期结果**:
- 每个 logger 都能正常工作
- 每个文件都包含 100 条消息
- 没有消息混淆或丢失

**验证方法**:
```
for each logger:
    assert(count_lines(content) >= 100)
```

---

### 测试 11: Logger 名称重复测试

**测试ID**: TC-011  
**测试名称**: Logger 名称重复时的行为  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证当创建同名 logger 时，返回同一实例。

**前置条件**:
- LogManager 已初始化

**测试步骤**:
1. 创建第一个 logger，名称为 "duplicate_test"
2. 创建第二个 logger，名称也为 "duplicate_test"
3. 验证两个 logger 是否为同一实例

**预期结果**:
- 两个 logger 返回同一实例
- logger.name() 返回相同的名称

**验证方法**:
```
assert(logger1.name() == logger2.name())
assert(logger1.get_logger() == logger2.get_logger())
```

---

### 测试 12: 日志级别动态调整测试

**测试ID**: TC-012  
**测试名称**: 日志级别动态调整  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证可以在运行时动态调整日志级别。

**前置条件**:
- LogManager 已初始化
- 创建一个 logger，初始级别为 "info"

**测试步骤**:
1. 创建 logger，level="info"
2. 输出 debug 级别消息（应该被过滤）
3. 输出 info 级别消息（应该输出）
4. 调用 set_level("debug")
5. 输出 debug 级别消息（应该输出）
6. 调用 flush()
7. 读取日志文件

**预期结果**:
- 初始阶段，debug 消息被过滤，info 消息输出
- 调整后，debug 消息也输出

**验证方法**:
```
assert(content.find("Should not appear") == string::npos)
assert(content.find("Should appear 1") != string::npos)
assert(content.find("Should appear 2") != string::npos)
```

---

### 测试 13: 配置验证测试

**测试ID**: TC-013  
**测试名称**: 配置验证  
**优先级**: P0 (关键)  
**测试类型**: 功能测试

**测试目的**:
验证配置验证功能能够正确拒绝无效配置。

**前置条件**:
- ConfigLoader 已实现

**测试步骤**:

**子测试 13.1: 过大的队列大小**
1. 创建配置，queue_size=2097152（超过上限 1048576）
2. 尝试加载配置
3. 验证是否抛出异常

**子测试 13.2: 过多的线程数**
1. 创建配置，thread_count=32（超过上限 16）
2. 尝试加载配置
3. 验证是否抛出异常

**预期结果**:
- 过大的队列大小被拒绝，异常消息包含 "queue_size"
- 过多的线程数被拒绝，异常消息包含 "thread_count"

**验证方法**:
```
try {
    ConfigLoader::load_from_json_string(invalid_config);
    assert(false && "应该拒绝无效配置");
} catch (const runtime_error& e) {
    assert(string(e.what()).find("queue_size") != string::npos);
}
```

---

### 测试 14: 并发创建相同名称 Logger 测试

**测试ID**: TC-014  
**测试名称**: 并发创建相同名称的 Logger  
**优先级**: P0 (关键)  
**测试类型**: 并发测试

**测试目的**:
验证多个线程并发创建同名 logger 时，返回同一实例，不会产生竞态条件。

**前置条件**:
- LogManager 已初始化

**测试步骤**:
1. 创建 20 个线程
2. 每个线程调用 get_or_create("concurrent_create", config)
3. 收集所有返回的 logger 实例
4. 验证所有实例是否相同

**预期结果**:
- 所有 20 个线程都返回同一 logger 实例
- 没有产生竞态条件
- logger 名称一致

**验证方法**:
```
assert(loggers.size() == 20)
for each logger in loggers:
    assert(logger.name() == "concurrent_create")
```

---

### 测试 15: 关闭和清理测试

**测试ID**: TC-015  
**测试名称**: 关闭和清理  
**优先级**: P1 (重要)  
**测试类型**: 功能测试

**测试目的**:
验证 LogManager 的关闭和清理功能正常工作。

**前置条件**:
- LogManager 已初始化
- 创建了若干 logger

**测试步骤**:
1. 创建 logger 并输出日志
2. 调用 flush()
3. 调用 LogManager::shutdown()
4. 验证日志已正确落地

**预期结果**:
- 关闭前的日志都已正确保存
- 资源正确释放

**验证方法**:
```
assert(content.find("Before shutdown") != string::npos)
```

---

## 3. 测试数据和工具函数

### 3.1 测试工具函数

```cpp
// 读取文件内容
std::string read_file(const std::string& path);

// 统计文件行数
size_t count_lines(const std::string& content);

// 检查文件是否包含特定文本
bool file_contains(const std::string& path, const std::string& text);

// 清理测试日志目录
void cleanup_test_logs();

// 创建文件 logger 配置
LoggerConfig create_file_logger(const std::string& name, const std::string& path);

// 创建轮转 logger 配置
LoggerConfig create_rotating_logger(const std::string& name, const std::string& path,
                                    const std::string& max_size, int max_files);

// 创建控制台 logger 配置
LoggerConfig create_console_logger(const std::string& name);
```

### 3.2 测试数据

- **日志消息**: 各种长度和内容的消息
- **并发线程数**: 10-20 个线程
- **消息数量**: 100-10,000 条
- **文件大小限制**: 1KB（用于轮转测试）
- **队列大小**: 8192（异步测试）
- **线程数**: 2（异步测试）

---

## 4. 测试执行计划

### 4.1 测试执行顺序

1. **基础功能测试** (TC-001 ~ TC-007)
   - 验证核心功能正常工作
   - 预期耗时: ~5 秒

2. **性能测试** (TC-008, TC-009)
   - 验证性能指标
   - 预期耗时: ~10 秒

3. **并发测试** (TC-003, TC-014)
   - 验证多线程安全性
   - 预期耗时: ~5 秒

4. **高级功能测试** (TC-010 ~ TC-015)
   - 验证高级特性
   - 预期耗时: ~5 秒

**总预期耗时**: ~25 秒

### 4.2 测试环境准备

```
test_logs/          # 测试日志目录
├── level_test.log
├── custom_test.log
├── multithread_test.log
├── file1_test.log
├── file2_test.log
├── file3_test.log
├── rotating_test.log
├── filter_test.log
├── config_test.log
├── throughput_test.log
├── async_test.log
├── concurrent_create.log
├── dynamic_level_test.log
└── cleanup_test.log
```

### 4.3 测试清理

- 测试开始前清理 test_logs 目录
- 测试结束后清理 test_logs 目录

---

## 5. 预期结果和验收标准

### 5.1 功能测试验收标准

- ✅ 所有 15 个测试用例都通过
- ✅ 没有日志丢失或损坏
- ✅ 没有竞态条件或死锁
- ✅ 错误处理正确

### 5.2 性能测试验收标准

- ✅ 吞吐量 >5,000 msg/s
- ✅ 没有阻塞或延迟过高
- ✅ 内存使用合理

### 5.3 并发测试验收标准

- ✅ 多线程安全
- ✅ 没有竞态条件
- ✅ 没有死锁

---

## 6. 测试报告模板

```
=== luaLog 测试报告 ===

测试日期: YYYY-MM-DD
测试环境: [OS] [Compiler] [C++ Standard]
测试框架: Catch2 v3

测试结果:
- 总测试数: 15
- 通过: X
- 失败: Y
- 跳过: Z

性能指标:
- 平均吞吐量: X msg/s
- 总耗时: X 秒

详细结果:
[每个测试的详细结果]

结论: [PASS/FAIL]
```

---

**文档完成**

该文档详细定义了 15 个测试用例，覆盖了所有要求的测试场景。接下来可以根据此文档生成实际的测试代码。
