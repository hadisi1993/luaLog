#pragma once

#include <memory>
#include <string>
#include <spdlog/spdlog.h>

/**
 * @namespace lua_logger
 * @brief 核心日志封装命名空间，提供 Lua 与 spdlog 之间的桥梁
 */
namespace lua_logger {

/**
 * @class LuaLogger
 * @brief 暴露给 Lua 的日志记录器类
 * 
 * 该类是对 spdlog::logger 的轻量级封装，提供了符合 Lua 使用习惯的接口。
 * 支持 Lua 5.4 的 <close> 特性，确保日志在作用域结束时自动刷新。
 */
class LuaLogger {
public:
    /**
     * @brief 构造函数
     * @param logger 关联的 spdlog logger 实例
     * @retval None
     * @throw std::invalid_argument 如果传入的 logger 为空
     */
    explicit LuaLogger(std::shared_ptr<spdlog::logger> logger);
    
    /**
     * @brief 默认析构函数
     * @param None
     * @retval None
     */
    ~LuaLogger() = default;

    /**
     * @brief 禁止拷贝构造
     */
    LuaLogger(const LuaLogger&) = delete;
    
    /**
     * @brief 禁止赋值操作
     */
    LuaLogger& operator=(const LuaLogger&) = delete;
    
    /**
     * @brief 允许移动构造
     */
    LuaLogger(LuaLogger&&) = default;
    
    /**
     * @brief 允许移动赋值
     */
    LuaLogger& operator=(LuaLogger&&) = default;

    /**
     * @brief 记录 TRACE 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void trace(const std::string& msg);
    
    /**
     * @brief 记录 DEBUG 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void debug(const std::string& msg);
    
    /**
     * @brief 记录 INFO 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void info(const std::string& msg);
    
    /**
     * @brief 记录 WARN 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void warn(const std::string& msg);
    
    /**
     * @brief 记录 ERROR 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void error(const std::string& msg);
    
    /**
     * @brief 记录 CRITICAL 级别日志
     * @param msg 日志消息内容
     * @retval None
     */
    void critical(const std::string& msg);

    /**
     * @brief 动态设置该实例的日志过滤级别
     * @param level 级别名称 (如 "trace", "debug", "info", "warn", "error", "critical", "off")
     * @retval None
     */
    void set_level(const std::string& level);

    /**
     * @brief 设置该实例的日志输出格式模板
     * @param pattern spdlog 格式字符串（参考 spdlog wiki）
     * @retval None
     */
    void set_pattern(const std::string& pattern);

    /**
     * @brief 强制将缓冲区日志刷新至目的地
     * @param None
     * @retval None
     */
    void flush();

    /**
     * @brief 获取 Logger 的名称
     * @param None
     * @retval std::string Logger 的标识名
     */
    std::string name() const;

    /**
     * @brief Lua 5.4 __close 元方法支持
     * @param None
     * @retval None
     */
    void close();

    /**
     * @brief 获取底层绑定的 spdlog logger
     * @param None
     * @retval std::shared_ptr<spdlog::logger> 底层 logger 的共享指针
     */
    std::shared_ptr<spdlog::logger> get_logger() const { return logger_; }

private:
    std::shared_ptr<spdlog::logger> logger_; ///< 底层持有的 spdlog 实例
    std::string name_;                       ///< 缓存的 logger 名称
};

} // namespace lua_logger
