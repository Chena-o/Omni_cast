cmake_minimum_required(VERSION 3.21)
project(OmniCast VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
# 诊断用：保留调试信息 + AddressSanitizer（定位堆破坏），发布前移除
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)
set(CMAKE_AUTOUIC ON)

# ------------------------------------------------------------------ 依赖
find_package(Qt6 REQUIRED COMPONENTS Widgets Network)

# FFmpeg（pkg-config；Windows 建议 vcpkg/msys2，macOS 用 Homebrew）
find_package(PkgConfig REQUIRED)
pkg_check_modules(FFMPEG REQUIRED IMPORTED_TARGET
    libavcodec libavformat libavutil libswscale)

# protobuf + gRPC（都用 CONFIG 模式，避免与 gRPC 的 find_dependency 冲突）
if(WIN32)
    set(ZLIB_ROOT C:/msys64/mingw64)
    set(OPENSSL_ROOT_DIR C:/msys64/mingw64)
endif()
find_package(ZLIB REQUIRED)
find_package(protobuf CONFIG REQUIRED)
find_package(OpenSSL REQUIRED)
find_package(gRPC CONFIG REQUIRED)

# ------------------------------------------------------------------ proto 生成
set(PROTO_FILE ${CMAKE_SOURCE_DIR}/src/proto/scrcpy.proto)
set(GEN_DIR ${CMAKE_BINARY_DIR}/generated)
file(MAKE_DIRECTORY ${GEN_DIR})

# 生成 .pb.cc / .pb.h 与 .grpc.pb.cc / .grpc.pb.h
add_custom_command(
    OUTPUT ${GEN_DIR}/scrcpy.pb.cc ${GEN_DIR}/scrcpy.pb.h
           ${GEN_DIR}/scrcpy.grpc.pb.cc ${GEN_DIR}/scrcpy.grpc.pb.h
    COMMAND $<TARGET_FILE:protobuf::protoc>
        --cpp_out=${GEN_DIR}
        --grpc_out=${GEN_DIR}
        --plugin=protoc-gen-grpc=$<TARGET_FILE:gRPC::grpc_cpp_plugin>
        -I ${CMAKE_SOURCE_DIR}/src/proto
        ${PROTO_FILE}
    DEPENDS ${PROTO_FILE}
    COMMENT "Generating scrcpy gRPC code"
)

# ------------------------------------------------------------------ 目标
set(OMNICAST_SOURCES
src/main.cpp
    src/core/DeviceManager.cpp
    src/core/DeviceHub.cpp
    src/core/WirelessManager.cpp
    src/core/ScreenStream.cpp
    src/core/AndroidStream.cpp
    src/core/ImageStream.cpp
    src/core/VideoDecoder.cpp
    src/core/InputController.cpp
    src/core/ScreenRecorder.cpp
    src/ui/MainWindow.cpp
    src/ui/MirrorWindow.cpp
    src/ui/ScreenWidget.cpp
    src/ui/WirelessDialog.cpp
    resources/icons.qrc
    ${GEN_DIR}/scrcpy.pb.cc
    ${GEN_DIR}/scrcpy.grpc.pb.cc
)

if(WIN32)
    add_executable(OmniCast WIN32 ${OMNICAST_SOURCES})
else()
    add_executable(OmniCast MACOSX_BUNDLE ${OMNICAST_SOURCES})
    set_target_properties(OmniCast PROPERTIES
        MACOSX_BUNDLE_GUI_IDENTIFIER "com.omnicast.app"
        MACOSX_BUNDLE_BUNDLE_VERSION ${PROJECT_VERSION}
        MACOSX_BUNDLE_INFO_PLIST ${CMAKE_SOURCE_DIR}/packaging/Info.plist.in)
endif()

target_include_directories(OmniCast PRIVATE
    src
    ${GEN_DIR}
)

target_link_libraries(OmniCast PRIVATE
    Qt6::Widgets
    Qt6::Network
    PkgConfig::FFMPEG
    gRPC::grpc++
    protobuf::libprotobuf
)
if(WIN32)
    target_link_libraries(OmniCast PRIVATE dwmapi dbghelp)
endif()

# 把设备侧采集 so 拷到构建目录，便于本地直接运行
add_custom_command(TARGET OmniCast POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E copy_directory
            ${CMAKE_SOURCE_DIR}/server $<TARGET_FILE_DIR:OmniCast>/server)
