cmake_minimum_required(VERSION 3.25)
project(BattoNative CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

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
endif()
add_test(NAME core COMMAND batto_core_tests)
