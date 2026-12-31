cmake_minimum_required(VERSION 3.10)

if(NOT DEFINED CMAKE_TOOLCHAIN_FILE AND EXISTS "${CMAKE_CURRENT_SOURCE_DIR}/arm64_toolchain.cmake")
    find_program(_AARCH64_GCC aarch64-linux-gnu-gcc)
    if(_AARCH64_GCC)
        include("${CMAKE_CURRENT_SOURCE_DIR}/arm64_toolchain.cmake")
    endif()
endif()

project(EdgeCSIRouter LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_C_STANDARD 99)
set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

add_executable(edge_csi_daemon
  src/main.cpp
  src/csi_parser.cpp
  src/motion.cpp
  src/prober.cpp
  src/cfr_controller.cpp
  src/driver_audit_logger.cpp
  src/web_server.cpp
  src/wave_detector.cpp
  src/distance_estimator.cpp
  src/link_stability_estimator.cpp
)

target_include_directories(edge_csi_daemon PRIVATE src)
target_compile_options(edge_csi_daemon PRIVATE -O2 -Wall -Wextra -Wpedantic)
target_link_libraries(edge_csi_daemon PRIVATE pthread m)
target_link_options(edge_csi_daemon PRIVATE -static)

add_executable(wake-score-web
  src/wake_score_web/server.cpp
)

target_include_directories(wake-score-web PRIVATE src/wake_score_web)
target_compile_options(wake-score-web PRIVATE -Wall -O2)
target_link_libraries(wake-score-web PRIVATE pthread m)
target_link_options(wake-score-web PRIVATE -static)

set(FALL_SRC
  src/blynk_notifier.cpp
  src/fall/fall13_engine.cpp
  src/fall/fall_detector.cpp
  src/fall/alarm_merge.cpp
)
add_executable(defall_multi_service
  tools/defall_multi_service.cpp
  detector/csi_parser.cpp
  ${FALL_SRC}
)
target_include_directories(defall_multi_service PRIVATE detector src)
target_compile_options(defall_multi_service PRIVATE -O3 -Wall -Wextra)
target_link_libraries(defall_multi_service PRIVATE pthread m)
target_link_options(defall_multi_service PRIVATE -static)

add_custom_command(TARGET wake-score-web POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "$<TARGET_FILE:wake-score-web>" "${CMAKE_SOURCE_DIR}/wake-score-web"
    COMMAND chmod +x "${CMAKE_SOURCE_DIR}/wake-score-web" 2>/dev/null || true
)

add_custom_target(runtime_assets ALL
    COMMAND ${CMAKE_COMMAND} -E copy_directory "${CMAKE_SOURCE_DIR}/web" "${CMAKE_BINARY_DIR}/web"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/models"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different
        "${CMAKE_SOURCE_DIR}/models/M5R_logistic.txt"
        "${CMAKE_SOURCE_DIR}/models/fall_v131.bin"
        "${CMAKE_SOURCE_DIR}/models/fall_v131t.bin"
        "${CMAKE_SOURCE_DIR}/models/fall_v13_10s.bin"
        "${CMAKE_BINARY_DIR}/models/"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/start_all.sh" "${CMAKE_BINARY_DIR}/start_all.sh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/stop_all.sh" "${CMAKE_BINARY_DIR}/stop_all.sh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/capture_wake.sh" "${CMAKE_BINARY_DIR}/capture_wake.sh"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/edge_csi" "${CMAKE_BINARY_DIR}/edge_csi"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/score.html" "${CMAKE_BINARY_DIR}/score.html"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/web/gioithieu.html" "${CMAKE_BINARY_DIR}/gioithieu.html"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/web/qrcode.min.js" "${CMAKE_BINARY_DIR}/qrcode.min.js"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/web/wifi.jpg" "${CMAKE_BINARY_DIR}/wifi.jpg"
    COMMENT ">>> Da dong bo cac script .sh, edge_csi, models va web vao: ${CMAKE_BINARY_DIR}"
)

add_dependencies(defall_multi_service runtime_assets)
add_dependencies(edge_csi_daemon runtime_assets)

if(EXISTS "${CMAKE_SOURCE_DIR}/wake_native")
    add_custom_command(TARGET edge_csi_daemon POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${CMAKE_SOURCE_DIR}/wake_native" "${CMAKE_BINARY_DIR}/wake_native"
    )
endif()

if(UNIX)
    add_custom_command(TARGET edge_csi_daemon POST_BUILD
        COMMAND chmod +x "${CMAKE_BINARY_DIR}/edge_csi_daemon"
                         "${CMAKE_BINARY_DIR}/defall_multi_service"
                         "${CMAKE_BINARY_DIR}/start_all.sh"
                         "${CMAKE_BINARY_DIR}/stop_all.sh"
                         "${CMAKE_BINARY_DIR}/capture_wake.sh"
                         "${CMAKE_BINARY_DIR}/edge_csi" 2>/dev/null || true
    )
    if(EXISTS "${CMAKE_SOURCE_DIR}/wake_native")
        add_custom_command(TARGET edge_csi_daemon POST_BUILD
            COMMAND chmod +x "${CMAKE_BINARY_DIR}/wake_native" 2>/dev/null || true
        )
    endif()
endif()

option(KEEP_CMAKE_FILES "Giu lai file trung gian CMake sau khi build" OFF)

if(NOT KEEP_CMAKE_FILES)
    add_custom_target(clean_runtime_dir ALL
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${CMAKE_BINARY_DIR}/CMakeFiles"
        COMMAND ${CMAKE_COMMAND} -E remove_directory "${CMAKE_BINARY_DIR}/build_demo"
        COMMAND ${CMAKE_COMMAND} -E remove -f
            "${CMAKE_BINARY_DIR}/CMakeCache.txt"
            "${CMAKE_BINARY_DIR}/Makefile"
            "${CMAKE_BINARY_DIR}/cmake_install.cmake"
            "${CMAKE_BINARY_DIR}/compile_commands.json"
        DEPENDS edge_csi_daemon defall_multi_service wake-score-web
        COMMENT ">>> Da don sach file trung gian CMake: ${CMAKE_BINARY_DIR} chi con file chay"
    )
endif()

include(GNUInstallDirs)
install(TARGETS edge_csi_daemon defall_multi_service wake-score-web RUNTIME DESTINATION "${CMAKE_INSTALL_BINDIR}")
install(DIRECTORY web/ DESTINATION "${CMAKE_INSTALL_DATADIR}/edge-csi-router/web")
