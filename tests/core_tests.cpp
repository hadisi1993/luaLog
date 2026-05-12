#include "lua_logger/config_loader.hpp"
#include "lua_logger/log_manager.hpp"

#include <cassert>
#include <stdexcept>
#include <string>
#include <thread>
#include <utility>
#include <vector>

namespace {

void assert_config_rejected(const std::string& json, const std::string& expected_text) {
    try {
        (void)lua_logger::ConfigLoader::load_from_json_string(json);
        assert(false && "Expected config to be rejected");
    } catch (const std::runtime_error& ex) {
        assert(std::string(ex.what()).find(expected_text) != std::string::npos);
    }
}

lua_logger::LoggerConfig null_logger_config(std::string name) {
    lua_logger::LoggerConfig config;
    config.name = std::move(name);
    config.async = false;
    config.sinks.push_back(lua_logger::SinkConfig{.type = "null_sink"});
    return config;
}

} // namespace

int main() {
    auto bytes = lua_logger::ConfigLoader::parse_size_string("10MB");
    assert(bytes == 10ULL * 1024ULL * 1024ULL);

    auto config = lua_logger::ConfigLoader::load_from_json_string(R"json(
        {
          "async": {"enabled": true, "queue_size": 1024, "thread_count": 1},
          "loggers": [
            {
              "name": "test",
              "level": "trace",
              "async": false,
              "sinks": [{"type": "null_sink"}]
            }
          ]
        }
    )json");

    assert(config.loggers.size() == 1);
    assert(config.loggers.front().name == "test");

    auto logger = lua_logger::LogManager::get_instance().create_logger(config.loggers.front());
    logger.info("test message");
    logger.flush();

    auto same_logger = lua_logger::LogManager::get_instance().get_or_create("test", config.loggers.front());
    assert(same_logger.name() == "test");

    assert_config_rejected(R"json(
        {
          "async": {"enabled": true, "queue_size": 2097152, "thread_count": 1},
          "loggers": [{"name": "bad", "sinks": [{"type": "null_sink"}]}]
        }
    )json", "async.queue_size too large");

    assert_config_rejected(R"json(
        {
          "archive": {"retention_days": -1},
          "loggers": [{"name": "bad", "sinks": [{"type": "null_sink"}]}]
        }
    )json", "archive.retention_days must be non-negative");

    assert_config_rejected(R"json(
        {
          "loggers": [
            {
              "name": "bad",
              "sinks": [
                {"type": "rotating_file", "path": "logs/bad.log", "max_size": "many", "max_files": 1}
              ]
            }
          ]
        }
    )json", "invalid max_size");

    auto concurrent_config = null_logger_config("concurrent");
    std::vector<std::thread> threads;
    for (int i = 0; i < 16; ++i) {
        threads.emplace_back([&concurrent_config] {
            auto logger = lua_logger::LogManager::get_instance().get_or_create("concurrent", concurrent_config);
            logger.info("concurrent create");
        });
    }
    for (auto& thread : threads) {
        thread.join();
    }
    assert(lua_logger::LogManager::get_instance().get_logger("concurrent") != nullptr);

    lua_logger::LogManager::get_instance().remove_logger("concurrent");
    assert(lua_logger::LogManager::get_instance().get_logger("concurrent") == nullptr);

    lua_logger::LogManager::get_instance().shutdown();
    return 0;
}
