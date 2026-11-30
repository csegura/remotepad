cmake_minimum_required(VERSION 3.20)
project(remotepad LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

# nlohmann_json from local deps (header-only)
add_subdirectory(${CMAKE_CURRENT_SOURCE_DIR}/deps/json EXCLUDE_FROM_ALL)

# libuv (required on Windows as the uSockets event-loop backend)
include(FetchContent)
FetchContent_Declare(
    libuv
    URL https://github.com/libuv/libuv/archive/refs/tags/v1.49.2.tar.gz
    DOWNLOAD_EXTRACT_TIMESTAMP TRUE
)
set(LIBUV_BUILD_SHARED OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(libuv)

# Build uSockets as a static library from local deps
file(GLOB USOCKETS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/deps/uSockets/src/*.c)
if(WIN32)
    list(APPEND USOCKETS_SOURCES ${CMAKE_CURRENT_SOURCE_DIR}/deps/uSockets/src/eventing/libuv.c)
endif()
add_library(uSockets STATIC ${USOCKETS_SOURCES})
target_include_directories(uSockets PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/deps/uSockets/src)
target_compile_definitions(uSockets PUBLIC LIBUS_NO_SSL)
if(WIN32)
    target_compile_definitions(uSockets PUBLIC LIBUS_USE_LIBUV)
    target_include_directories(uSockets PUBLIC ${libuv_SOURCE_DIR}/include)
    target_link_libraries(uSockets PUBLIC ws2_32 uv_a iphlpapi userenv)
endif()

# uWebSockets is header-only (no ZLIB — compression disabled via UWS_NO_ZLIB)
add_library(uWebSockets INTERFACE)
target_include_directories(uWebSockets INTERFACE ${CMAKE_CURRENT_SOURCE_DIR}/deps/uWebSockets/src)
target_compile_definitions(uWebSockets INTERFACE UWS_NO_ZLIB)
target_link_libraries(uWebSockets INTERFACE uSockets)

# Outbound secure WebSocket (Internet relay): IXWebSocket on top of mbedTLS.
# mbedTLS has no system CA store, so a CA bundle is embedded (see below).
set(ENABLE_TESTING OFF CACHE BOOL "" FORCE)
set(ENABLE_PROGRAMS OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FATAL_WARNINGS OFF CACHE BOOL "" FORCE)
set(USE_STATIC_MBEDTLS_LIBRARY ON CACHE BOOL "" FORCE)
set(USE_SHARED_MBEDTLS_LIBRARY OFF CACHE BOOL "" FORCE)
FetchContent_Declare(
    mbedtls
    GIT_REPOSITORY https://github.com/Mbed-TLS/mbedtls.git
    GIT_TAG mbedtls-3.6.8
    GIT_SHALLOW TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(mbedtls)

set(USE_TLS ON CACHE BOOL "" FORCE)
set(USE_MBED_TLS ON CACHE BOOL "" FORCE)
set(USE_ZLIB OFF CACHE BOOL "" FORCE)
set(MBEDTLS_FOUND ON)
set(MBEDTLS_INCLUDE_DIRS ${mbedtls_SOURCE_DIR}/include)
set(MBEDTLS_LIBRARIES mbedtls mbedx509 mbedcrypto)
set(CMAKE_SKIP_INSTALL_RULES ON)
FetchContent_Declare(
    ixwebsocket
    GIT_REPOSITORY https://github.com/machinezone/IXWebSocket.git
    GIT_TAG v13.0.0
    GIT_SHALLOW TRUE
    EXCLUDE_FROM_ALL
)
FetchContent_MakeAvailable(ixwebsocket)
target_compile_definitions(ixwebsocket PRIVATE IXWEBSOCKET_USE_MBED_TLS_MIN_VERSION_3)

# Engine shared by the console executable and the Windows GUI
set(CORE_SOURCES
    src/app_config.cpp
    src/draw_color.cpp
    src/remote_pad.cpp
    src/message_handler.cpp
    src/relay_client.cpp
    src/web_server.cpp
)

set(PLATFORM_SOURCES)
set(PLATFORM_LIBS)

if(WIN32)
    list(APPEND PLATFORM_SOURCES
        src/platform/windows/win_overlay.cpp
        src/platform/windows/win_screen_capture.cpp
        src/platform/windows/win_helpers.cpp
    )
    list(APPEND PLATFORM_LIBS
        gdiplus
        user32
        gdi32
    )
else()
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(X11 REQUIRED IMPORTED_TARGET x11)
    pkg_check_modules(XFIXES REQUIRED IMPORTED_TARGET xfixes)
    pkg_check_modules(XEXT REQUIRED IMPORTED_TARGET xext)
    find_package(JPEG REQUIRED)

    list(APPEND PLATFORM_SOURCES
        src/platform/linux/linux_overlay.cpp
        src/platform/linux/linux_screen_capture.cpp
        src/x_screen.cpp
        src/x_tools.cpp
    )
    list(APPEND PLATFORM_LIBS
        PkgConfig::X11
        PkgConfig::XFIXES
        PkgConfig::XEXT
        JPEG::JPEG
    )
endif()

add_library(remotepad_core STATIC
    ${CORE_SOURCES}
    ${PLATFORM_SOURCES}
)

target_include_directories(remotepad_core PUBLIC src)
target_link_libraries(remotepad_core PUBLIC
    ${PLATFORM_LIBS}
    uWebSockets
    ixwebsocket
    nlohmann_json::nlohmann_json
)

target_compile_definitions(remotepad_core PUBLIC LIBUS_NO_SSL)
if(WIN32)
    target_compile_definitions(remotepad_core PUBLIC WIN32_LEAN_AND_MEAN NOMINMAX)
endif()

# Embed client files into the binary
option(EMBED_CLIENT "Embed client files in binary" ON)
if(EMBED_CLIENT)
    set(EMBED_HEADER "${CMAKE_BINARY_DIR}/embedded_client_data.h")
    if(WIN32)
        add_custom_command(
            OUTPUT "${EMBED_HEADER}"
            COMMAND powershell -ExecutionPolicy Bypass -File
                    "${CMAKE_SOURCE_DIR}/tools/embed_client.ps1"
                    -ClientDir "${CMAKE_SOURCE_DIR}/client"
                    -Output "${EMBED_HEADER}"
            DEPENDS ${CMAKE_SOURCE_DIR}/client/index.html
                    ${CMAKE_SOURCE_DIR}/client/client.js
                    ${CMAKE_SOURCE_DIR}/client/draw.css
                    ${CMAKE_SOURCE_DIR}/tools/embed_client.ps1
            COMMENT "Embedding client files"
        )
    else()
        add_custom_command(
            OUTPUT "${EMBED_HEADER}"
            COMMAND bash "${CMAKE_SOURCE_DIR}/tools/embed_client.sh"
                    "${CMAKE_SOURCE_DIR}/client" "${EMBED_HEADER}"
            DEPENDS ${CMAKE_SOURCE_DIR}/client/index.html
                    ${CMAKE_SOURCE_DIR}/client/client.js
                    ${CMAKE_SOURCE_DIR}/client/draw.css
                    ${CMAKE_SOURCE_DIR}/tools/embed_client.sh
            COMMENT "Embedding client files"
        )
    endif()
    add_custom_target(embed_client DEPENDS "${EMBED_HEADER}")
    add_dependencies(remotepad_core embed_client)
    target_include_directories(remotepad_core PUBLIC "${CMAKE_BINARY_DIR}")
    target_compile_definitions(remotepad_core PUBLIC EMBED_CLIENT)
endif()

# Embed the CA bundle used to verify the relay certificate
set(CACERT_HEADER "${CMAKE_BINARY_DIR}/embedded_cacert_data.h")
if(WIN32)
    add_custom_command(
        OUTPUT "${CACERT_HEADER}"
        COMMAND powershell -ExecutionPolicy Bypass -File
                "${CMAKE_SOURCE_DIR}/tools/embed_client.ps1"
                -ClientDir "${CMAKE_SOURCE_DIR}/third_party/cacert"
                -Output "${CACERT_HEADER}"
        DEPENDS ${CMAKE_SOURCE_DIR}/third_party/cacert/cacert.pem
                ${CMAKE_SOURCE_DIR}/tools/embed_client.ps1
        COMMENT "Embedding CA bundle"
    )
else()
    add_custom_command(
        OUTPUT "${CACERT_HEADER}"
        COMMAND bash "${CMAKE_SOURCE_DIR}/tools/embed_client.sh"
                "${CMAKE_SOURCE_DIR}/third_party/cacert" "${CACERT_HEADER}"
        DEPENDS ${CMAKE_SOURCE_DIR}/third_party/cacert/cacert.pem
                ${CMAKE_SOURCE_DIR}/tools/embed_client.sh
        COMMENT "Embedding CA bundle"
    )
endif()
add_custom_target(embed_cacert DEPENDS "${CACERT_HEADER}")
add_dependencies(remotepad_core embed_cacert)
target_include_directories(remotepad_core PUBLIC "${CMAKE_BINARY_DIR}")

# Console executable (unchanged behaviour)
set(WIN_RESOURCES)
if(WIN32)
    set(WIN_RESOURCES src/platform/windows/remotepad.rc)
endif()

add_executable(remotepad
    src/main.cpp
    ${WIN_RESOURCES}
)
target_link_libraries(remotepad PRIVATE remotepad_core)

# Windows GUI (no console window)
if(WIN32)
    add_executable(remotepad-gui WIN32
        src/gui/gui_main.cpp
        src/gui/main_window.cpp
        src/gui/session.cpp
        src/gui/strings.cpp
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen/qrcodegen.cpp
        ${WIN_RESOURCES}
    )
    target_include_directories(remotepad-gui PRIVATE
        src
        ${CMAKE_CURRENT_SOURCE_DIR}/third_party/qrcodegen
    )
    target_link_libraries(remotepad-gui PRIVATE remotepad_core comctl32 shell32 user32 gdi32 dwmapi advapi32)
    target_compile_options(remotepad-gui PRIVATE $<$<CXX_COMPILER_ID:MSVC>:/utf-8>)
endif()

