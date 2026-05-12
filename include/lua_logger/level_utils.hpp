#pragma once

#include <algorithm>
#include <cctype>
#include <stdexcept>
#include <string>

#include <spdlog/spdlog.h>

namespace lua_logger {

/**
 * @brief 字符串小写标准化
 * @param value 输入字符串
 * @retval std::string 标准化后的字符串
 */
inline std::string normalize_token(std::string value) {
    std::transform(value.begin(), value.end(), value.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return value;
}

/**
 * @brief 解析字符串为日志级别枚举
 * @param level 级别名称 (trace, debug, info, warn, error, critical, off)
 * @retval spdlog::level::level_enum 对应的 spdlog 枚举值
 * @throw std::invalid_argument 输入未知名称时抛出
 */
inline spdlog::level::level_enum parse_log_level(const std::string& level) {
    const auto lowered = normalize_token(level);
    if (lowered == "trace") return spdlog::level::trace;
    if (lowered == "debug") return spdlog::level::debug;
    if (lowered == "info") return spdlog::level::info;
    if (lowered == "warn" || lowered == "warning") return spdlog::level::warn;
    if (lowered == "error" || lowered == "err") return spdlog::level::err;
    if (lowered == "critical" || lowered == "fatal") return spdlog::level::critical;
    if (lowered == "off") return spdlog::level::off;
    throw std::invalid_argument("Unknown log level: " + level);
}

} // namespace lua_logger
