cmake_minimum_required(VERSION 3.26)
project(SnakeGameCpp VERSION 1.0.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(SFML_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/lib/cmake/SFML")
find_package(SFML 3.1 COMPONENTS Graphics Window System Audio Network REQUIRED)

add_library(snake_core STATIC
    src/Core/Types.cpp
    src/Core/Utf8Utils.cpp
    src/Core/Settings.cpp
    src/Core/MapGenerator.cpp
    src/Core/SnakeEngine.cpp
    src/Core/Leaderboard.cpp
    src/Audio/SoundManager.cpp
    src/Network/P2PManager.cpp
    src/Bridge/TestBridge.cpp
)

target_include_directories(snake_core PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/include"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/json"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/httplib"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/stb"
)

target_link_libraries(snake_core PUBLIC
    SFML::Graphics
    SFML::Window
    SFML::System
    SFML::Audio
    SFML::Network
)

if(WIN32)
    target_compile_definitions(snake_core PUBLIC _WIN32_WINNT=0x0A00 NOMINMAX WIN32_LEAN_AND_MEAN)
    target_link_libraries(snake_core PUBLIC ws2_32 iphlpapi)
endif()

add_executable(SnakeGame
    src/UI/TextRenderer.cpp
    src/UI/Icons.cpp
    src/UI/LogoRenderer.cpp
    src/UI/Widgets.cpp
    src/UI/App.cpp
    src/UI/AppScreensMenu.cpp
    src/UI/AppScreensPlay.cpp
    src/main.cpp
)

target_link_libraries(SnakeGame PRIVATE snake_core)

add_executable(snake_unit_tests
    tests/unit_tests.cpp
)
target_include_directories(snake_unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest")
target_link_libraries(snake_unit_tests PRIVATE snake_core)

# Copy SFML DLLs, MinGW runtime DLLs, and assets into build output directory
file(GLOB SFML_DLLS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/bin/*.dll")
file(GLOB RUNTIME_DLLS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/runtime_dlls/*.dll")
add_custom_command(TARGET SnakeGame POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SFML_DLLS} ${RUNTIME_DLLS} $<TARGET_FILE_DIR:SnakeGame>
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:SnakeGame>/assets"
)
