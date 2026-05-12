local log = require("lua_logger")

local validation = log.validate_config("config/logging.json")
if validation ~= true then
    for _, err in ipairs(validation) do
        io.stderr:write(err .. "\n")
    end
    os.exit(1)
end

log.load_config("config/logging.json")

local app = log.get_logger("app")
local audit = log.get_logger("audit")

do
    local logger <close> = app
    logger:info("Lua example started: %s", os.date("%Y-%m-%d %H:%M:%S"))
    logger:warn("formatted warning with number=%d", 42)
end

audit:info("audit event: %s", "example_complete")
log.flush_all()
