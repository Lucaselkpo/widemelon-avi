cmake_minimum_required(VERSION 3.16)
project(WideMelonTests VERSION 1.0.4 LANGUAGES CXX)
set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
option(WIDEMELON_ENABLE_STREAM_BENCHMARK
    "Build the optional Chromium streaming benchmark (requires a working DevTools browser)" OFF)

include(CTest)
if(BUILD_TESTING)
    if(WIN32)
        # The frontend sources include Windows headers through EmuInstance.h;
        # keep their std::max/std::min calls safe from the Windows macros.
        add_compile_definitions(WIN32_LEAN_AND_MEAN NOMINMAX)
    endif()

    add_executable(profile_test profile_test.cpp)
    target_include_directories(profile_test PRIVATE ../src)
    add_executable(winx_capture_test winx_capture_test.cpp)
    target_include_directories(winx_capture_test PRIVATE ../src)
    add_executable(winx_power_test winx_power_test.cpp)
    target_include_directories(winx_power_test PRIVATE ../src)
    foreach(power 1 2 4 8 16)
        add_test(NAME winx_power_${power} COMMAND ${CMAKE_COMMAND} -E env
            WIDEMELON_WINX_L0=1 WIDEMELON_WINX_POWER=${power}
            $<TARGET_FILE:winx_power_test> ${power})
    endforeach()
    foreach(bad 0 3 32 -1 garbage 8x)
        add_test(NAME winx_power_invalid_${bad} COMMAND ${CMAKE_COMMAND} -E env
            WIDEMELON_WINX_L0=1 WIDEMELON_WINX_POWER=${bad}
            $<TARGET_FILE:winx_power_test> 1)
    endforeach()
    add_test(NAME winx_power_default COMMAND ${CMAKE_COMMAND} -E env
        --unset=WIDEMELON_WINX_POWER WIDEMELON_WINX_L0=1
        $<TARGET_FILE:winx_power_test> 8)
    add_test(NAME winx_power_profile_disabled COMMAND ${CMAKE_COMMAND} -E env
        WIDEMELON_WINX_L0=0 WIDEMELON_WINX_POWER=16
        $<TARGET_FILE:winx_power_test> 1)
    add_executable(winx_capture_default_test winx_capture_test.cpp)
    target_include_directories(winx_capture_default_test PRIVATE ../src)
    target_compile_definitions(winx_capture_default_test PRIVATE WIDEMELON_WINX_L0_DEFAULT=1)
    add_test(NAME winx_capture_distribution_default COMMAND ${CMAKE_COMMAND} -E env
        --unset=WIDEMELON_WINX_L0 $<TARGET_FILE:winx_capture_default_test> 1)
    add_test(NAME winx_capture_distribution_override COMMAND ${CMAKE_COMMAND} -E env
        WIDEMELON_WINX_L0=0 $<TARGET_FILE:winx_capture_default_test> 0)
    add_test(NAME winx_capture_distribution_invalid COMMAND ${CMAKE_COMMAND} -E env
        WIDEMELON_WINX_L0=2 $<TARGET_FILE:winx_capture_default_test> 0)
    add_test(NAME winx_capture_disabled COMMAND ${CMAKE_COMMAND} -E env
        --unset=WIDEMELON_WINX_L0 $<TARGET_FILE:winx_capture_test> 0)
    add_test(NAME winx_capture_enabled COMMAND ${CMAKE_COMMAND} -E env
        WIDEMELON_WINX_L0=1 $<TARGET_FILE:winx_capture_test> 1)
    add_test(NAME winx_capture_invalid COMMAND ${CMAKE_COMMAND} -E env
        WIDEMELON_WINX_L0=2 $<TARGET_FILE:winx_capture_test> 0)
    foreach(width 256 308 342 448 682 768)
        add_test(NAME profile_${width} COMMAND profile_test ${width})
        set_tests_properties(profile_${width} PROPERTIES ENVIRONMENT "WIDEMELON_VIEW_WIDTH=${width}")
    endforeach()
    foreach(bad 0 -1 257 10000 garbage 342x)
        add_test(NAME invalid_${bad} COMMAND profile_test 256)
        set_tests_properties(invalid_${bad} PROPERTIES ENVIRONMENT "WIDEMELON_VIEW_WIDTH=${bad}")
    endforeach()

    add_executable(texreplace_test texreplace_test.cpp ../src/TexReplace.cpp)
    target_include_directories(texreplace_test PRIVATE ../src)
    add_test(NAME texreplace COMMAND texreplace_test)

    if(DEFINED USE_QT6)
        if(USE_QT6)
            set(QT_VERSION_MAJOR 6)
        else()
            set(QT_VERSION_MAJOR 5)
        endif()
    else()
        find_package(QT NAMES Qt6 Qt5 COMPONENTS Core Gui Network WebSockets REQUIRED)
    endif()
    find_package(Qt${QT_VERSION_MAJOR} COMPONENTS Core Concurrent Gui Widgets Network WebSockets REQUIRED)
    if(APPLE)
        enable_language(C OBJCXX)
        set(CMAKE_OBJCXX_STANDARD 17)
        find_package(Qt${QT_VERSION_MAJOR} COMPONENTS OpenGL REQUIRED)
        set(MP4_FRAMEWORKS "-framework AVFoundation" "-framework CoreMedia"
            "-framework CoreVideo" "-framework VideoToolbox" "-framework AudioToolbox" "-framework Foundation")
        add_executable(mp4_writer_smoke mp4_writer_smoke.mm ../src/frontend/qt_sdl/Mp4Writer_mac.mm)
        target_include_directories(mp4_writer_smoke PRIVATE ../src/frontend/qt_sdl)
        target_compile_options(mp4_writer_smoke PRIVATE -fobjc-arc)
        target_link_libraries(mp4_writer_smoke PRIVATE ${MP4_FRAMEWORKS})
        add_test(NAME mp4_h264_aac COMMAND mp4_writer_smoke ${CMAKE_CURRENT_BINARY_DIR}/mp4_smoke.mp4)
        set_tests_properties(mp4_h264_aac PROPERTIES TIMEOUT 90)
        add_executable(frame_recorder_smoke frame_recorder_smoke.cpp
            ../src/frontend/qt_sdl/FrameRecorder.cpp ../src/frontend/qt_sdl/AviWriter.cpp
            ../src/frontend/qt_sdl/Mp4Writer_mac.mm ../src/frontend/glad/glad.c)
        set_source_files_properties(../src/frontend/qt_sdl/Mp4Writer_mac.mm PROPERTIES COMPILE_OPTIONS "-fobjc-arc")
        target_include_directories(frame_recorder_smoke PRIVATE ../src ../src/frontend ../src/frontend/qt_sdl)
        target_link_libraries(frame_recorder_smoke PRIVATE Qt${QT_VERSION_MAJOR}::Gui
            Qt${QT_VERSION_MAJOR}::OpenGL "-framework OpenGL" ${MP4_FRAMEWORKS})
        add_test(NAME frame_recorder COMMAND frame_recorder_smoke ${CMAKE_CURRENT_BINARY_DIR})
        set_tests_properties(frame_recorder PROPERTIES ENVIRONMENT "WIDEMELON_VIEW_WIDTH=448;QT_QPA_PLATFORM=cocoa" TIMEOUT 90)
        add_test(NAME mp4_capture_top COMMAND mp4_writer_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_top.mp4 18 448 192 1)
        add_test(NAME mp4_capture_bottom COMMAND mp4_writer_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_bottom.mp4 18 256 192 2)
        add_test(NAME mp4_capture_both COMMAND mp4_writer_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_both.mp4 18 448 384 3)
        set_tests_properties(mp4_capture_top mp4_capture_bottom mp4_capture_both PROPERTIES DEPENDS frame_recorder TIMEOUT 30)
    endif()
    if(WIN32)
        enable_language(C)
        set(MP4_WINDOWS_LIBS mfplat mfreadwrite mfuuid ole32)
        add_executable(mp4_writer_windows_smoke mp4_writer_windows_smoke.cpp
            ../src/frontend/qt_sdl/Mp4Writer_win.cpp)
        target_include_directories(mp4_writer_windows_smoke PRIVATE ../src/frontend/qt_sdl)
        target_link_libraries(mp4_writer_windows_smoke PRIVATE ${MP4_WINDOWS_LIBS})
        add_test(NAME mp4_h264_aac COMMAND mp4_writer_windows_smoke ${CMAKE_CURRENT_BINARY_DIR}/mp4_smoke.mp4)
        set_tests_properties(mp4_h264_aac PROPERTIES TIMEOUT 120)
        add_executable(frame_recorder_windows_smoke frame_recorder_windows_smoke.cpp
            ../src/frontend/qt_sdl/FrameRecorder.cpp ../src/frontend/qt_sdl/AviWriter.cpp
            ../src/frontend/qt_sdl/Mp4Writer_win.cpp ../src/frontend/glad/glad.c)
        target_include_directories(frame_recorder_windows_smoke PRIVATE ../src ../src/frontend ../src/frontend/qt_sdl)
        target_link_libraries(frame_recorder_windows_smoke PRIVATE Qt${QT_VERSION_MAJOR}::Core ${MP4_WINDOWS_LIBS} opengl32)
        add_test(NAME frame_recorder COMMAND frame_recorder_windows_smoke ${CMAKE_CURRENT_BINARY_DIR})
        set_tests_properties(frame_recorder PROPERTIES ENVIRONMENT "WIDEMELON_VIEW_WIDTH=448" TIMEOUT 120)
        add_test(NAME mp4_capture_top COMMAND mp4_writer_windows_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_top.mp4 18 448 192 1)
        add_test(NAME mp4_capture_bottom COMMAND mp4_writer_windows_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_bottom.mp4 18 256 192 2)
        add_test(NAME mp4_capture_both COMMAND mp4_writer_windows_smoke --verify ${CMAKE_CURRENT_BINARY_DIR}/capture_both.mp4 18 448 384 3)
        set_tests_properties(mp4_capture_top mp4_capture_bottom mp4_capture_both PROPERTIES DEPENDS frame_recorder TIMEOUT 30)
    endif()
    add_executable(phone_protocol_test phone_protocol_test.cpp ../src/frontend/qt_sdl/PhoneSecurity.cpp)
    target_include_directories(phone_protocol_test PRIVATE ../src)
    target_link_libraries(phone_protocol_test PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Gui Qt${QT_VERSION_MAJOR}::Network)
    add_test(NAME phone_protocol COMMAND phone_protocol_test)

    add_executable(phone_transport_test phone_transport_test.cpp ../src/frontend/qt_sdl/PhoneSecurity.cpp)
    target_include_directories(phone_transport_test PRIVATE ../src)
    target_link_libraries(phone_transport_test PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::WebSockets)
    add_test(NAME phone_transport COMMAND phone_transport_test)

    add_executable(phone_bridge_test phone_bridge_test.cpp phone_test_services.cpp
        ../src/frontend/qt_sdl/PhoneBridge.cpp ../src/frontend/qt_sdl/PhoneSecurity.cpp
        ../src/frontend/qt_sdl/PhoneLayout.cpp ../src/frontend/qt_sdl/PhoneFirewall.cpp
        ../src/frontend/qt_sdl/PhoneScreenDialog.cpp ../src/frontend/qt_sdl/PhoneLayoutDialog.cpp
        ../src/frontend/qt_sdl/qrcodegen/qrcodegen.cpp
        ../src/frontend/qt_sdl/phone/phone.qrc)
    set_target_properties(phone_bridge_test PROPERTIES AUTOMOC ON AUTORCC ON)
    target_include_directories(phone_bridge_test PRIVATE ../src ../src/net ../src/frontend ../src/frontend/qt_sdl)
    # PhoneLayout uses the frontend's hotkey definitions through EmuInstance.h,
    # which includes SDL headers. They need an explicit path outside /usr/include.
    find_package(PkgConfig REQUIRED)
    pkg_check_modules(SDL2 REQUIRED IMPORTED_TARGET sdl2)
    include(../cmake/FixInterfaceIncludes.cmake)
    fix_interface_includes(PkgConfig::SDL2)
    target_include_directories(phone_bridge_test PRIVATE
        $<TARGET_PROPERTY:PkgConfig::SDL2,INTERFACE_INCLUDE_DIRECTORIES>)
    target_link_libraries(phone_bridge_test PRIVATE Qt${QT_VERSION_MAJOR}::Widgets
        Qt${QT_VERSION_MAJOR}::Concurrent Qt${QT_VERSION_MAJOR}::Network Qt${QT_VERSION_MAJOR}::WebSockets)
    get_target_property(QT_GUI_LIBRARY_TYPE Qt${QT_VERSION_MAJOR}::Gui TYPE)
    if(QT_GUI_LIBRARY_TYPE STREQUAL "STATIC_LIBRARY")
        qt_import_plugins(phone_protocol_test INCLUDE Qt::QJpegPlugin)
        qt_import_plugins(phone_bridge_test INCLUDE Qt::QJpegPlugin)
    endif()
    add_test(NAME phone_bridge COMMAND phone_bridge_test)
    add_test(NAME phone_delayed_pong COMMAND phone_bridge_test --delayed-pong)
    add_test(NAME phone_delayed_frames COMMAND phone_bridge_test --delayed-frames)
    if(APPLE)
        set(WIDEMELON_TEST_QPA cocoa)
    elseif(WIN32)
        set(WIDEMELON_TEST_QPA windows)
    else()
        set(WIDEMELON_TEST_QPA offscreen)
    endif()
    set_tests_properties(phone_bridge phone_delayed_pong phone_delayed_frames PROPERTIES TIMEOUT 20
        ENVIRONMENT "QT_QPA_PLATFORM=${WIDEMELON_TEST_QPA}")

    add_executable(phone_firewall_test phone_firewall_test.cpp ../src/frontend/qt_sdl/PhoneFirewall.cpp)
    target_include_directories(phone_firewall_test PRIVATE ../src)
    target_link_libraries(phone_firewall_test PRIVATE Qt${QT_VERSION_MAJOR}::Core Qt${QT_VERSION_MAJOR}::Network)
    add_test(NAME phone_firewall COMMAND phone_firewall_test)

    find_program(NODE_EXECUTABLE node)
    if(NODE_EXECUTABLE)
        execute_process(COMMAND ${NODE_EXECUTABLE} --version OUTPUT_VARIABLE NODE_VERSION OUTPUT_STRIP_TRAILING_WHITESPACE)
        string(REGEX REPLACE "^v" "" NODE_VERSION "${NODE_VERSION}")
    endif()
    if(NODE_EXECUTABLE AND NODE_VERSION VERSION_GREATER_EQUAL 18)
        add_test(NAME phone_browser COMMAND ${NODE_EXECUTABLE} ${CMAKE_CURRENT_SOURCE_DIR}/phone_browser_test.js)
    else()
        message(STATUS "Node.js 18+ not found; phone browser regression test is unavailable")
    endif()
    find_program(CHROMIUM_EXECUTABLE NAMES chromium chromium-browser)
    if(WIDEMELON_ENABLE_STREAM_BENCHMARK AND CHROMIUM_EXECUTABLE
        AND NODE_EXECUTABLE AND NODE_VERSION VERSION_GREATER_EQUAL 22)
        add_test(NAME phone_stream_pacing COMMAND ${NODE_EXECUTABLE}
            ${CMAKE_CURRENT_SOURCE_DIR}/phone_browser_smoke.js $<TARGET_FILE:phone_bridge_test>
            ${CHROMIUM_EXECUTABLE} --benchmark --dialog)
        set_tests_properties(phone_stream_pacing PROPERTIES TIMEOUT 90 RUN_SERIAL TRUE
            ENVIRONMENT "WIDEMELON_BENCH_QUALITY=100")
    endif()
endif()
