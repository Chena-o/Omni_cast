# 构建与环境安装指南

本项目当前代码已全部完成，但机器上尚无 C++ 编译环境。本文档给出从零搭建环境到编译打包的完整步骤。

## 一、依赖清单

| 依赖 | 用途 | 版本 |
|------|------|------|
| C++ 编译器 | MinGW-w64 或 MSVC | 建议 MinGW 13+ |
| CMake | 构建 | 3.21+ |
| Qt 6 | UI / 渲染 | 6.5+（Widgets、Network 模块） |
| FFmpeg | 视频解码 | libavcodec/format/util/swscale |
| gRPC + protobuf | 与设备侧采集服务通信 | gRPC 1.x |
| HDC | 设备连接 | 已安装 ✅ |

## 二、推荐方案（Qt 官方安装器 + vcpkg）

### 1. 安装 Qt 6

1. 下载 Qt 官方在线安装器：<https://www.qt.io/download-qt-installer>
2. 安装时勾选：
   - Qt 6.x → **MinGW 版本**（如 `Qt 6.7 MinGW 64-bit`）
   - Developer and Designer Tools → **CMake**、**Ninja**（可选）
3. 记下 Qt 安装路径（如 `C:\Qt\6.7.2\mingw_64`）

### 2. 安装 vcpkg

```powershell
cd D:\
git clone https://github.com/microsoft/vcpkg.git
cd vcpkg
.\bootstrap-vcpkg.bat
```

### 3. 用 vcpkg 安装 FFmpeg + gRPC + protobuf

```powershell
# 注意：vcpkg 默认用 MSVC；若用 MinGW 需配置 triplet（见下）
D:\vcpkg\vcpkg install ffmpeg[avcodec,avformat,swscale]:x64-mingw-static
D:\vcpkg\vcpkg install grpc protobuf:x64-mingw-static
```

> **MinGW 提示**：Qt 官方装的是 MinGW 编译器，vcpkg 默认 MSVC。
> 用 MinGW 时需指定 triplet `x64-mingw-static` 或 `x64-mingw-dynamic`，
> 并确保 vcpkg 找到 MinGW 的 gcc/g++（在 PATH 中）。

### 4. 配置并编译

```powershell
# 打开「Qt 6.x MinGW」命令行（Qt 自带，已配置好 MinGW 环境）
cd D:\project\demo\OmniCast

cmake -B build -S . `
  -DCMAKE_TOOLCHAIN_FILE=D:/vcpkg/scripts/buildsystems/vcpkg.cmake `
  -DCMAKE_PREFIX_PATH=C:/Qt/6.7.2/mingw_64 `
  -DVCPKG_TARGET_TRIPLET=x64-mingw-static

cmake --build build --config Release
```

## 三、备选方案（MSYS2 一条命令）

MSYS2 可一次性装齐所有依赖（MinGW + Qt + FFmpeg + gRPC + CMake）：

1. 安装 MSYS2：<https://www.msys2.org/>
2. 打开 MSYS2 终端执行：

```bash
pacman -Syu
pacman -S mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake \
          mingw-w64-x86_64-qt6-base mingw-w64-x86_64-ffmpeg \
          mingw-w64-x86_64-protobuf mingw-w64-x86_64-grpc
```

> 注意：MSYS2 的 gRPC 包可能版本较旧或缺失，必要时仍用 vcpkg 装 gRPC。

## 四、打包（Windows 可执行文件）

编译通过后：

```powershell
# 1. Qt 依赖收集
windeployqt build\Release\OmniCast.exe

# 2. 收集 FFmpeg/gRPC/protobuf 的 DLL（从 vcpkg 或 MSYS2 安装目录）

# 3. 收集设备侧采集组件
#    src 目录下需放置 server/ 目录，内含 libscrcpy_server_unix_6.4.z.so
#    （从 HOScrcpy SDK jar 提取，见 reference/HOScrcpy/）

# 4. 收集 HDC（hdc.exe 及依赖，或要求用户预装）
```

最终可选用 Inno Setup / NSIS 打成安装包，或打包成绿色 zip。

## 五、编译验证清单

编译通过后，运行 `OmniCast.exe` 应能：

1. 列出已连接的鸿蒙设备（`hdc list targets`）
2. 点击「连接」后自动部署采集服务并显示投屏画面
3. 鼠标点击/滑动映射为手机触摸操作
