#include "lua_logger/config_loader.hpp"
#include "lua_logger/log_manager.hpp"

int main() {
    auto config = lua_logger::ConfigLoader::load_from_file("config/logging.json");
    if (config.async.enabled) {
        lua_logger::LogManager::get_instance().init_async(
            config.async.queue_size,
            config.async.thread_count,
            config.async.overflow_policy);
    }

    for (const auto& logger_config : config.loggers) {
        lua_logger::LogManager::get_instance().create_logger(logger_config);
    }

    auto app = lua_logger::LogManager::get_instance().get_logger("app");
    if (app) {
        app->info("lua_logger C++ example started");
        app->warn("this line is written through the configured sinks");
        app->flush();
    }

    lua_logger::LogManager::get_instance().shutdown();
    return 0;
}
