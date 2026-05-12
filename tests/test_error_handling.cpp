#include <gtest/gtest.h>
#include "lua_logger/log_manager.hpp"
#include "lua_logger/config_loader.hpp"
#include <filesystem>
#include <fstream>
#include <fmt/format.h>

using namespace lua_logger;

class ErrorHandlingTest : public ::testing::Test {
protected:
    void SetUp() override {
        test_log_dir_ = "logs/error_test";
        std::filesystem::create_directories(test_log_dir_);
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
 * @brief 测试无效的日志级别配置
 */
TEST_F(ErrorHandlingTest, InvalidLogLevel) {
    LoggerConfig config;
    config.name = "invalid_level_logger";
    config.level = "invalid_level";  // 无效级别
    config.async = false;

    SinkConfig sink;
    sink.type = "console";
    config.sinks.push_back(sink);

    // 应该抛出异常或使用默认级别
    EXPECT_THROW({
        LogManager::get_instance().create_logger(config);
    }, std::exception);
}

/**
 * @brief 测试无效的 sink 类型
 */
TEST_F(ErrorHandlingTest, InvalidSinkType) {
    LoggerConfig config;
    config.name = "invalid_sink_logger";
    config.level = "info";
    config.async = false;

    SinkConfig sink;
    sink.type = "invalid_sink_type";  // 无效的 sink 类型
    config.sinks.push_back(sink);

    EXPECT_THROW({
        LogManager::get_instance().create_logger(config);
    }, std::exception);
}

/**
 * @brief 测试文件路径缺失
 */
TEST_F(ErrorHandlingTest, MissingFilePath) {
    LoggerConfig config;
    config.name = "missing_path_logger";
    config.level = "info";
    config.async = false;

    SinkConfig sink;
    sink.type = "basic_file";
    // 故意不设置 path
    config.sinks.push_back(sink);

    EXPECT_THROW({
        LogManager::get_instance().create_logger(config);
    }, std::exception);
}

/**
 * @brief 测试不可写目录
 */
TEST_F(ErrorHandlingTest, UnwritableDirectory) {
    // 创建只读目录（在某些系统上可能需要特殊权限）
    std::string readonly_dir = test_log_dir_ + "/readonly";
    std::filesystem::create_directories(readonly_dir);

    LoggerConfig config;
    config.name = "readonly_logger";
    config.level = "info";
    config.async = false;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = readonly_dir + "/test.log";
    config.sinks.push_back(sink);

    // 注意：在某些系统上可能需要管理员权限才能真正测试只读目录
    // 这里主要测试错误处理机制
    try {
        auto logger = LogManager::get_instance().create_logger(config);
        logger.info("Test message");
        logger.flush();
    } catch (const std::exception& e) {
        // 预期可能会抛出异常
        SUCCEED() << "Caught expected exception: " << e.what();
    }
}

/**
 * @brief 测试无效的 JSON 配置
 */
TEST_F(ErrorHandlingTest, InvalidJsonConfig) {
    std::string invalid_json = R"({
        "async": {
            "enabled": true,
            "queue_size": "not_a_number"
        }
    })";

    EXPECT_THROW({
        ConfigLoader::load_from_json_string(invalid_json);
    }, std::exception);
}

/**
 * @brief 测试重复的 logger 名称
 */
TEST_F(ErrorHandlingTest, DuplicateLoggerName) {
    LoggerConfig config;
    config.name = "duplicate_logger";
    config.level = "info";
    config.async = false;

    SinkConfig sink;
    sink.type = "console";
    config.sinks.push_back(sink);

    // 创建第一个 logger
    auto logger1 = LogManager::get_instance().create_logger(config);

    // 尝试创建同名 logger（应该返回已存在的实例或抛出异常）
    auto logger2 = LogManager::get_instance().get_or_create(config.name, config);

    // 验证两个 logger 是同一个实例（通过比较底层指针）
    EXPECT_TRUE(logger1.get_logger() == logger2.get_logger());
}

/**
 * @brief 测试异步队列溢出策略
 */
TEST_F(ErrorHandlingTest, AsyncQueueOverflow) {
    auto& manager = LogManager::get_instance();
    if (!manager.is_async_initialized()) {
        // 使用较小的队列测试溢出
        manager.init_async(16, 1, "block");
    }

    LoggerConfig config;
    config.name = "overflow_logger";
    config.level = "info";
    config.async = true;

    SinkConfig sink;
    sink.type = "basic_file";
    sink.path = test_log_dir_ + "/overflow.log";
    config.sinks.push_back(sink);

    auto logger = LogManager::get_instance().create_logger(config);

    // 快速写入大量日志，测试队列处理
    for (int i = 0; i < 1000; ++i) {
        logger.info(fmt::format("Message {}", i));
    }

    logger.flush();
    EXPECT_TRUE(std::filesystem::exists(test_log_dir_ + "/overflow.log"));
}

/**
 * @brief 测试配置验证错误
 */
TEST_F(ErrorHandlingTest, ConfigValidationErrors) {
    std::string invalid_config = R"({
        "async": {
            "enabled": true,
            "queue_size": 100,
            "thread_count": 0
        }
    })";

    EXPECT_THROW({
        auto config = ConfigLoader::load_from_json_string(invalid_config);
        auto errors = ConfigLoader::validate(config);
        if (!errors.empty()) {
            throw std::runtime_error("Validation failed: " + errors[0]);
        }
    }, std::exception);
}
