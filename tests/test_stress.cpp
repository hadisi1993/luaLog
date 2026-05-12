#include <gtest/gtest.h>
#include "lua_logger/log_manager.hpp"
#include "lua_logger/config_loader.hpp"
#include <thread>
#include <vector>
#include <atomic>
#include <chrono>
#include <filesystem>

using namespace lua_logger;

/**
 * @brief 压力测试套件
 *
 * 这些测试用于发现性能瓶颈、内存泄漏和稳定性问题。
 * 注意：这些测试运行时间较长，可能不适合在 CI 中每次都运行。
 */
class StressTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_log_dir_ = "logs/stress_test";
        std::filesystem::create_directories(test_log_dir_);

        // 初始化异步日志系统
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
 * @brief 高并发压力测试
 *
 * 50 个线程同时写入，每个线程写入 10,000 条日志
 * 总共 500,000 条日志
 */
TEST_F(StressTest, HighConcurrencyStress) {
    LoggerConfig config;
    config.name = "stress_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/high_concurrency.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    constexpr int num_threads = 50;
    constexpr int logs_per_thread = 10000;
    std::atomic<int> completed_threads{0};
    std::atomic<long long> total_messages{0};

    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&logger, i, &completed_threads, &total_messages]() {
            for (int j = 0; j < logs_per_thread; ++j) {
                logger.info(fmt::format("Thread {} - Message {}", i, j));
                total_messages++;
            }
            completed_threads++;
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    logger.flush();

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    EXPECT_EQ(completed_threads, num_threads);
    EXPECT_EQ(total_messages, num_threads * logs_per_thread);

    // 输出性能指标
    double throughput = (total_messages * 1000.0) / duration.count();
    std::cout << "高并发压力测试完成：" << std::endl;
    std::cout << "  线程数：" << num_threads << std::endl;
    std::cout << "  总消息数：" << total_messages << std::endl;
    std::cout << "  耗时：" << duration.count() << " ms" << std::endl;
    std::cout << "  吞吐量：" << static_cast<long long>(throughput) << " msg/s" << std::endl;
}

/**
 * @brief 持续写入压力测试
 *
 * 单线程持续写入 100,000 条日志，测试长时间运行的稳定性
 */
TEST_F(StressTest, SustainedWriteStress) {
    LoggerConfig config;
    config.name = "sustained_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "rotating_file";
    sink.path = test_log_dir_ + "/sustained.log";
    sink.max_size = "10MB";
    sink.max_files = 5;
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    constexpr int total_messages = 100000;
    auto start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < total_messages; ++i) {
        logger.info(fmt::format("Sustained message {} with some additional data to increase message size", i));

        // 每 10000 条消息刷新一次
        if (i % 10000 == 0) {
            logger.flush();
        }
    }

    logger.flush();

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    double throughput = (total_messages * 1000.0) / duration.count();
    std::cout << "持续写入压力测试完成：" << std::endl;
    std::cout << "  总消息数：" << total_messages << std::endl;
    std::cout << "  耗时：" << duration.count() << " ms" << std::endl;
    std::cout << "  吞吐量：" << static_cast<long long>(throughput) << " msg/s" << std::endl;

    SUCCEED();
}

/**
 * @brief 多 Logger 压力测试
 *
 * 创建 20 个不同的 Logger，每个 Logger 由 5 个线程并发写入
 * 总共 100 个线程，200,000 条日志
 */
TEST_F(StressTest, MultiLoggerStress) {
    constexpr int num_loggers = 20;
    constexpr int threads_per_logger = 5;
    constexpr int logs_per_thread = 2000;

    std::vector<LuaLogger> loggers;

    // 创建多个 Logger
    for (int i = 0; i < num_loggers; ++i) {
        LoggerConfig config;
        config.name = fmt::format("logger_{}", i);
        config.level = "info";
        config.async = true;

        SinkConfig sink;
        sink.type = "basic_file";
        sink.path = fmt::format("{}/logger_{}.log", test_log_dir_, i);
        config.sinks.push_back(sink);

        loggers.push_back(LogManager::get_instance().create_logger(config));
    }

    std::atomic<int> completed_threads{0};
    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> threads;

    // 为每个 Logger 创建多个线程
    for (int logger_idx = 0; logger_idx < num_loggers; ++logger_idx) {
        for (int thread_idx = 0; thread_idx < threads_per_logger; ++thread_idx) {
            threads.emplace_back([&loggers, logger_idx, thread_idx, &completed_threads]() {
                auto& logger = loggers[logger_idx];
                for (int j = 0; j < logs_per_thread; ++j) {
                    logger.info(fmt::format("Logger {} Thread {} Message {}", logger_idx, thread_idx, j));
                }
                completed_threads++;
            });
        }
    }

    for (auto& t : threads) {
        t.join();
    }

    // 刷新所有 Logger
    for (auto& logger : loggers) {
        logger.flush();
    }

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    int total_threads = num_loggers * threads_per_logger;
    long long total_messages = static_cast<long long>(total_threads) * logs_per_thread;
    double throughput = (total_messages * 1000.0) / duration.count();

    EXPECT_EQ(completed_threads, total_threads);

    std::cout << "多 Logger 压力测试完成：" << std::endl;
    std::cout << "  Logger 数量：" << num_loggers << std::endl;
    std::cout << "  总线程数：" << total_threads << std::endl;
    std::cout << "  总消息数：" << total_messages << std::endl;
    std::cout << "  耗时：" << duration.count() << " ms" << std::endl;
    std::cout << "  吞吐量：" << static_cast<long long>(throughput) << " msg/s" << std::endl;
}

/**
 * @brief 队列压力测试
 *
 * 使用较小的队列（1024），快速写入大量日志，测试队列溢出处理
 */
TEST_F(StressTest, QueuePressureStress) {
    // 重新初始化异步系统，使用较小的队列
    LogManager::get_instance().shutdown();
    LogManager::get_instance().init_async(1024, 2, "block");

    LoggerConfig config;
    config.name = "queue_pressure_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/queue_pressure.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    constexpr int num_threads = 20;
    constexpr int logs_per_thread = 5000;
    std::atomic<int> completed_threads{0};

    auto start = std::chrono::high_resolution_clock::now();

    std::vector<std::thread> threads;
    for (int i = 0; i < num_threads; ++i) {
        threads.emplace_back([&logger, i, &completed_threads]() {
            for (int j = 0; j < logs_per_thread; ++j) {
                logger.info(fmt::format("Queue pressure thread {} message {}", i, j));
            }
            completed_threads++;
        });
    }

    for (auto& t : threads) {
        t.join();
    }

    logger.flush();

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    EXPECT_EQ(completed_threads, num_threads);

    long long total_messages = static_cast<long long>(num_threads) * logs_per_thread;
    double throughput = (total_messages * 1000.0) / duration.count();

    std::cout << "队列压力测试完成：" << std::endl;
    std::cout << "  队列大小：1024" << std::endl;
    std::cout << "  线程数：" << num_threads << std::endl;
    std::cout << "  总消息数：" << total_messages << std::endl;
    std::cout << "  耗时：" << duration.count() << " ms" << std::endl;
    std::cout << "  吞吐量：" << static_cast<long long>(throughput) << " msg/s" << std::endl;
}

/**
 * @brief 大消息压力测试
 *
 * 写入大尺寸的日志消息（每条 1KB），测试大消息处理能力
 */
TEST_F(StressTest, LargeMessageStress) {
    LoggerConfig config;
    config.name = "large_message_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/large_message.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    // 创建一个 1KB 的字符串
    std::string large_payload(1024, 'X');
    constexpr int num_messages = 10000;

    auto start = std::chrono::high_resolution_clock::now();

    for (int i = 0; i < num_messages; ++i) {
        logger.info(fmt::format("Message {} - {}", i, large_payload));
    }

    logger.flush();

    auto end = std::chrono::high_resolution_clock::now();
    auto duration = std::chrono::duration_cast<std::chrono::milliseconds>(end - start);

    double throughput = (num_messages * 1000.0) / duration.count();
    double data_rate_mb = (num_messages * 1024.0) / (1024.0 * 1024.0) / (duration.count() / 1000.0);

    std::cout << "大消息压力测试完成：" << std::endl;
    std::cout << "  消息大小：1 KB" << std::endl;
    std::cout << "  总消息数：" << num_messages << std::endl;
    std::cout << "  耗时：" << duration.count() << " ms" << std::endl;
    std::cout << "  吞吐量：" << static_cast<long long>(throughput) << " msg/s" << std::endl;
    std::cout << "  数据速率：" << data_rate_mb << " MB/s" << std::endl;

    SUCCEED();
}
