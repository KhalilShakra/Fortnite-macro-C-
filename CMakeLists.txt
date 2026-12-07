cmake_minimum_required(VERSION 3.20)
project(MacroPro LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

# ---- Fetch nlohmann/json (header-only) ------------------------------------
include(FetchContent)
FetchContent_Declare(
    nlohmann_json
    URL      https://github.com/nlohmann/json/releases/download/v3.11.3/json.tar.xz
    URL_HASH SHA256=d6c65aca6b1ed68e7a182f4757257b107ae403032760ed6ef121c9d55e81757d
)
FetchContent_MakeAvailable(nlohmann_json)

# ---- Sources ---------------------------------------------------------------
set(SOURCES
    src/main.cpp
    src/ConfigManager.cpp
    src/TimingController.cpp
    src/Utils.cpp
    src/InputHandler.cpp
    src/HookManager.cpp
    src/MacroEngine.cpp
    src/MainWindow.cpp
)

add_executable(MacroPro WIN32 ${SOURCES})

# Request administrator elevation via the linker manifest.
# Required to send inputs to games elevated by EAC (e.g. Fortnite).
if(MSVC)
    target_link_options(MacroPro PRIVATE
        "/MANIFESTUAC:level='requireAdministrator' uiAccess='false'"
    )
endif()

target_include_directories(MacroPro PRIVATE include)

target_link_libraries(MacroPro PRIVATE
    nlohmann_json::nlohmann_json
    user32
    kernel32
    comctl32
    gdi32
    shell32
    comdlg32
    winmm
)

# ---- MSVC / Clang-cl settings ----------------------------------------------
if(MSVC)
    target_compile_options(MacroPro PRIVATE /W4 /WX- /MP /utf-8)
    # Subsystem already set by WIN32 keyword on add_executable
endif()

# ---- Definitions -----------------------------------------------------------
target_compile_definitions(MacroPro PRIVATE
    WIN32_LEAN_AND_MEAN
    NOMINMAX
    _CRT_SECURE_NO_WARNINGS
)
