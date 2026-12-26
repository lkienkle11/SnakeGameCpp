cmake_minimum_required(VERSION 3.26)
project(SnakeGameCpp VERSION 2.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

option(USE_BUNDLED_SFML_SRC "Build SFML 3.1.0 directly from third_party/sfml-src" OFF)
set(SNAKE_PREBUILT_SFML_DIR "" CACHE PATH "Optional preinstalled static SFML 3.1 prefix")

find_package(Threads REQUIRED)

if(SNAKE_PREBUILT_SFML_DIR AND (EXISTS "${SNAKE_PREBUILT_SFML_DIR}/lib/cmake/SFML/SFMLConfig.cmake" OR EXISTS "${SNAKE_PREBUILT_SFML_DIR}/lib64/cmake/SFML/SFMLConfig.cmake"))
    set(SFML_STATIC_LIBRARIES ON)
    if(APPLE)
        set(CMAKE_FIND_FRAMEWORK LAST)
    endif()
    if(MSVC)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    find_package(SFML 3.1 COMPONENTS Graphics Window System Audio Network REQUIRED CONFIG
        PATHS "${SNAKE_PREBUILT_SFML_DIR}"
        PATH_SUFFIXES lib/cmake/SFML lib64/cmake/SFML
        NO_DEFAULT_PATH)
elseif(WIN32 AND NOT USE_BUNDLED_SFML_SRC AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/lib/cmake/SFML/SFMLConfig.cmake")
    set(SFML_DIR "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/lib/cmake/SFML")
    find_package(SFML 3.1 COMPONENTS Graphics Window System Audio Network REQUIRED)
else()
    # Cross-platform fallback (Linux Ubuntu 20.04+ / macOS 15 / fresh Windows)
    set(BUILD_SHARED_LIBS OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_TEST_SUITE OFF CACHE BOOL "" FORCE)
    set(SFML_BUILD_DOC OFF CACHE BOOL "" FORCE)
    set(SFML_USE_SYSTEM_DEPS OFF CACHE BOOL "" FORCE)
    if(MSVC)
        set(SFML_USE_STATIC_STD_LIBS ON CACHE BOOL "" FORCE)
        set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    endif()
    if(EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml-src/CMakeLists.txt")
        add_subdirectory(third_party/sfml-src EXCLUDE_FROM_ALL)
    else()
        include(FetchContent)
        FetchContent_Declare(SFML
            GIT_REPOSITORY https://github.com/SFML/SFML.git
            GIT_TAG 3.1.0
            GIT_SHALLOW ON
            EXCLUDE_FROM_ALL
            SYSTEM)
        FetchContent_MakeAvailable(SFML)
    endif()
endif()

add_library(snake_core STATIC
    src/Core/I18n.cpp
    src/Core/Types.cpp
    src/Core/Utf8Utils.cpp
    src/Core/Settings.cpp
    src/Core/DataMigrator.cpp
    src/Core/SessionStore.cpp
    src/Core/SingleInstance.cpp
    src/Core/MapGenerator.cpp
    src/Core/SnakeEngine.cpp
    src/Core/Leaderboard.cpp
    src/Core/VersionInfo.cpp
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
    Threads::Threads
)

if(WIN32)
    # Target Windows 7+ (0x0601) compatibility
    target_compile_definitions(snake_core PUBLIC _WIN32_WINNT=0x0601 WINVER=0x0601 NOMINMAX WIN32_LEAN_AND_MEAN SNAKE_APP_VERSION="${PROJECT_VERSION}")
    target_link_libraries(snake_core PUBLIC ws2_32 iphlpapi shell32 winhttp)
    if(MSVC)
        target_compile_options(snake_core PUBLIC /utf-8)
    endif()
elseif(UNIX AND NOT APPLE)
    target_compile_definitions(snake_core PUBLIC SNAKE_APP_VERSION="${PROJECT_VERSION}")
    target_link_libraries(snake_core PUBLIC ${CMAKE_DL_LIBS})
elseif(APPLE)
    target_compile_definitions(snake_core PUBLIC SNAKE_APP_VERSION="${PROJECT_VERSION}")
endif()

if(APPLE)
    enable_language(OBJCXX)
endif()

set(SNAKE_APP_SOURCES
    src/UI/TextRenderer.cpp
    src/UI/Icons.cpp
    src/UI/LogoRenderer.cpp
    src/UI/Widgets.cpp
    src/UI/WindowFocus.cpp
    src/UI/App.cpp
    src/UI/AppScreensMenu.cpp
    src/UI/AppScreensPlay.cpp
    src/main.cpp
)
if(WIN32)
    list(APPEND SNAKE_APP_SOURCES assets/icons/app.rc)
elseif(APPLE)
    list(APPEND SNAKE_APP_SOURCES src/UI/MacWindowHelper.mm)
endif()

add_executable(SnakeGame ${SNAKE_APP_SOURCES})

target_link_libraries(SnakeGame PRIVATE snake_core)

if(APPLE)
    target_link_libraries(SnakeGame PRIVATE "-framework Cocoa")
elseif(UNIX)
    find_package(X11)
    if(X11_FOUND)
        target_include_directories(SnakeGame PRIVATE ${X11_INCLUDE_DIR})
        target_link_libraries(SnakeGame PRIVATE ${X11_LIBRARIES})
    endif()
endif()

if(APPLE)
    set_target_properties(SnakeGame PROPERTIES
        MACOSX_BUNDLE FALSE
        INSTALL_RPATH "@executable_path/../Frameworks"
    )
elseif(UNIX)
    set_target_properties(SnakeGame PROPERTIES
        BUILD_RPATH "$ORIGIN"
        INSTALL_RPATH "$ORIGIN"
    )
endif()

add_executable(snake_unit_tests
    tests/unit_tests.cpp
    src/UI/TextRenderer.cpp
    src/UI/Icons.cpp
    src/UI/Widgets.cpp
)
target_include_directories(snake_unit_tests PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/doctest")
target_link_libraries(snake_unit_tests PRIVATE snake_core)

add_executable(p2p_cross_peer
    tests/p2p_cross_peer.cpp
)
target_link_libraries(p2p_cross_peer PRIVATE snake_core)

if(WIN32 AND NOT USE_BUNDLED_SFML_SRC AND NOT SNAKE_PREBUILT_SFML_DIR AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/lib/cmake/SFML/SFMLConfig.cmake")
    file(GLOB SFML_DLLS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/sfml/bin/*.dll")
    file(GLOB RUNTIME_DLLS "${CMAKE_CURRENT_SOURCE_DIR}/third_party/runtime_dlls/*.dll")
    add_custom_command(TARGET SnakeGame POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different ${SFML_DLLS} ${RUNTIME_DLLS} $<TARGET_FILE_DIR:SnakeGame>
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:SnakeGame>/assets"
    )
else()
    add_custom_command(TARGET SnakeGame POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_CURRENT_SOURCE_DIR}/assets" "$<TARGET_FILE_DIR:SnakeGame>/assets"
    )
endif()
