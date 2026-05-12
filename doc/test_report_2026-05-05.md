# luaLog 测试报告

**测试日期**: 2026-05-05  
**测试环境**: VM Linux / CentOS Stream 10 / x86_64  
**测试用户**: wzq  
**项目路径**: `/home/wzq/luaLog`  

---

## 1. 测试环境

### 1.1 系统环境

- OS: CentOS Stream 10
- Kernel: 6.12.0-225.el10.x86_64
- Compiler: GCC 14.3.1
- Build Tool: CMake 3.31.8
- Package Manager: vcpkg

### 1.2 vcpkg 依赖

本次测试使用 vcpkg manifest 安装依赖，关键依赖版本如下：

| 依赖 | 版本 |
|------|------|
| lua | 5.4.8 |
| sol2 | 3.5.0 |
| spdlog | 1.17.0 |
| nlohmann-json | 3.12.0 |
| fmt | 12.1.0 |

其中 Lua 已通过 `vcpkg.json` 固定为 `5.4.8`，用于避免测试解释器与编译依赖之间出现 ABI 版本不一致。

---

## 2. 测试命令

### 2.1 配置与编译

```bash
cd ~/luaLog
cmake -S . -B build \
  -G 'Unix Makefiles' \
  -DCMAKE_TOOLCHAIN_FILE=~/vcpkg/scripts/buildsystems/vcpkg.cmake \
  -DBUILD_TESTS=ON \
  -DBUILD_EXAMPLES=ON

cmake --build build -j2
```

### 2.2 直接运行 Lua 集成测试

```bash
lua tests/lua_integration_test.lua
```

### 2.3 运行完整 CTest

```bash
ctest --test-dir build --output-on-failure
```

---

## 3. 测试用例

### 3.1 `lua_logger_core_tests`

来源文件：

- `tests/core_tests.cpp`

覆盖内容：

- `parse_size_string("10MB")` 解析验证
- JSON 配置加载
- `null_sink` logger 创建与写入
- `get_or_create` 同名 logger 复用
- 非法配置校验：
  - `async.queue_size` 超过上限
  - `archive.retention_days` 为负数
  - `rotating_file.max_size` 格式非法
- 多线程并发 `get_or_create`
- `remove_logger` 后确认 logger 已移除

### 3.2 `lua_logger_comprehensive_tests`

来源文件：

- `tests/comprehensive_tests.cpp`

覆盖内容：

- trace/debug/info/warn/error/critical 全日志级别输出
- 自定义日志格式输出
- 多线程写入同一文件，验证无日志丢失
- 同一线程写入多个文件，验证各文件内容完整
- rotating_file 文件轮转，验证 spdlog 轮转文件生成
- 日志级别过滤
- JSON 配置读取并生效
- 大数据量写入吞吐测试
- 异步日志落盘测试
- 多 logger 共存
- 同名 logger 复用
- 日志级别动态调整
- 配置验证异常路径
- 并发创建相同名称 logger
- shutdown 前日志落盘与资源清理

### 3.3 `lua_logger_lua_integration`

来源文件：

- `tests/lua_integration_test.lua`

覆盖内容：

- 使用 Lua 解释器直接执行脚本
- `require("lua_logger")` 加载动态库
- Lua 侧创建 logger
- 真实写入日志文件
- Lua 格式化参数验证
- sink 级别过滤验证
- `get_logger` 复用 logger
- Lua 5.4 `<close>` 自动 flush
- `validate_config("config/logging.json")` 验证配置文件

---

## 4. 本轮测试中修复的问题

### 4.1 `comprehensive_tests.cpp` 未注册

问题：

- 文件存在，但未加入 `tests/CMakeLists.txt`
- 因此不会编译，也不会被 `ctest` 执行

修复：

- 新增 `lua_logger_comprehensive_tests` 可执行目标
- 新增 CTest 注册

### 4.2 `LuaLogger` 禁止拷贝导致测试编译失败

问题：

- `LuaLogger` 删除了拷贝构造
- 测试中使用 `loggers.push_back(logger)` 触发拷贝

修复：

- 改为 `loggers.push_back(std::move(logger))`

### 4.3 rotating_file 文件名断言错误

问题：

- 测试期待 `rotating_test.log.1`
- spdlog 实际生成 `rotating_test.1.log`

修复：

- 按 spdlog 文件命名规则修正断言

### 4.4 异步日志测试读文件过早

问题：

- 异步 logger 写入后立即读文件，可能在后台队列完全落盘前断言
- 实际日志最终完整，但测试存在时序误判

修复：

- 新增等待文件行数达到预期的 helper
- 异步测试等待最多 5 秒再断言

---

## 5. 测试结果

完整 CTest 输出摘要：

```text
Test project /home/wzq/luaLog/build
    Start 1: lua_logger_core_tests
1/3 Test #1: lua_logger_core_tests ............   Passed    0.04 sec
    Start 2: lua_logger_comprehensive_tests
2/3 Test #2: lua_logger_comprehensive_tests ...   Passed    0.21 sec
    Start 3: lua_logger_lua_integration
3/3 Test #3: lua_logger_lua_integration .......   Passed    0.14 sec

100% tests passed, 0 tests failed out of 3

Total Test time (real) =   0.44 sec
```

### 5.1 结论

本轮测试全部通过：

- C++ 核心测试通过
- C++ 综合测试通过
- Lua 真实集成测试通过
- Linux VM 编译通过
- Lua 5.4.8 解释器直接调用脚本通过

当前结果说明：项目在 Linux VM 环境下可以完成配置、编译、链接、C++ 测试、Lua 脚本集成测试和综合功能测试。

---

## 6. 后续建议

- 引入覆盖率工具，例如 `gcov/lcov` 或 `llvm-cov`，生成可量化覆盖率报告
- 将 `comprehensive_tests.cpp` 拆分为更小的测试文件，便于定位失败用例
- 后续可接入 CI，在 Linux/Windows 上同时运行 `ctest`
- 增加 Lua 异常路径测试，例如非法 logger 配置、不可写路径、无效 sink 类型
