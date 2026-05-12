#include "lua_logger/lua_bindings.hpp"
#include "lua_logger/config_loader.hpp"
#include "lua_logger/log_manager.hpp"

#include <sstream>
#include <stdexcept>
#include <vector>

namespace lua_logger {
namespace {

/**
 * @brief 实现 Lua 风格的消息格式化
 * 
 * 模拟 Lua 的 logger:info("fmt", arg1, arg2) 行为。
 * 内部优先使用 Lua 的 string.format 进行处理，以保证占位符行为与 Lua 原生一致。
 * 如果格式化失败，则采取备选方案：将所有参数用 tostring 转换并拼接。
 * @param state Lua 环境状态
 * @param format 格式化字符串
 * @param args 变长参数
 * @retval std::string 格式化后的结果
 */
std::string format_lua_message(sol::this_state state,
                               const std::string& format,
                               sol::variadic_args args) {
    if (args.begin() == args.end()) {
        return format;
    }

    sol::state_view lua(state);
    std::vector<sol::object> values;
    for (auto arg : args) {
        values.push_back(arg);
    }

    // 尝试调用 Lua 的 string.format
    sol::protected_function string_format = lua["string"]["format"];
    sol::protected_function_result result = string_format(format, sol::as_args(values));
    if (result.valid()) {
        return result.get<std::string>();
    }

    // 备选方案：简单的字符串拼接
    sol::protected_function tostring = lua["tostring"];
    std::ostringstream fallback;
    fallback << format;
    for (const auto& value : values) {
        sol::protected_function_result text = tostring(value);
        fallback << " " << (text.valid() ? text.get<std::string>() : "<unprintable>");
    }
    return fallback.str();
}

/**
 * @brief 将 Lua Table 转换为 SinkConfig 结构体
 * @param table Lua 表对象
 * @retval SinkConfig 转换后的配置
 */
SinkConfig sink_from_table(const sol::table& table) {
    SinkConfig sink;
    sink.type = table.get_or<std::string>("type", "console");
    if (auto value = table["path"]; value.valid()) sink.path = value.get<std::string>();
    if (auto value = table["level"]; value.valid()) sink.level = value.get<std::string>();
    if (auto value = table["max_size"]; value.valid()) sink.max_size = value.get<std::string>();
    if (auto value = table["max_files"]; value.valid()) sink.max_files = value.get<int>();
    if (auto value = table["hour"]; value.valid()) sink.hour = value.get<int>();
    if (auto value = table["minute"]; value.valid()) sink.minute = value.get<int>();
    if (auto value = table["pattern"]; value.valid()) sink.pattern = value.get<std::string>();
    return sink;
}

/**
 * @brief 将 Lua Table 转换为 LoggerConfig 结构体
 * @param table Lua 表对象
 * @retval LoggerConfig 转换后的配置
 */
LoggerConfig logger_from_table(const sol::table& table) {
    LoggerConfig config;
    config.name = table.get_or<std::string>("name", "");
    config.level = table.get_or<std::string>("level", "info");
    config.pattern = table.get_or<std::string>("pattern", "[%Y-%m-%d %T.%e] [%l] %v");
    config.async = table.get_or("async", true);

    sol::object sinks_object = table["sinks"];
    if (sinks_object.valid() && sinks_object.is<sol::table>()) {
        sol::table sinks = sinks_object.as<sol::table>();
        for (const auto& item : sinks) {
            if (item.second.is<sol::table>()) {
                config.sinks.push_back(sink_from_table(item.second.as<sol::table>()));
            }
        }
    }
    return config;
}

/**
 * @brief 构建并返回 Lua 模块 table
 * @param state Lua 环境状态
 * @retval sol::table Lua 模块对象
 */
sol::table make_module(sol::this_state state) {
    sol::state_view lua(state);
    sol::table module = lua.create_table();

    // 1. 注册 LuaLogger 类型
    module.new_usertype<LuaLogger>(
        "Logger",
        sol::no_constructor, // 禁止直接 new
        "trace", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {   
            logger.trace(format_lua_message(ts, msg, args));
        },
        "debug", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {   
            logger.debug(format_lua_message(ts, msg, args));
        },
        "info", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {    
            logger.info(format_lua_message(ts, msg, args));
        },
        "warn", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {    
            logger.warn(format_lua_message(ts, msg, args));
        },
        "error", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {   
            logger.error(format_lua_message(ts, msg, args));
        },
        "critical", [](LuaLogger& logger, sol::this_state ts, const std::string& msg, sol::variadic_args args) {
            logger.critical(format_lua_message(ts, msg, args));
        },
        "set_level", &LuaLogger::set_level,
        "set_pattern", &LuaLogger::set_pattern,
        "flush", &LuaLogger::flush,
        "name", &LuaLogger::name,
        "__close", &LuaLogger::close);

    // 2. 注册模块级工厂函数
    module.set_function("init_async", [](size_t queue_size, size_t thread_count,
                                          sol::optional<std::string> overflow_policy) {
        try {
            LogManager::get_instance().init_async(queue_size, thread_count, overflow_policy.value_or("block"));
        } catch (const std::exception& ex) {
            throw std::runtime_error(std::string("Failed to initialize async logging: ") + ex.what());
        }
    });

    module.set_function("create", [](const sol::table& table) {
        try {
            auto config = logger_from_table(table);
            return LogManager::get_instance().create_logger(config);
        } catch (const std::exception& ex) {
            throw std::runtime_error(std::string("Failed to create logger: ") + ex.what());
        }
    });

    module.set_function("get_logger", [](const std::string& name) {
        auto logger = LogManager::get_instance().get_logger(name);
        if (!logger) throw std::runtime_error("Logger not found: " + name);
        return LuaLogger(logger);
    });

    module.set_function("remove_logger", [](const std::string& name) {
        LogManager::get_instance().remove_logger(name);
    });

    module.set_function("flush_all", [] {
        LogManager::get_instance().flush_all();
    });

    module.set_function("shutdown", [] {
        LogManager::get_instance().shutdown();
    });

    // 3. 配置加载与验证
    module.set_function("load_config", [](const std::string& filepath) {
        try {
            auto config = ConfigLoader::load_from_file(filepath);
            if (config.async.enabled) {
                LogManager::get_instance().init_async(
                    config.async.queue_size, config.async.thread_count, config.async.overflow_policy);
            }
            for (const auto& logger_config : config.loggers) {
                LogManager::get_instance().create_logger(logger_config);
            }
            return true;
        } catch (const std::exception& ex) {
            throw std::runtime_error(std::string("Failed to load config: ") + ex.what());
        }
    });

    module.set_function("validate_config", [](sol::this_state ts, const std::string& filepath) -> sol::object {
        sol::state_view lua(ts);
        try {
            auto config = ConfigLoader::load_from_file(filepath);
            auto errors = ConfigLoader::validate(config);
            if (errors.empty()) return sol::make_object(lua, true);
            return sol::make_object(lua, errors);
        } catch (const std::exception& ex) {
            return sol::make_object(lua, std::vector<std::string>{ex.what()});
        }
    });

    return module;
}

} // namespace

/**
 * @brief 初始化 C++ 程序内嵌的 Lua 绑定
 * @param lua sol::state 引用
 * @retval None
 */
void init_lua_bindings(sol::state& lua) {
    lua["lua_logger"] = make_module(lua.lua_state());
}

/**
 * @brief Lua 模块导出函数
 * @param L Lua C 状态指针
 * @retval int 返回值数量
 */
extern "C" int luaopen_lua_logger(lua_State* L) {
    sol::state_view lua(L);
    sol::table module = make_module(L);
    module.push();
    return 1;
}

} // namespace lua_logger
