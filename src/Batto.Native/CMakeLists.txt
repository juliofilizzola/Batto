cmake_minimum_required(VERSION 3.25)
project(BattoNative CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

# Static CRT: the exe runs on a clean Windows without the VC++ redistributable.
set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")

# Pure logic shared by the app and the tests (no Win32 dependency).
add_library(batto_core STATIC
    src/device_classifier.cpp
    src/hidpp.cpp
    src/battery.cpp
    src/presence.cpp
    src/json.cpp
    src/settings.cpp
    src/notifications.cpp
    src/monitor.cpp
)
target_include_directories(batto_core PUBLIC include)
if(MSVC)
    target_compile_options(batto_core PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(batto_core PRIVATE -Wall -Wextra)
endif()

# Windows platform layer (Win32 + C++/WinRT). Not part of the pure core tests.
if(WIN32)
    add_library(batto_win STATIC
        src/win/bluetooth_source.cpp
        src/win/logitech_scanner.cpp
        src/win/system.cpp
        src/win/ring.cpp
    )
    target_include_directories(batto_win PUBLIC include)
    target_link_libraries(batto_win PUBLIC batto_core WindowsApp)
    target_compile_options(batto_win PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(batto_win PRIVATE UNICODE _UNICODE NOMINMAX)

    # The Windows app: Win32 UI, tray icon and flyout (device list and controls).
    add_executable(batto WIN32
        src/win/app.cpp
        src/win/flyout.cpp
    )
    set_target_properties(batto PROPERTIES OUTPUT_NAME "Batto")
    # Embed the app icon; app.rc finds batto.ico in the distribution folder
    enable_language(RC)
    target_sources(batto PRIVATE resources/app.rc)
    target_include_directories(batto PRIVATE ${CMAKE_CURRENT_SOURCE_DIR}/../../distribution)
    target_link_libraries(batto PRIVATE batto_win user32 gdi32 shell32 comctl32 dwmapi advapi32)
    target_compile_options(batto PRIVATE /W4 /permissive- /utf-8 /EHsc)
    target_compile_definitions(batto PRIVATE UNICODE _UNICODE NOMINMAX)
endif()

enable_testing()
add_executable(batto_core_tests tests/main.cpp tests/core_tests.cpp tests/monitor_tests.cpp)
target_link_libraries(batto_core_tests PRIVATE batto_core)
if(MSVC)
    target_compile_options(batto_core_tests PRIVATE /W4 /permissive- /utf-8)
else()
    target_compile_options(batto_core_tests PRIVATE -Wall)
endif()
add_test(NAME core COMMAND batto_core_tests)

# Linux platform layer: BlueZ over sd-bus, StatusNotifierItem, hidraw. Built only on Linux.
if(UNIX AND NOT APPLE)
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SYSTEMD REQUIRED IMPORTED_TARGET libsystemd)

    add_library(batto_linux STATIC
        src/linux/system.cpp
        src/linux/bluez_model.cpp
        src/linux/loop.cpp
        src/linux/bluez_source.cpp
        src/linux/logitech_scanner.cpp
        src/linux/ring_raster.cpp
        src/linux/tray_model.cpp
        src/linux/tray_service.cpp
        src/linux/notifier.cpp
        src/linux/flyout_state.cpp
        src/linux/flyout_model.cpp
        src/linux/flyout_service.cpp
    )
    target_include_directories(batto_linux PUBLIC include)
    target_link_libraries(batto_linux PUBLIC batto_core PkgConfig::SYSTEMD)
    target_compile_options(batto_linux PRIVATE -Wall -Wextra)

    add_executable(batto_linux_tests
        tests/linux_main.cpp
        tests/linux_system_tests.cpp
        tests/linux_bluez_model_tests.cpp
        tests/linux_loop_tests.cpp
        tests/linux_logitech_tests.cpp
        tests/linux_ring_raster_tests.cpp
        tests/linux_tray_model_tests.cpp
        tests/linux_dbusmenu_label_tests.cpp
        tests/linux_notifier_tests.cpp
        tests/linux_flyout_state_tests.cpp
        tests/linux_flyout_model_tests.cpp
    )
    target_link_libraries(batto_linux_tests PRIVATE batto_linux)
    target_compile_options(batto_linux_tests PRIVATE -Wall)
    add_test(NAME linux COMMAND batto_linux_tests)

    # The card window is the only part that needs GTK; the core and the tests do not link it.
    # gtk4-layer-shell places the card above the panel (Wayland); the KWin script only reports the panel position.
    pkg_check_modules(GTK4 REQUIRED IMPORTED_TARGET gtk4)
    pkg_check_modules(LAYER_SHELL REQUIRED IMPORTED_TARGET gtk4-layer-shell-0)
    add_library(batto_flyout STATIC
        src/linux/gtk_bridge.cpp
        src/linux/flyout_window.cpp
    )
    target_include_directories(batto_flyout PUBLIC include)
    target_link_libraries(batto_flyout PUBLIC batto_linux PkgConfig::GTK4 PkgConfig::LAYER_SHELL)
    target_compile_options(batto_flyout PRIVATE -Wall -Wextra)

    add_executable(batto src/linux/main.cpp)
    target_link_libraries(batto PRIVATE batto_flyout)
    target_compile_options(batto PRIVATE -Wall -Wextra)
endif()
