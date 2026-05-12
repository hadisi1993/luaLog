#include "lua_logger/lua_logger.hpp"
#include "lua_logger/level_utils.hpp"
#include <stdexcept>

namespace lua_logger {

/**
 * @brief LuaLogger 构造函数实现
 * 
 * 初始化底层 spdlog 实例并缓存其名称。
 * @param logger 有效的 spdlog logger 指针
 * @retval None
 */
LuaLogger::LuaLogger(std::shared_ptr<spdlog::logger> logger)
    : logger_(std::move(logger)) {
    // 强制检查有效性，防止空指针解引用导致崩溃
    if (!logger_) {
        throw std::invalid_argument("LuaLogger requires a valid spdlog logger");
    }
    name_ = logger_->name();
}

/**
 * @brief 各级别的日志记录实现
 * 
 * 这些方法保持极薄的封装，直接透传给 spdlog 以保证最高性能。
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::trace(const std::string& msg) { logger_->trace(msg); }

/**
 * @brief 记录 DEBUG 级别日志
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::debug(const std::string& msg) { logger_->debug(msg); }

/**
 * @brief 记录 INFO 级别日志
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::info(const std::string& msg) { logger_->info(msg); }

/**
 * @brief 记录 WARN 级别日志
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::warn(const std::string& msg) { logger_->warn(msg); }

/**
 * @brief 记录 ERROR 级别日志
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::error(const std::string& msg) { logger_->error(msg); }

/**
 * @brief 记录 CRITICAL 级别日志
 * @param msg 日志消息内容
 * @retval None
 */
void LuaLogger::critical(const std::string& msg) { logger_->critical(msg); }

/**
 * @brief 动态调整日志级别
 * 
 * 转换字符串级别为 spdlog 枚举值。
 * @param level 级别名
 * @retval None
 */
void LuaLogger::set_level(const std::string& level) {
    logger_->set_level(parse_log_level(level));
}

/**
 * @brief 动态调整输出模式
 * @param pattern 格式字符串
 * @retval None
 */
void LuaLogger::set_pattern(const std::string& pattern) {
    logger_->set_pattern(pattern);
}

/**
 * @brief 显式刷新缓冲区
 * @param None
 * @retval None
 */
void LuaLogger::flush() {
    logger_->flush();
}

/**
 * @brief 获取缓存的 logger 名称
 * @param None
 * @retval std::string 名称
 */
std::string LuaLogger::name() const {
    return name_;
}

/**
 * @brief 支持 Lua 5.4 的资源自动释放/刷新
 * @param None
 * @retval None
 */
void LuaLogger::close() {
    flush();
}

} // namespace lua_logger
