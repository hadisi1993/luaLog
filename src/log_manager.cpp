#include "lua_logger/log_manager.hpp"
#include "lua_logger/level_utils.hpp"

#include <algorithm>
#include <cctype>
#include <filesystem>
#include <mutex>
#include <stdexcept>

#include <spdlog/async_logger.h>
#include <spdlog/details/thread_pool.h>
#include <spdlog/sinks/basic_file_sink.h>
#include <spdlog/sinks/daily_file_sink.h>
#include <spdlog/sinks/null_sink.h>
#include <spdlog/sinks/rotating_file_sink.h>
#include <spdlog/sinks/stdout_color_sinks.h>
#include <spdlog/sinks/stdout_sinks.h>

namespace lua_logger {
namespace {

/**
 * @brief 内部工具函数：确保文件路径所在的父目录存在
 * 
 * 在创建文件 Sink 之前调用，防止因目录不存在导致创建失败。
 * @param path 文件完整路径
 * @retval None
 */
void ensure_parent_directory(const std::string& path) {
    const auto parent = std::filesystem::path(path).parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent);
    }
}

} // namespace

/**
 * @brief 获取全局单例引用
 * @param None
 * @retval LogManager& 管理器单例引用
 */
LogManager& LogManager::get_instance() {
    static LogManager instance;
    return instance;
}

/**
 * @brief 析构时清理资源，确保日志完全写入
 * @param None
 * @retval None
 */
LogManager::~LogManager() {
    shutdown();
}

/**
 * @brief 初始化或重新配置异步线程池
 * 
 * 注意：如果新的配置与当前一致，则不执行任何操作。
 * @param queue_size 队列深度
 * @param thread_count 线程数
 * @param overflow_policy 溢出策略
 * @retval None
 */
void LogManager::init_async(size_t queue_size,
                            size_t thread_count,
                            const std::string& overflow_policy) {
    if (queue_size == 0 || thread_count == 0) {
        throw std::invalid_argument("Async queue_size and thread_count must be positive");
    }

    std::unique_lock lock(registry_mutex_);
    if (async_initialized_ &&
        queue_size_ == queue_size &&
        thread_count_ == thread_count &&
        overflow_policy_ == parse_overflow_policy(overflow_policy)) {
        return;
    }

    queue_size_ = queue_size;
    thread_count_ = thread_count;
    overflow_policy_ = parse_overflow_policy(overflow_policy);
    
    // 创建 spdlog 全局线程池
    thread_pool_ = std::make_shared<spdlog::details::thread_pool>(queue_size_, thread_count_);
    async_initialized_ = true;
}

/**
 * @brief 查询 Logger，不存在则按配置新建
 * @param name Logger 名称
 * @param config 配置结构
 * @retval LuaLogger 封装好的日志对象
 */
LuaLogger LogManager::get_or_create(const std::string& name, const LoggerConfig& config) {
    std::unique_lock lock(registry_mutex_);
    if (auto it = logger_registry_.find(name); it != logger_registry_.end()) {
        return LuaLogger(it->second);
    }

    LoggerConfig effective_config = config;
    effective_config.name = name;
    return create_logger_unlocked(effective_config);
}

/**
 * @brief 对外公开的创建接口
 * @param config 配置结构
 * @retval LuaLogger 封装好的日志对象
 */
LuaLogger LogManager::create_logger(const LoggerConfig& config) {
    std::unique_lock lock(registry_mutex_);
    return create_logger_unlocked(config);
}

/**
 * @brief 核心创建逻辑（内部）
 * @param config 配置结构
 * @retval LuaLogger 封装好的日志对象
 */
LuaLogger LogManager::create_logger_unlocked(const LoggerConfig& config) {
    if (config.name.empty()) {
        throw std::invalid_argument("Logger name cannot be empty");
    }

    if (auto it = logger_registry_.find(config.name); it != logger_registry_.end()) {
        return LuaLogger(it->second);
    }

    // 1. 准备 Sinks
    std::vector<spdlog::sink_ptr> sinks;
    sinks.reserve(config.sinks.size());
    if (config.sinks.empty()) {
        // 默认配置：仅控制台输出
        SinkConfig console;
        console.type = "console";
        sinks.push_back(create_sink(console));
    } else {
        for (const auto& sink_config : config.sinks) {
            sinks.push_back(create_sink(sink_config));
        }
    }

    // 2. 创建 Logger 实例 (同步或异步)
    std::shared_ptr<spdlog::logger> logger;
    if (config.async) {
        if (!async_initialized_) {
            // 自动兜底初始化
            thread_pool_ = std::make_shared<spdlog::details::thread_pool>(queue_size_, thread_count_);
            async_initialized_ = true;
        }
        logger = std::make_shared<spdlog::async_logger>(
            config.name, sinks.begin(), sinks.end(), thread_pool_, overflow_policy_);
    } else {
        logger = std::make_shared<spdlog::logger>(config.name, sinks.begin(), sinks.end());
    }

    // 3. 应用基础设置
    logger->set_level(parse_level(config.level));
    logger->set_pattern(config.pattern);
    
    // 配置 error 以上级别自动刷新
    logger->flush_on(spdlog::level::err);
    
    // 4. 注册并返回
    logger_registry_.emplace(config.name, logger);
    return LuaLogger(logger);
}

/**
 * @brief 线程安全的查询接口
 * @param name Logger 名称
 * @retval std::shared_ptr<spdlog::logger> spdlog 实例指针
 */
std::shared_ptr<spdlog::logger> LogManager::get_logger(const std::string& name) {
    std::shared_lock lock(registry_mutex_);
    if (auto it = logger_registry_.find(name); it != logger_registry_.end()) {
        return it->second;
    }
    return nullptr;
}

/**
 * @brief 移除 Logger 并显式刷新其缓冲区
 * @param name Logger 名称
 * @retval None
 */
void LogManager::remove_logger(const std::string& name) {
    std::unique_lock lock(registry_mutex_);
    if (auto it = logger_registry_.find(name); it != logger_registry_.end()) {
        try {
            it->second->flush();
        } catch (const std::exception& e) {
            spdlog::error("Failed to flush logger '{}': {}", name, e.what());
        } catch (...) {
            spdlog::error("Unknown error flushing logger '{}'", name);
        }
        logger_registry_.erase(it);
    }
}

/**
 * @brief 清理所有注册的日志器和异步资源
 * @param None
 * @retval None
 */
void LogManager::shutdown() {
    std::unique_lock lock(registry_mutex_);
    for (auto& [name, logger] : logger_registry_) {
        try {
            logger->flush();
        } catch (const std::exception& e) {
            spdlog::error("Failed to flush logger '{}': {}", name, e.what());
        } catch (...) {
            spdlog::error("Unknown error flushing logger '{}'", name);
        }
    }
    logger_registry_.clear();
    thread_pool_.reset();
    async_initialized_ = false;
}

/**
 * @brief 并发刷新所有日志器
 * @param None
 * @retval None
 */
void LogManager::flush_all() {
    std::shared_lock lock(registry_mutex_);
    for (const auto& [_, logger] : logger_registry_) {
        logger->flush();
    }
}

/**
 * @brief 检查异步是否已初始化
 * @param None
 * @retval bool 初始化状态
 */
bool LogManager::is_async_initialized() const {
    std::shared_lock lock(registry_mutex_);
    return async_initialized_;
}

/**
 * @brief 映射配置到 spdlog 的各种 Sink 类型
 * @param config Sink 配置
 * @retval std::shared_ptr<spdlog::sinks::sink> 创建的 Sink 指针
 */
std::shared_ptr<spdlog::sinks::sink> LogManager::create_sink(const SinkConfig& config) {
    const auto type = normalize_token(config.type);
    std::shared_ptr<spdlog::sinks::sink> sink;

    if (type == "console" || type == "stdout") {
        sink = std::make_shared<spdlog::sinks::stdout_color_sink_mt>();
    } else if (type == "stderr") {
        sink = std::make_shared<spdlog::sinks::stderr_color_sink_mt>();
    } else if (type == "basic_file" || type == "file") {
        if (!config.path) throw std::invalid_argument(type + " sink requires path");
        ensure_parent_directory(*config.path);
        sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>(*config.path, true);
    } else if (type == "rotating_file") {
        if (!config.path || !config.max_size) 
            throw std::invalid_argument("rotating_file sink requires path and max_size");
        ensure_parent_directory(*config.path);
        sink = std::make_shared<spdlog::sinks::rotating_file_sink_mt>(
            *config.path,
            ConfigLoader::parse_size_string(*config.max_size),
            static_cast<size_t>(config.max_files.value_or(constants::DEFAULT_MAX_FILES)));
    } else if (type == "daily_file") {
        if (!config.path) throw std::invalid_argument("daily_file sink requires path");
        ensure_parent_directory(*config.path);
        sink = std::make_shared<spdlog::sinks::daily_file_sink_mt>(
            *config.path, config.hour.value_or(0), config.minute.value_or(0));
    } else if (type == "null" || type == "null_sink") {
        sink = std::make_shared<spdlog::sinks::null_sink_mt>();
    } else {
        throw std::invalid_argument("Unsupported sink type: " + config.type);
    }

    // 单独设置 Sink 的级别和格式（如果配置中有）
    if (config.level) sink->set_level(parse_level(*config.level));
    if (config.pattern) sink->set_pattern(*config.pattern);      

    return sink;
}

/**
 * @brief 映射日志级别字符串到枚举
 * @param level 级别字符串
 * @retval spdlog::level::level_enum 级别枚举
 */
spdlog::level::level_enum LogManager::parse_level(const std::string& level) {
    return parse_log_level(level);  
}

/**
 * @brief 映射溢出策略字符串到枚举
 * @param policy 策略字符串
 * @retval spdlog::async_overflow_policy 策略枚举
 */
spdlog::async_overflow_policy LogManager::parse_overflow_policy(const std::string& policy) {
    const auto lowered = normalize_token(policy);
    if (lowered == "block") return spdlog::async_overflow_policy::block;
    if (lowered == "overrun_oldest") return spdlog::async_overflow_policy::overrun_oldest;
    throw std::invalid_argument("Unknown async overflow policy: " + policy);
}

} // namespace lua_logger
