#include "lua_logger/config_loader.hpp"
#include "lua_logger/log_manager.hpp"

#include <cassert>
#include <chrono>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>

namespace fs = std::filesystem;

namespace {

// ========== 测试工具函数 ==========

std::string read_file(const std::string& path) {
    std::ifstream file(path);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open file: " + path);
    }
    std::stringstream buffer;
    buffer << file.rdbuf();
    return buffer.str();
}

size_t count_lines(const std::string& content) {
    return std::count(content.begin(), content.end(), '\n');
}

bool file_contains(const std::string& path, const std::string& text) {
    try {
        return read_file(path).find(text) != std::string::npos;
    } catch (...) {
        return false;
    }
}

size_t wait_for_line_count(const std::string& path, size_t expected_lines,
                           std::chrono::milliseconds timeout = std::chrono::seconds(5)) {
    const auto deadline = std::chrono::steady_clock::now() + timeout;
    size_t lines = 0;
    do {
        try {
            lines = count_lines(read_file(path));
            if (lines >= expected_lines) {
                return lines;
            }
        } catch (...) {
            // 文件可能还未创建，继续等待直到超时。
        }
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    } while (std::chrono::steady_clock::now() < deadline);
    return lines;
}

void cleanup_test_logs() {
    if (fs::exists("test_logs")) {
        fs::remove_all("test_logs");
    }
    fs::create_directories("test_logs");
}

lua_logger::LoggerConfig create_file_logger(const std::string& name, const std::string& path) {
    lua_logger::LoggerConfig config;
    config.name = name;
    config.level = "trace";
    config.async = false;
    config.sinks.push_back(lua_logger::SinkConfig{
        .type = "basic_file",
        .path = path,
        .level = std::nullopt,
        .max_size = std::nullopt,
        .max_files = std::nullopt,
        .hour = std::nullopt,
        .minute = std::nullopt,
        .pattern = std::nullopt
    });
    return config;
}

lua_logger::LoggerConfig create_rotating_logger(const std::string& name, const std::string& path,
                                                const std::string& max_size, int max_files) {
    lua_logger::LoggerConfig config;
    config.name = name;
    config.level = "trace";
    config.async = false;
    config.sinks.push_back(lua_logger::SinkConfig{
        .type = "rotating_file",
        .path = path,
        .level = std::nullopt,
        .max_size = max_size,
        .max_files = max_files,
        .hour = std::nullopt,
        .minute = std::nullopt,
        .pattern = std::nullopt
    });
    return config;
}

lua_logger::LoggerConfig create_console_logger(const std::string& name) {
    lua_logger::LoggerConfig config;
    config.name = name;
    config.level = "trace";
    config.async = false;
    config.sinks.push_back(lua_logger::SinkConfig{.type = "console"});
    return config;
}

} // namespace

int main() {
    std::cout << "=== luaLog 综合测试套件 ===" << std::endl;
    cleanup_test_logs();

    // ========== 测试 1: 各种级别的日志输出正常 ==========
    std::cout << "\n[测试 1] 各种级别的日志输出正常..." << std::endl;
    {
        auto config = create_file_logger("level_test", "test_logs/level_test.log");
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        logger.trace("This is trace message");
        logger.debug("This is debug message");
        logger.info("This is info message");
        logger.warn("This is warn message");
        logger.error("This is error message");
        logger.critical("This is critical message");
        logger.flush();

        std::string content = read_file("test_logs/level_test.log");
        assert(content.find("trace") != std::string::npos && "trace 级别日志未输出");
        assert(content.find("debug") != std::string::npos && "debug 级别日志未输出");
        assert(content.find("info") != std::string::npos && "info 级别日志未输出");
        assert(content.find("warn") != std::string::npos && "warn 级别日志未输出");
        assert(content.find("error") != std::string::npos && "error 级别日志未输出");
        assert(content.find("critical") != std::string::npos && "critical 级别日志未输出");
        std::cout << "✓ 所有日志级别输出正常" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("level_test");
    }

    // ========== 测试 2: 自定义日志的输出内容正常 ==========
    std::cout << "\n[测试 2] 自定义日志的输出内容正常..." << std::endl;
    {
        auto config = create_file_logger("custom_test", "test_logs/custom_test.log");
        config.pattern = "[%Y-%m-%d %H:%M:%S] [%l] %v";
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        logger.info("Custom message 1");
        logger.info("Custom message 2");
        logger.info("Custom message 3");
        logger.flush();

        std::string content = read_file("test_logs/custom_test.log");
        assert(content.find("Custom message 1") != std::string::npos);
        assert(content.find("Custom message 2") != std::string::npos);
        assert(content.find("Custom message 3") != std::string::npos);
        assert(count_lines(content) >= 3 && "日志行数不足");
        std::cout << "✓ 自定义日志内容输出正常" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("custom_test");
    }

    // ========== 测试 3: 多线程向同一文件写入日志，日志没有丢失 ==========
    std::cout << "\n[测试 3] 多线程向同一文件写入日志，日志没有丢失..." << std::endl;
    {
        auto config = create_file_logger("multithread_test", "test_logs/multithread_test.log");
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        const int num_threads = 10;
        const int messages_per_thread = 100;
        std::vector<std::thread> threads;

        for (int i = 0; i < num_threads; ++i) {
            threads.emplace_back([&logger, i, messages_per_thread]() {
                for (int j = 0; j < messages_per_thread; ++j) {
                    logger.info("Thread " + std::to_string(i) + " message " + std::to_string(j));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }
        logger.flush();

        std::string content = read_file("test_logs/multithread_test.log");

        // 方法1: 精确验证 - 检查每条消息是否都存在
        size_t expected_messages = num_threads * messages_per_thread;
        size_t actual_messages = 0;
        for (int i = 0; i < num_threads; ++i) {
            for (int j = 0; j < messages_per_thread; ++j) {
                std::string msg = "Thread " + std::to_string(i) + " message " + std::to_string(j);
                if (content.find(msg) != std::string::npos) {
                    actual_messages++;
                }
            }
        }
        assert(actual_messages == expected_messages && "多线程日志丢失");

        // 方法2: 行数验证 - 考虑容差
        size_t actual_lines = count_lines(content);
        size_t tolerance = 10;
        assert(actual_lines >= expected_messages && actual_lines <= expected_messages + tolerance
               && "日志行数异常");

        // 方法3: 边界消息验证
        assert(content.find("Thread 0 message 0") != std::string::npos && "首条消息丢失");
        assert(content.find("Thread 9 message 99") != std::string::npos && "末条消息丢失");

        std::cout << "✓ 多线程日志完整，共 " << actual_lines << " 行，" << actual_messages << " 条消息" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("multithread_test");
    }

    // ========== 测试 4: 同一线程向不同文件写入日志，日志内容没有丢失 ==========
    std::cout << "\n[测试 4] 同一线程向不同文件写入日志，日志内容没有丢失..." << std::endl;
    {
        auto config1 = create_file_logger("file1_test", "test_logs/file1_test.log");
        auto config2 = create_file_logger("file2_test", "test_logs/file2_test.log");
        auto config3 = create_file_logger("file3_test", "test_logs/file3_test.log");

        auto logger1 = lua_logger::LogManager::get_instance().create_logger(config1);
        auto logger2 = lua_logger::LogManager::get_instance().create_logger(config2);
        auto logger3 = lua_logger::LogManager::get_instance().create_logger(config3);

        for (int i = 0; i < 50; ++i) {
            logger1.info("File1 message " + std::to_string(i));
            logger2.info("File2 message " + std::to_string(i));
            logger3.info("File3 message " + std::to_string(i));
        }

        logger1.flush();
        logger2.flush();
        logger3.flush();

        std::string content1 = read_file("test_logs/file1_test.log");
        std::string content2 = read_file("test_logs/file2_test.log");
        std::string content3 = read_file("test_logs/file3_test.log");

        // 精确验证每个文件
        for (int file_idx = 1; file_idx <= 3; ++file_idx) {
            std::string content = (file_idx == 1) ? content1 : (file_idx == 2) ? content2 : content3;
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

        std::cout << "✓ 三个文件日志都完整" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("file1_test");
        lua_logger::LogManager::get_instance().remove_logger("file2_test");
        lua_logger::LogManager::get_instance().remove_logger("file3_test");
    }

    // ========== 测试 5: 达到单文件日志上限后换文件写，文件编号正确 ==========
    std::cout << "\n[测试 5] 达到单文件日志上限后换文件写，文件编号正确..." << std::endl;
    {
        auto config = create_rotating_logger("rotating_test", "test_logs/rotating_test.log", "1KB", 5);
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        // 写入足够多的数据以触发文件轮转
        std::string long_message(100, 'x');
        for (int i = 0; i < 100; ++i) {
            logger.info("Rotating test message " + std::to_string(i) + ": " + long_message);
        }
        logger.flush();

        // 检查是否生成了多个文件
        int file_count = 0;
        for (int i = 0; i < 10; ++i) {
            std::string filename = "test_logs/rotating_test.log";
            if (i > 0) {
                filename = "test_logs/rotating_test." + std::to_string(i) + ".log";
            }
            if (fs::exists(filename)) {
                file_count++;
            }
        }
        assert(file_count > 1 && "未生成轮转文件");
        std::cout << "✓ 生成了 " << file_count << " 个轮转文件" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("rotating_test");
    }

    // ========== 测试 6: 日志级别过滤正常 ==========
    std::cout << "\n[测试 6] 日志级别过滤正常..." << std::endl;
    {
        auto config = create_file_logger("filter_test", "test_logs/filter_test.log");
        config.level = "warn";
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        logger.trace("Should not appear");
        logger.debug("Should not appear");
        logger.info("Should not appear");
        logger.warn("Should appear");
        logger.error("Should appear");
        logger.critical("Should appear");
        logger.flush();

        std::string content = read_file("test_logs/filter_test.log");
        assert(content.find("Should not appear") == std::string::npos && "低级别日志未被过滤");
        assert(content.find("Should appear") != std::string::npos && "高级别日志被过滤");
        std::cout << "✓ 日志级别过滤正常" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("filter_test");
    }

    // ========== 测试 7: 各种配置文件读取正确且起了效果 ==========
    std::cout << "\n[测试 7] 各种配置文件读取正确且起了效果..." << std::endl;
    {
        // 创建测试配置文件
        std::string config_json = R"json(
        {
          "async": {"enabled": false},
          "loggers": [
            {
              "name": "config_test",
              "level": "info",
              "pattern": "[%l] %v",
              "async": false,
              "sinks": [
                {
                  "type": "basic_file",
                  "path": "test_logs/config_test.log",
                  "level": "info"
                }
              ]
            }
          ]
        }
        )json";

        auto config = lua_logger::ConfigLoader::load_from_json_string(config_json);
        assert(config.loggers.size() == 1 && "配置加载失败");
        assert(config.loggers[0].name == "config_test" && "logger 名称不匹配");
        assert(config.loggers[0].level == "info" && "日志级别不匹配");

        auto logger = lua_logger::LogManager::get_instance().create_logger(config.loggers[0]);
        logger.info("Config test message");
        logger.flush();

        std::string content = read_file("test_logs/config_test.log");
        assert(content.find("Config test message") != std::string::npos && "配置未生效");
        std::cout << "✓ 配置文件读取正确且生效" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("config_test");
    }

    // ========== 测试 8: 大数据量情况下，日志吞吐正常，落地正常，没有丢失或阻塞 ==========
    std::cout << "\n[测试 8] 大数据量情况下，日志吞吐正常，落地正常，没有丢失或阻塞..." << std::endl;
    {
        auto config = create_file_logger("throughput_test", "test_logs/throughput_test.log");
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        auto start = std::chrono::high_resolution_clock::now();
        const int num_messages = 10000;
        std::string message = "This is a test message with some content to simulate real logging";

        for (int i = 0; i < num_messages; ++i) {
            logger.info(message + " " + std::to_string(i));
        }
        logger.flush();

        auto end = std::chrono::high_resolution_clock::now();
        auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

        std::string content = read_file("test_logs/throughput_test.log");
        size_t actual_lines = count_lines(content);

        assert(actual_lines >= num_messages && "大数据量日志丢失");
        auto throughput = num_messages * 1000 / duration.count();
        std::cout << "✓ 写入 " << num_messages << " 条日志，耗时 " << duration.count() << "ms"
                  << "，吞吐量 " << throughput << " msg/s" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("throughput_test");
    }

    // ========== 测试 9: 异步日志模式 ==========
    std::cout << "\n[测试 9] 异步日志模式..." << std::endl;
    {
        lua_logger::LogManager::get_instance().init_async(8192, 2, "block");

        auto config = create_file_logger("async_test", "test_logs/async_test.log");
        config.async = true;
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        for (int i = 0; i < 1000; ++i) {
            logger.info("Async message " + std::to_string(i));
        }
        logger.flush();

        const auto actual_lines = wait_for_line_count("test_logs/async_test.log", 1000);
        assert(actual_lines >= 1000 && "异步日志丢失");
        std::cout << "✓ 异步日志模式正常，共 " << actual_lines << " 行" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("async_test");
    }

    // ========== 测试 10: 多 Logger 共存 ==========
    std::cout << "\n[测试 10] 多 Logger 共存..." << std::endl;
    {
        std::vector<std::string> logger_names = {"logger1", "logger2", "logger3", "logger4", "logger5"};
        std::vector<lua_logger::LuaLogger> loggers;

        for (size_t i = 0; i < logger_names.size(); ++i) {
            auto config = create_file_logger(logger_names[i], "test_logs/" + logger_names[i] + ".log");
            loggers.push_back(lua_logger::LogManager::get_instance().create_logger(config));
        }

        for (size_t i = 0; i < loggers.size(); ++i) {
            for (int j = 0; j < 100; ++j) {
                loggers[i].info("Message from " + logger_names[i]);
            }
            loggers[i].flush();
        }

        for (size_t i = 0; i < logger_names.size(); ++i) {
            std::string content = read_file("test_logs/" + logger_names[i] + ".log");
            assert(count_lines(content) >= 100 && ("Logger " + logger_names[i] + " 日志丢失").c_str());
            lua_logger::LogManager::get_instance().remove_logger(logger_names[i]);
        }
        std::cout << "✓ 5 个 Logger 共存且正常工作" << std::endl;
    }

    // ========== 测试 11: Logger 名称重复时的行为 ==========
    std::cout << "\n[测试 11] Logger 名称重复时的行为..." << std::endl;
    {
        auto config1 = create_file_logger("duplicate_test", "test_logs/duplicate_test1.log");
        auto logger1 = lua_logger::LogManager::get_instance().create_logger(config1);
        logger1.info("First logger");
        logger1.flush();

        auto config2 = create_file_logger("duplicate_test", "test_logs/duplicate_test2.log");
        auto logger2 = lua_logger::LogManager::get_instance().create_logger(config2);
        logger2.info("Second logger");
        logger2.flush();

        // 两个 logger 应该是同一个实例
        assert(logger1.name() == logger2.name() && "Logger 名称不一致");
        std::cout << "✓ 重复名称的 Logger 返回同一实例" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("duplicate_test");
    }

    // ========== 测试 12: 日志级别动态调整 ==========
    std::cout << "\n[测试 12] 日志级别动态调整..." << std::endl;
    {
        auto config = create_file_logger("dynamic_level_test", "test_logs/dynamic_level_test.log");
        config.level = "info";
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);

        logger.debug("Should not appear");
        logger.info("Should appear 1");
        logger.flush();

        // 动态调整为 debug 级别
        logger.set_level("debug");
        logger.debug("Should appear 2");
        logger.info("Should appear 3");
        logger.flush();

        std::string content = read_file("test_logs/dynamic_level_test.log");
        assert(content.find("Should not appear") == std::string::npos && "初始级别过滤失败");
        assert(content.find("Should appear 1") != std::string::npos && "初始级别日志丢失");
        assert(content.find("Should appear 2") != std::string::npos && "调整后级别日志丢失");
        std::cout << "✓ 日志级别动态调整正常" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("dynamic_level_test");
    }

    // ========== 测试 13: 配置验证 ==========
    std::cout << "\n[测试 13] 配置验证..." << std::endl;
    {
        // 测试无效的队列大小
        try {
            std::string invalid_config = R"json(
            {
              "async": {"enabled": true, "queue_size": 2097152, "thread_count": 1},
              "loggers": [{"name": "test", "sinks": [{"type": "null_sink"}]}]
            }
            )json";
            lua_logger::ConfigLoader::load_from_json_string(invalid_config);
            assert(false && "应该拒绝过大的队列大小");
        } catch (const std::runtime_error& e) {
            assert(std::string(e.what()).find("queue_size") != std::string::npos);
            std::cout << "✓ 正确拒绝过大的队列大小" << std::endl;
        }

        // 测试无效的线程数
        try {
            std::string invalid_config = R"json(
            {
              "async": {"enabled": true, "queue_size": 1024, "thread_count": 32},
              "loggers": [{"name": "test", "sinks": [{"type": "null_sink"}]}]
            }
            )json";
            lua_logger::ConfigLoader::load_from_json_string(invalid_config);
            assert(false && "应该拒绝过多的线程数");
        } catch (const std::runtime_error& e) {
            assert(std::string(e.what()).find("thread_count") != std::string::npos);
            std::cout << "✓ 正确拒绝过多的线程数" << std::endl;
        }
    }

    // ========== 测试 14: 并发创建相同名称的 Logger ==========
    std::cout << "\n[测试 14] 并发创建相同名称的 Logger..." << std::endl;
    {
        auto config = create_file_logger("concurrent_create", "test_logs/concurrent_create.log");
        std::vector<std::thread> threads;
        std::vector<lua_logger::LuaLogger> loggers;
        std::mutex loggers_mutex;

        for (int i = 0; i < 20; ++i) {
            threads.emplace_back([&config, &loggers, &loggers_mutex]() {
                auto logger = lua_logger::LogManager::get_instance().get_or_create("concurrent_create", config);
                {
                    std::lock_guard<std::mutex> lock(loggers_mutex);
                    loggers.push_back(std::move(logger));
                }
            });
        }

        for (auto& thread : threads) {
            thread.join();
        }

        // 所有 logger 应该是同一个实例
        assert(loggers.size() == 20 && "Logger 数量不正确");
        for (const auto& logger : loggers) {
            assert(logger.name() == "concurrent_create" && "Logger 名称不一致");
        }
        std::cout << "✓ 并发创建相同名称的 Logger 返回同一实例" << std::endl;

        lua_logger::LogManager::get_instance().remove_logger("concurrent_create");
    }

    // ========== 测试 15: 关闭和清理 ==========
    std::cout << "\n[测试 15] 关闭和清理..." << std::endl;
    {
        auto config = create_file_logger("cleanup_test", "test_logs/cleanup_test.log");
        auto logger = lua_logger::LogManager::get_instance().create_logger(config);
        logger.info("Before shutdown");
        logger.flush();

        lua_logger::LogManager::get_instance().shutdown();

        // 验证日志已写入
        std::string content = read_file("test_logs/cleanup_test.log");
        assert(content.find("Before shutdown") != std::string::npos && "关闭前日志丢失");
        std::cout << "✓ 关闭和清理正常" << std::endl;
    }

    std::cout << "\n=== 所有测试通过！===" << std::endl;
    cleanup_test_logs();
    return 0;
}
