cmake_minimum_required(VERSION 3.20)
project(sarevo_launcher CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

add_executable(SAREVO-Launcher WIN32 src/main.cpp launcher.rc)

# launcher.rc names the icon by a path relative to this folder. rc.exe is run
# from the build tree, so without this it fails with RC2135 on a clean machine.
include_directories(${CMAKE_CURRENT_SOURCE_DIR})
set(CMAKE_RC_FLAGS "${CMAKE_RC_FLAGS} -I\"${CMAKE_CURRENT_SOURCE_DIR}\"")

target_compile_definitions(SAREVO-Launcher PRIVATE
    UNICODE _UNICODE WIN32_LEAN_AND_MEAN NOMINMAX)

target_compile_options(SAREVO-Launcher PRIVATE
    /utf-8 /W4 /permissive- /EHsc)

# Explicit entry point: the launcher defines wWinMain, and this removes any
# doubt about which CRT startup the linker picks.
set_target_properties(SAREVO-Launcher PROPERTIES LINK_FLAGS "/ENTRY:wWinMainCRTStartup")

target_link_libraries(SAREVO-Launcher PRIVATE
    winhttp ws2_32 comctl32 bcrypt user32 gdi32 gdiplus)

# A version stamp in the log, so a bug report says which build it came from.
target_compile_definitions(SAREVO-Launcher PRIVATE LAUNCHER_VERSION="1.0.0")
