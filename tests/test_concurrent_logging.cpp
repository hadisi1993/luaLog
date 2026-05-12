#include <gtest/gtest.h>
#include "lua_logger/log_manager.hpp"
#include "lua_logger/config_loader.hpp"
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>
#include <filesystem>
#include <fmt/format.h>

using namespace lua_logger;

class ConcurrentLoggingTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_log_dir_ = "logs/concurrent_test";
        std::filesystem::create_directories(test_log_dir_);

        auto& manager = LogManager::get_instance();
        if (!manager.is_async_initialized()) {
            manager.init_async(8192, 4, "block");
        }
    }

    void TearDown() override {
        LogManager::get_instance().shutdown();
        if (std::filesystem::exists(test_log_dir_)) {
            std::filesystem::remove_all(test_log_dir_);
        }
    }

    std::string test_log_dir_;
};

/**
 * @brief 测试多线程并发写入同一个 logger
 */
TEST_F(ConcurrentLoggingTest, MultiThreadSameLogger) {
    LoggerConfig config;
    config.name = "concurrent_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/concurrent.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    constexpr int num_threads = 10;
    constexpr int logs_per_thread = 1000;
    std::atomic<int> completed_threads{0};

    std::vector<std::thread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&logger, i, &completed_threads]() {
            for (int j = 0; j < logs_per_thread; ++j) {
                logger.info(fmt::format("Thread {} - Message {}", i, j));
            }
            completed_threads++;
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    EXPECT_EQ(completed_threads, num_threads);
    logger.flush();

    // 验证日志文件存在且有内容
    EXPECT_TRUE(std::filesystem::exists(test_log_dir_ + "/concurrent.log"));
    auto file_size = std::filesystem::file_size(test_log_dir_ + "/concurrent.log");
    EXPECT_GT(file_size, 0);
}

/**
 * @brief 测试多个 logger 并发写入不同文件
 */
TEST_F(ConcurrentLoggingTest, MultipleLoggersParallel) {
    constexpr int num_loggers = 5;
    std::vector<LuaLogger> loggers;

    for (int i = 0; i < num_loggers; ++i) {
        LoggerConfig config;
        config.name = "logger_" + std::to_string(i);
        config.level = "info";
        config.async = true;

        SinkConfig sink;
        sink.type = "basic_file";
        sink.path = test_log_dir_ + "/logger_" + std::to_string(i) + ".log";
        config.sinks.push_back(sink);

        loggers.push_back(LogManager::get_instance().create_logger(config));
    }

    std::vector<std::thread> threads;
    for (int i = 0; i < num_loggers; ++i) {
        threads.emplace_back([&loggers, i]() {
            for (int j = 0; j < 500; ++j) {
                loggers[i].info(fmt::format("Logger {} - Message {}", i, j));
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    for (auto& logger : loggers) {
        logger.flush();
    }

    // 验证所有日志文件都存在
    for (int i = 0; i < num_loggers; ++i) {
        std::string log_path = test_log_dir_ + "/logger_" + std::to_string(i) + ".log";
        EXPECT_TRUE(std::filesystem::exists(log_path));
    }
}

/**
 * @brief 测试高并发下的 flush 操作
 */
TEST_F(ConcurrentLoggingTest, ConcurrentFlush) {
    LoggerConfig config;
    config.name = "flush_test_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/flush_test.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    constexpr int num_threads = 8;
    std::vector<std::thread> threads;

    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&logger, i]() {
            for (int j = 0; j < 100; ++j) {
                logger.info(fmt::format("Thread {} - Message {}", i, j));
                if (j % 10 == 0) {
                    logger.flush();
                }
            }
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    logger.flush();
    EXPECT_TRUE(std::filesystem::exists(test_log_dir_ + "/flush_test.log"));
}
