#pragma once

#include <sol/sol.hpp>

/**
 * @namespace lua_logger
 * @brief 包含所有 Lua 绑定逻辑
 */
namespace lua_logger {

/**
 * @brief 在现有的 sol::state 中注册日志模块
 * @param lua Lua 状态机引用
 * @retval None
 */
void init_lua_bindings(sol::state& lua);

/**
 * @brief Lua 模块导出函数 (符合 require 规范)
 * @param L Lua C 状态指针
 * @retval int 返回给 Lua 的模块数量 (1)
 */
extern "C" {
#ifdef _WIN32
    __declspec(dllexport)
#endif
    int luaopen_lua_logger(lua_State* L);
}

} // namespace lua_logger
