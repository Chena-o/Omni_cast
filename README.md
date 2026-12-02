# OmniCast

鸿蒙手机（HarmonyOS NEXT / 7.0）USB 投屏与控制桌面客户端，对标 scrcpy。

## MVP 功能

- USB 连接鸿蒙手机，实时投屏到桌面
- 鼠标点击、滑动直接操控手机

## 技术栈

- **客户端**：Qt 6（QWidget）
- **视频解码**：FFmpeg（H.264）
- **设备通信**：HDC 工具链（HarmonyOS Device Connector）
- **构建**：CMake

## 环境依赖

| 依赖 | 说明 |
|------|------|
| Qt 6.x（含 CMake、MinGW/MSVC 编译器） | 客户端 UI 与渲染 |
| FFmpeg 开发库（libavcodec/format/util/swscale） | 视频解码，建议 vcpkg 安装 |
| gRPC + protobuf | gRPC 客户端（与设备侧采集服务通信），建议 vcpkg 安装 |
| HDC（华为 DevEco Studio / Command Line Tools 自带） | 设备连接，需在 PATH 中 |

> 推荐用 vcpkg 一键安装三件套：
> `vcpkg install ffmpeg grpc qt6`（按需选择 x64-windows）

## 打包（Windows 可执行文件）

最终交付物为 Windows 可执行程序，打包流程：

1. Release 编译：`cmake --build build --config Release`
2. Qt 依赖收集：`windeployqt OmniCast.exe`
3. 收集 FFmpeg / gRPC / protobuf 的 DLL（从 vcpkg 安装目录）
4. 收集 HDC 工具链（或要求用户预装，`hdc.exe` 及依赖）
5. 用 Inno Setup / NSIS 打包成安装包，或打包成绿色 zip

**注意**：投屏依赖设备侧的 `libscreen_casting.z.so`（scrcpy server，从 HOScrcpy SDK 提取），
需随程序一并分发，客户端运行时自动 push 到设备。

## 构建

> 完整的环境搭建与编译步骤见 [docs/build-guide.md](docs/build-guide.md)。

```bash
cmake -B build -S .
cmake --build build
```

Windows 下若 FFmpeg 不在 pkg-config 路径，可用 vcpkg：

```bash
vcpkg install ffmpeg[avcodec,avformat,swscale]:x64-windows
cmake -B build -S . -DCMAKE_TOOLCHAIN_FILE=<vcpkg>/scripts/buildsystems/vcpkg.cmake
```

## 目录结构

```
src/core/   # 设备管理、视频流、解码、输入控制
src/ui/     # 主窗口、渲染控件
docs/       # 架构设计文档
```

## 开发计划

- [ ] M1 可行性验证：HDC 屏幕采集 + 端口转发 + uinput 注入
- [ ] M2 MVP：投屏 + 鼠标点击/滑动控制
- [ ] M3 完善：录屏、剪贴板、文件传输、无线模式

详见 [docs/architecture.md](docs/architecture.md) 与项目根目录 `需求文档.md`。
