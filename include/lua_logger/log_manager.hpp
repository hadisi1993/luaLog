#pragma once

#include "lua_logger.hpp"
#include "config_loader.hpp"
#include "constants.hpp"
#include <memory>
#include <string>
#include <unordered_map>
#include <shared_mutex>
#include <spdlog/spdlog.h>
#include <spdlog/async.h>

namespace lua_logger {

/**
 * @class LogManager
 * @brief 全局日志管理器，负责 Logger 的单例管理、异步初始化及配置驱动创建
 */
class LogManager {
public:
    /**
     * @brief 获取 LogManager 的全局单例
     * @param None
     * @retval LogManager& 管理器单例引用
     */
    static LogManager& get_instance();

    /**
     * @brief 禁止拷贝与移动
     */
    LogManager(const LogManager&) = delete;
    LogManager& operator=(const LogManager&) = delete;
    LogManager(LogManager&&) = delete;
    LogManager& operator=(LogManager&&) = delete;

    /**
     * @brief 初始化异步日志线程池及配置
     * @param queue_size 异步消息队列深度（建议为 2 的幂）
     * @param thread_count 后台处理线程数
     * @param overflow_policy 队列满时的处理策略 ("block" 或 "overrun_oldest")
     * @retval None
     */
    void init_async(size_t queue_size = constants::DEFAULT_QUEUE_SIZE,
                   size_t thread_count = constants::DEFAULT_THREAD_POOL_SIZE,
                   const std::string& overflow_policy = "block");

    /**
     * @brief 获取现有 Logger 或根据配置创建新 Logger
     * @param name Logger 的唯一名称标识
     * @param config 创建新实例时的配置参数
     * @retval LuaLogger 封装好的日志对象
     */
    LuaLogger get_or_create(const std::string& name, const LoggerConfig& config);

    /**
     * @brief 根据配置显式创建 Logger
     * @param config 详细的 Logger 配置结构体
     * @retval LuaLogger 封装好的日志对象
     */
    LuaLogger create_logger(const LoggerConfig& config);

    /**
     * @brief 根据名称查找已注册的底层 spdlog logger
     * @param name Logger 名称
     * @retval std::shared_ptr<spdlog::logger> 找到的指针，不存在则返回 nullptr
     */
    std::shared_ptr<spdlog::logger> get_logger(const std::string& name);

    /**
     * @brief 从管理器中移除指定的 Logger 并刷新其数据
     * @param name 要移除的 Logger 名称
     * @retval None
     */
    void remove_logger(const std::string& name);

    /**
     * @brief 彻底关闭管理器，安全刷新并释放所有日志资源
     * @param None
     * @retval None
     */
    void shutdown();

    /**
     * @brief 强制刷新当前注册表中所有 Logger 的缓冲区
     * @param None
     * @retval None
     */
    void flush_all();

    /**
     * @brief 检查异步处理环境是否已初始化
     * @param None
     * @retval bool true 表示线程池已就绪
     */
    bool is_async_initialized() const;

private:
    /**
     * @brief 私有构造函数
     */
    LogManager() = default;
    
    /**
     * @brief 析构函数，负责自动清理
     */
    ~LogManager();

    /**
     * @brief 无锁创建逻辑（内部私有）
     * @param config Logger 配置
     * @retval LuaLogger 日志对象
     */
    LuaLogger create_logger_unlocked(const LoggerConfig& config);

    /**
     * @brief 根据配置实例化 spdlog Sink
     * @param config Sink 具体参数
     * @retval std::shared_ptr<spdlog::sinks::sink> 创建好的 Sink 指针
     */
    std::shared_ptr<spdlog::sinks::sink> create_sink(const SinkConfig& config);

    /**
     * @brief 字符串级别转换
     * @param level 级别名
     * @retval spdlog::level::level_enum 枚举值
     */
    spdlog::level::level_enum parse_level(const std::string& level);

    /**
     * @brief 字符串策略转换
     * @param policy 策略名
     * @retval spdlog::async_overflow_policy 枚举值
     */
    spdlog::async_overflow_policy parse_overflow_policy(const std::string& policy);

    std::unordered_map<std::string, std::shared_ptr<spdlog::logger>> logger_registry_;
    mutable std::shared_mutex registry_mutex_;
    std::shared_ptr<spdlog::details::thread_pool> thread_pool_;

    bool async_initialized_ = false;
    size_t queue_size_ = constants::DEFAULT_QUEUE_SIZE;
    size_t thread_count_ = constants::DEFAULT_THREAD_POOL_SIZE;
    spdlog::async_overflow_policy overflow_policy_ = spdlog::async_overflow_policy::block;
};

} // namespace lua_logger
