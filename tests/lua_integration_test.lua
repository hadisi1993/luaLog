local path_sep = package.config:sub(1, 1)
local is_windows = path_sep == "\\"

local function join(...)
    local parts = {...}
    return table.concat(parts, path_sep)
end

local function dirname(path)
    local normalized = path:gsub("[/\\]+$", "")
    local index = normalized:match("^.*()[/\\]")
    if not index then
        return "."
    end
    if index == 1 then
        return normalized:sub(1, 1)
    end
    return normalized:sub(1, index - 1)
end

local function file_exists(path)
    local file = io.open(path, "rb")
    if file then
        file:close()
        return true
    end
    return false
end

local function quote_path(path)
    if is_windows then
        return '"' .. path:gsub('"', '\\"') .. '"'
    end
    return "'" .. path:gsub("'", "'\\''") .. "'"
end

local function mkdir_p(path)
    local command
    if is_windows then
        command = 'if not exist ' .. quote_path(path) .. ' mkdir ' .. quote_path(path)
    else
        command = 'mkdir -p ' .. quote_path(path)
    end
    local ok = os.execute(command)
    assert(ok == true or ok == 0, "failed to create directory: " .. path)
end

local function read_file(path)
    local file = assert(io.open(path, "rb"), "failed to open file: " .. path)
    local content = file:read("*a")
    file:close()
    return content
end

local function detect_script_path()
    if type(arg) == "table" and arg[0] and arg[0] ~= "" then
        return arg[0]
    end
    local info = debug.getinfo(1, "S")
    return (info.source or ""):gsub("^@", "")
end

local function detect_build_dir(source_dir)
    if arg[1] and arg[1] ~= "" then
        return arg[1]
    end

    local candidates = {
        join(source_dir, "build"),
        join(source_dir, "cmake-build-debug"),
        join(source_dir, "cmake-build-release")
    }

    for _, candidate in ipairs(candidates) do
        if file_exists(join(candidate, "lib", "liblua_logger.so")) or
           file_exists(join(candidate, "lib", "lua_logger.dll")) or
           file_exists(join(candidate, "bin", "lua_logger.dll")) then
            return candidate
        end
    end

    error("missing build directory argument and no built lua_logger module was found under " .. source_dir)
end

local function detect_source_dir(script_dir)
    if arg[2] and arg[2] ~= "" then
        return arg[2]
    end

    local candidates = {
        dirname(script_dir),
        script_dir,
        "..",
        "."
    }

    for _, candidate in ipairs(candidates) do
        if file_exists(join(candidate, "CMakeLists.txt")) and
           file_exists(join(candidate, "config", "logging.json")) then
            return candidate
        end
    end

    error("missing source directory argument and unable to detect project root")
end

local function assert_contains(content, needle)
    assert(
        content:find(needle, 1, true),
        string.format("expected log content to contain %q, actual content:\n%s", needle, content)
    )
end

local script_dir = dirname(detect_script_path())
local source_dir = detect_source_dir(script_dir)
local build_dir = detect_build_dir(source_dir)
local runtime_dir = join(build_dir, "lua_integration_runtime")
local log_dir = join(runtime_dir, "logs")
mkdir_p(log_dir)

-- 允许 require("lua_logger") 加载 CMake 生成的共享库。
package.cpath = table.concat({
    join(build_dir, "lib", "?.so"),
    join(build_dir, "lib", "lib?.so"),
    join(build_dir, "bin", "?.dll"),
    join(build_dir, "bin", "lib?.dll"),
    join(build_dir, "lib", "?.dll"),
    join(build_dir, "lib", "lib?.dll"),
    package.cpath
}, ";")

local logger_module = require("lua_logger")

local app_log_path = join(log_dir, "lua_app.log")
local error_log_path = join(log_dir, "lua_error.log")
os.remove(app_log_path)
os.remove(error_log_path)

logger_module.init_async(1024, 1, "block")

local app = logger_module.create({
    name = "lua.integration.app",
    level = "trace",
    async = false,
    pattern = "[%l] [%n] %v",
    sinks = {
        {
            type = "basic_file",
            path = app_log_path,
            level = "trace"
        }
    }
})

local err = logger_module.create({
    name = "lua.integration.error",
    level = "debug",
    async = false,
    pattern = "[%l] [%n] %v",
    sinks = {
        {
            type = "basic_file",
            path = error_log_path,
            level = "error"
        }
    }
})

app:trace("trace message from lua")
app:debug("debug number=%d", 7)
app:info("hello %s", "lua logger")

err:warn("this warn must not be written to error sink")
err:error("error code=%d", 500)

local same_app = logger_module.get_logger("lua.integration.app")
same_app:warn("shared logger reused from lua")

do
    local scoped <close> = app
    scoped:critical("close flush marker")
end

logger_module.flush_all()

local app_content = read_file(app_log_path)
assert_contains(app_content, "trace message from lua")
assert_contains(app_content, "debug number=7")
assert_contains(app_content, "hello lua logger")
assert_contains(app_content, "shared logger reused from lua")
assert_contains(app_content, "close flush marker")

local error_content = read_file(error_log_path)
assert_contains(error_content, "error code=500")
assert(
    not error_content:find("this warn must not be written", 1, true),
    "error sink unexpectedly wrote a warn-level message:\n" .. error_content
)

local validation = logger_module.validate_config(join(source_dir, "config", "logging.json"))
assert(validation == true, "expected sample config to validate successfully")

logger_module.shutdown()
