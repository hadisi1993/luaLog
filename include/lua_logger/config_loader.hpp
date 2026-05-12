#pragma once

#include <string>
#include <vector>
#include <optional>
#include <nlohmann/json.hpp>

namespace lua_logger {

/**
 * @struct SinkConfig
 * @brief 日志输出目的地的详细配置
 */
struct SinkConfig {
    std::string type;                    ///< 类型 (console, file, rotating_file, daily_file, null)
    std::optional<std::string> path;     ///< 输出路径
    std::optional<std::string> level;    ///< 独立过滤级别
    std::optional<std::string> max_size; ///< 滚动大小
    std::optional<int> max_files;        ///< 滚动文件数
    std::optional<int> hour;             ///< 每日滚动小时
    std::optional<int> minute;           ///< 每日滚动分钟
    std::optional<std::string> pattern;  ///< 独立格式
};

/**
 * @struct LoggerConfig
 * @brief 日志实例的完整配置
 */
struct LoggerConfig {
    std::string name;                    ///< 名称
    std::string level = "info";          ///< 级别
    std::string pattern = "[%Y-%m-%d %T.%e] [%l] %v"; ///< 格式
    bool async = true;                   ///< 异步开关
    std::vector<SinkConfig> sinks;       ///< Sink 列表
};

/**
 * @struct AsyncConfig
 * @brief 全局异步引擎配置
 */
struct AsyncConfig {
    bool enabled = true;
    size_t queue_size = 8192;
    size_t thread_count = 1;
    std::string overflow_policy = "block";
};

/**
 * @struct ArchiveConfig
 * @brief 日志归档配置
 */
struct ArchiveConfig {
    bool enabled = false;
    int retention_days = 30;
    bool compress = true;
    std::string archive_dir = "logs/archive";
};

/**
 * @struct GlobalConfig
 * @brief 整个项目的全局配置根结构
 */
struct GlobalConfig {
    AsyncConfig async;
    std::vector<LoggerConfig> loggers;
    ArchiveConfig archive;
};

/**
 * @class ConfigLoader
 * @brief 负责从不同数据源加载并解析日志配置
 */
class ConfigLoader {
public:
    /**
     * @brief 从 JSON 文件读取配置
     * @param filepath 文件路径
     * @retval GlobalConfig 解析后的全局配置结构
     */
    static GlobalConfig load_from_file(const std::string& filepath);

    /**
     * @brief 解析 JSON 字符串配置
     * @param json_str JSON 内容
     * @retval GlobalConfig 解析后的全局配置结构
     */
    static GlobalConfig load_from_json_string(const std::string& json_str);

    /**
     * @brief 验证配置结构的合法性
     * @param config 配置对象
     * @retval std::vector<std::string> 错误列表（为空则校验通过）
     */
    static std::vector<std::string> validate(const GlobalConfig& config);

    /**
     * @brief 解析文件大小字符串
     * @param size_str 类似 "10MB", "1GB" 的字符串
     * @retval size_t 对应的字节数
     */
    static size_t parse_size_string(const std::string& size_str);

private:
    /**
     * @brief 解析单个 Sink JSON
     * @param j JSON 对象
     * @param sink 输出配置结构
     * @retval None
     */
    static void parse_sink_config(const nlohmann::json& j, SinkConfig& sink);
    
    /**
     * @brief 解析单个 Logger JSON
     * @param j JSON 对象
     * @param logger 输出配置结构
     * @retval None
     */
    static void parse_logger_config(const nlohmann::json& j, LoggerConfig& logger);
    
    /**
     * @brief 读取环境变量并重写配置
     * @param config 待修改的配置结构
     * @retval None
     */
    static void apply_env_overrides(GlobalConfig& config);
};

} // namespace lua_logger
