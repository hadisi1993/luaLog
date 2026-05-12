#pragma once

namespace lua_logger {
namespace constants {

// 缓冲区配置
constexpr size_t DEFAULT_BUFFER_SIZE = 8192;
constexpr size_t MIN_BUFFER_SIZE = 1024;
constexpr size_t MAX_BUFFER_SIZE = 65536;

// 线程池配置
constexpr size_t DEFAULT_THREAD_POOL_SIZE = 1;
constexpr size_t MIN_THREAD_POOL_SIZE = 1;
constexpr size_t MAX_THREAD_POOL_SIZE = 16;

// 日志轮转配置
constexpr size_t DEFAULT_MAX_FILES = 3;
constexpr size_t MIN_MAX_FILES = 1;
constexpr size_t MAX_MAX_FILES = 365;

// 归档配置
constexpr int DEFAULT_RETENTION_DAYS = 30;
constexpr int MIN_RETENTION_DAYS = 1;
constexpr int MAX_RETENTION_DAYS = 3650;

// 队列配置
constexpr size_t DEFAULT_QUEUE_SIZE = 8192;
constexpr size_t MAX_QUEUE_SIZE = 1024 * 1024;

}  // namespace constants
}  // namespace lua_logger
