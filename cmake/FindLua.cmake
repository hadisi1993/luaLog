# FindLua.cmake - Find Lua library
# This module defines:
#  LUA_FOUND - system has Lua
#  LUA_INCLUDE_DIR - the Lua include directory
#  LUA_LIBRARIES - Link these to use Lua
#  LUA_VERSION_STRING - the version of Lua found

find_path(LUA_INCLUDE_DIR lua.h
    HINTS
        ENV LUA_DIR
    PATH_SUFFIXES
        include/lua54
        include/lua5.4
        include/lua
        include
)

find_library(LUA_LIBRARY
    NAMES lua54 lua5.4 lua
    HINTS
        ENV LUA_DIR
    PATH_SUFFIXES
        lib
)

if(LUA_INCLUDE_DIR AND EXISTS "${LUA_INCLUDE_DIR}/lua.h")
    file(STRINGS "${LUA_INCLUDE_DIR}/lua.h" LUA_VERSION_MAJOR_LINE REGEX "^#define[ \t]+LUA_VERSION_MAJOR[ \t]+\"[0-9]+\"")
    file(STRINGS "${LUA_INCLUDE_DIR}/lua.h" LUA_VERSION_MINOR_LINE REGEX "^#define[ \t]+LUA_VERSION_MINOR[ \t]+\"[0-9]+\"")
    string(REGEX REPLACE "^#define[ \t]+LUA_VERSION_MAJOR[ \t]+\"([0-9]+)\".*" "\\1" LUA_VERSION_MAJOR "${LUA_VERSION_MAJOR_LINE}")
    string(REGEX REPLACE "^#define[ \t]+LUA_VERSION_MINOR[ \t]+\"([0-9]+)\".*" "\\1" LUA_VERSION_MINOR "${LUA_VERSION_MINOR_LINE}")
    set(LUA_VERSION_STRING "${LUA_VERSION_MAJOR}.${LUA_VERSION_MINOR}")
endif()

include(FindPackageHandleStandardArgs)
find_package_handle_standard_args(Lua
    REQUIRED_VARS LUA_LIBRARY LUA_INCLUDE_DIR
    VERSION_VAR LUA_VERSION_STRING
)

if(LUA_FOUND)
    set(LUA_LIBRARIES ${LUA_LIBRARY})
    set(LUA_INCLUDE_DIRS ${LUA_INCLUDE_DIR})
endif()

mark_as_advanced(LUA_INCLUDE_DIR LUA_LIBRARY)
