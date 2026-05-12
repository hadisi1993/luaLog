#include "lua_logger/config_loader.hpp"
#include "lua_logger/constants.hpp"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <limits>
#include <optional>
#include <regex>
#include <sstream>
#include <stdexcept>
#include <unordered_set>

namespace lua_logger {
namespace {

constexpr size_t kMaxAsyncQueueSize = 1024 * 1024;

/**
 * @brief 判断是否为 2 的幂
 * spdlog 的异步队列为了优化位运算，要求深度必须是 2 的幂。
 * @param value 待检查的数值
 * @retval bool 如果是 2 的幂则返回 true，否则返回 false
 */
bool is_power_of_two(size_t value) {
    return value != 0 && (value & (value - 1)) == 0;
}

/**
 * @brief 检查字符串是否为合法的日志级别名
 * @param level 待检查的级别字符串
 * @retval bool 如果合法返回 true，否则返回 false
 */
bool is_valid_level(const std::string& level) {
    static const std::unordered_set<std::string> levels = {
        "trace", "debug", "info", "warn", "warning", "error", "err", "critical", "fatal", "off"
    };

    std::string lowered = level;
    std::transform(lowered.begin(), lowered.end(), lowered.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::tolower(ch)); });
    return levels.contains(lowered);
}

/**
 * @brief 将纯数字字符串转为 size_t，带溢出检查
 * @param value 数字字符串
 * @retval std::optional<size_t> 转换后的数值，失败返回 std::nullopt
 */
std::optional<size_t> parse_size_value(const std::string& value) {
    try {
        size_t parsed_chars = 0;
        const auto parsed = std::stoull(value, &parsed_chars);
        if (parsed_chars != value.size()) return std::nullopt;
        return static_cast<size_t>(parsed);
    } catch (...) {
        // 捕获所有异常并返回 nullopt，调用者会处理无效值
        // 常见异常：std::invalid_argument, std::out_of_range
        return std::nullopt;
    }
}

/**
 * @brief 判断 Sink 类型是否涉及文件操作
 * @param type Sink 类型字符串
 * @retval bool 如果是文件类型返回 true，否则返回 false
 */
bool is_file_sink(const std::string& type) {
    return type == "basic_file" || type == "file" || type == "rotating_file" || type == "daily_file";
}

/**
 * @brief 格式化验证错误列表为单一字符串
 * @param errors 错误消息列表
 * @retval std::string 格式化后的聚合错误字符串
 */
std::string join_errors(const std::vector<std::string>& errors) {
    std::ostringstream oss;
    oss << "Config validation failed:";
    for (const auto& error : errors) {
        oss << "\n  - " << error;
    }
    return oss.str();
}

} // namespace

/**
 * @brief 从 JSON 文件读取配置
 * @param filepath 文件路径
 * @retval GlobalConfig 解析后的全局配置结构
 */
GlobalConfig ConfigLoader::load_from_file(const std::string& filepath) {
    std::ifstream file(filepath);
    if (!file.is_open()) {
        throw std::runtime_error("Failed to open config file: " + filepath);
    }

    nlohmann::json json;
    try {
        file >> json;
    } catch (const nlohmann::json::exception& ex) {
        throw std::runtime_error("JSON parse error in " + filepath + ": " + ex.what());
    }

    return load_from_json_string(json.dump());
}

/**
 * @brief 解析 JSON 字符串配置
 * @param json_str JSON 内容
 * @retval GlobalConfig 解析后的全局配置结构
 */
GlobalConfig ConfigLoader::load_from_json_string(const std::string& json_str) {
    nlohmann::json json;
    try {
        json = nlohmann::json::parse(json_str);
    } catch (const nlohmann::json::exception& ex) {
        throw std::runtime_error(std::string("JSON parse error: ") + ex.what());
    }

    GlobalConfig config;

    // 1. 解析异步配置
    if (json.contains("async")) {
        const auto& async = json.at("async");
        config.async.enabled = async.value("enabled", true);
        config.async.queue_size = async.value("queue_size", constants::DEFAULT_QUEUE_SIZE);
        config.async.thread_count = async.value("thread_count", constants::DEFAULT_THREAD_POOL_SIZE);
        config.async.overflow_policy = async.value("overflow_policy", "block");
    }

    // 2. 解析各 Logger 配置
    if (json.contains("loggers")) {
        if (!json.at("loggers").is_array()) {
            throw std::runtime_error("'loggers' must be an array");
        }
        for (const auto& logger_json : json.at("loggers")) {
            LoggerConfig logger;
            parse_logger_config(logger_json, logger);
            config.loggers.push_back(std::move(logger));
        }
    }

    // 3. 解析归档配置 (可选)
    if (json.contains("archive")) {
        const auto& archive = json.at("archive");
        config.archive.enabled = archive.value("enabled", false);
        config.archive.retention_days = archive.value("retention_days", constants::DEFAULT_RETENTION_DAYS);
        config.archive.compress = archive.value("compress", true);
        config.archive.archive_dir = archive.value("archive_dir", "logs/archive");
    }

    // 4. 应用环境变量覆盖 (优先级高于 JSON)
    apply_env_overrides(config);

    // 5. 校验配置
    auto errors = validate(config);
    if (!errors.empty()) {
        throw std::runtime_error(join_errors(errors));
    }

    return config;
}

/**
 * @brief 验证配置结构的合法性
 * @param config 配置对象
 * @retval std::vector<std::string> 错误列表（为空则校验通过）
 */
std::vector<std::string> ConfigLoader::validate(const GlobalConfig& config) {
    std::vector<std::string> errors;

    if (config.async.enabled) {
        if (!is_power_of_two(config.async.queue_size)) {
            errors.push_back("async.queue_size must be a non-zero power of 2");
        }
        if (config.async.queue_size > kMaxAsyncQueueSize) {
            errors.push_back("async.queue_size too large (max 1MB of slots)");
        }
        if (config.async.thread_count < constants::MIN_THREAD_POOL_SIZE ||
            config.async.thread_count > constants::MAX_THREAD_POOL_SIZE) {
            errors.push_back("async.thread_count must be between 1 and 16");
        }
        if (config.async.overflow_policy != "block" &&
            config.async.overflow_policy != "overrun_oldest") {
            errors.push_back("async.overflow_policy must be 'block' or 'overrun_oldest'");
        }
    }

    std::unordered_set<std::string> names;
    for (const auto& logger : config.loggers) {
        if (logger.name.empty()) {
            errors.push_back("Logger name cannot be empty");
        } else if (!names.insert(logger.name).second) {
            errors.push_back("Duplicate logger name: " + logger.name);
        }

        if (!is_valid_level(logger.level)) {
            errors.push_back("Logger '" + logger.name + "' has invalid level: " + logger.level);
        }

        if (logger.sinks.empty()) {
            errors.push_back("Logger '" + logger.name + "' must have at least one sink");
        }

        for (const auto& sink : logger.sinks) {
            if (sink.type.empty()) {
                errors.push_back("Logger '" + logger.name + "' has a sink with empty type");
            }

            if (sink.level && !is_valid_level(*sink.level)) {
                errors.push_back("Logger '" + logger.name + "' has sink with invalid level: " + *sink.level);   
            }

            if (is_file_sink(sink.type) && (!sink.path || sink.path->empty())) {
                errors.push_back("Sink type '" + sink.type + "' requires 'path'");
            }

            if (sink.type == "rotating_file") {
                if (!sink.max_size) {
                    errors.push_back("rotating_file sink requires 'max_size'");
                } else {
                    // 验证 max_size 字符串格式是否有效
                    try {
                        parse_size_string(*sink.max_size);
                    } catch (const std::invalid_argument&) {
                        errors.push_back("invalid max_size: " + *sink.max_size);
                    }
                }
                if (!sink.max_files || *sink.max_files <= 0) {
                    errors.push_back("rotating_file sink requires positive 'max_files'");
                }
            }
        }
    }

    // 验证归档配置（无论是否启用，配置值都必须合法）
    if (config.archive.retention_days < 0) {
        errors.push_back("archive.retention_days must be non-negative");
    }

    return errors;
}

/**
 * @brief 解析文件大小字符串
 * @param size_str 类似 "10MB", "1GB" 的字符串
 * @retval size_t 对应的字节数
 */
size_t ConfigLoader::parse_size_string(const std::string& size_str) {
    static const std::regex pattern(R"(^\s*(\d+)\s*([KMG]?B?)?\s*$)", std::regex::icase);
    std::smatch match;
    if (!std::regex_match(size_str, match, pattern)) {
        throw std::invalid_argument("Invalid size string: " + size_str);
    }

    auto value = static_cast<size_t>(std::stoull(match[1].str()));
    std::string unit = match[2].matched ? match[2].str() : "";
    std::transform(unit.begin(), unit.end(), unit.begin(),
                   [](unsigned char ch) { return static_cast<char>(std::toupper(ch)); });

    if (unit == "K" || unit == "KB") return value * 1024ULL;
    if (unit == "M" || unit == "MB") return value * 1024ULL * 1024ULL;
    if (unit == "G" || unit == "GB") return value * 1024ULL * 1024ULL * 1024ULL;
    return value;
}

/**
 * @brief 解析单个 Sink JSON
 * @param json JSON 对象
 * @param sink 输出配置结构
 * @retval None
 */
void ConfigLoader::parse_sink_config(const nlohmann::json& json, SinkConfig& sink) {
    sink.type = json.at("type").get<std::string>();
    if (json.contains("path")) sink.path = json.at("path").get<std::string>();
    if (json.contains("level")) sink.level = json.at("level").get<std::string>();
    if (json.contains("max_size")) sink.max_size = json.at("max_size").get<std::string>();
    if (json.contains("max_files")) sink.max_files = json.at("max_files").get<int>();
    if (json.contains("hour")) sink.hour = json.at("hour").get<int>();
    if (json.contains("minute")) sink.minute = json.at("minute").get<int>();
    if (json.contains("pattern")) sink.pattern = json.at("pattern").get<std::string>();
}

/**
 * @brief 解析单个 Logger JSON
 * @param json JSON 对象
 * @param logger 输出配置结构
 * @retval None
 */
void ConfigLoader::parse_logger_config(const nlohmann::json& json, LoggerConfig& logger) {
    logger.name = json.at("name").get<std::string>();
    logger.level = json.value("level", "info");
    logger.pattern = json.value("pattern", "[%Y-%m-%d %T.%e] [%l] %v");
    logger.async = json.value("async", true);

    if (json.contains("sinks")) {
        for (const auto& sink_json : json.at("sinks")) {
            SinkConfig sink;
            parse_sink_config(sink_json, sink);
            logger.sinks.push_back(std::move(sink));
        }
    }
}

/**
 * @brief 读取环境变量并重写配置
 * @param config 待修改的配置结构
 * @retval None
 */
void ConfigLoader::apply_env_overrides(GlobalConfig& config) {
    if (const char* q_size = std::getenv("LUA_LOG_QUEUE_SIZE")) {
        if (const auto parsed = parse_size_value(q_size)) config.async.queue_size = *parsed;
    }

    if (const char* t_count = std::getenv("LUA_LOG_THREAD_COUNT")) {
        if (const auto parsed = parse_size_value(t_count)) config.async.thread_count = *parsed;
    }

    if (const char* g_level = std::getenv("LUA_LOG_LEVEL")) {
        for (auto& logger : config.loggers) logger.level = g_level;
    }

    if (const char* log_dir = std::getenv("LUA_LOG_DIR")) {
        for (auto& logger : config.loggers) {
            for (auto& sink : logger.sinks) {
                if (sink.path) {
                    sink.path = (std::filesystem::path(log_dir) /
                                 std::filesystem::path(*sink.path).filename()).string();
                }
            }
        }
    }
}

} // namespace lua_logger
