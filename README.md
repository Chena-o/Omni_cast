# OmniCast

鸿蒙 / 安卓手机 USB / 无线投屏与控制桌面客户端，对标 scrcpy。

- **鸿蒙（HarmonyOS NEXT / OpenHarmony）**：hdc + 设备侧采集服务 + gRPC H.264 视频流
- **安卓（Android）**：内置 adb + **scrcpy server 设备侧硬编码**（USB 8Mbps/60fps、无线 4Mbps/60fps），流畅度对标 scrcpy
- 视频流不可用时自动降级为**图片流**兜底（三段流水线并行），控制不受影响
- 平台：Windows 10/11 已发布；macOS 构建中（GitHub Actions 云构建）

## 功能

| 分类 | 功能 |
|------|------|
| 投屏 | scrcpy 设备侧硬编码视频流（安卓）；gRPC 视频流（鸿蒙）；横竖屏自动适配；画面缩放（±/1:1/滚轮）；窗口高度取屏幕 3/5 并锁定宽高比 |
| 控制 | 鼠标单击 = 触摸点击，按住拖动 = 滑动；**键盘输入映射**（打字/回车/退格/方向键）；返回 / 主页 / 任务台 / 音量± / 电源 |
| 中文输入 | 鸿蒙 `uitest uiInput text` 直注；安卓 ADBKeyboard 输入法（已安装才启用，断开还原原输入法）；投屏窗口支持电脑输入法切换 |
| 无线投屏 | 鸿蒙（`tmode port` + `tconn`）与安卓（`adb tcpip` + `connect`）USB 一键切 Wi-Fi；记住目标断线自动重连；切换后自动关闭 USB 窗口无缝接管 |
| 设备面板 | 设备列表按连接方式分类（全部/USB/无线下拉过滤），同一设备 USB 优先；重连进度实时显示；刷新触发立即重连 |
| 兜底 | 无设备连接时显示设备列表窗口，插入后自动隐藏 |
| 画面工具 | 截屏（PNG）、录屏（H.264 裸流） |
| 外观 | 苹果暗色主题（macOS Dark Mode 风格）+ 深色标题栏 + 自定义图标；托盘常驻 |
| 稳定性 | 多窗口互不干扰；切换无线不闪退；视频会话断线自动重连；退出自动断开所有无线连接 |

## 技术栈

Qt 6（Widgets/Network）· FFmpeg（H.264 解码）· gRPC + protobuf（设备侧采集通信）· CMake + Ninja · MinGW-w64

## 目录结构

```
src/core/     设备枚举(DeviceManager/DeviceHub)、鸿蒙视频流(ScreenStream)、
              安卓视频流(AndroidStream)、图片流兜底(ImageStream)、
              解码(VideoDecoder)、输入注入(InputController)、录屏(ScreenRecorder)
src/ui/       投屏窗口(MirrorWindow)、生命周期与兜底窗口(MainWindow)、
              渲染控件(ScreenWidget)、深色主题(Theme)
src/proto/    设备侧采集服务 gRPC 协议
server/       设备侧采集 so（libscrcpy_server_unix_6.4.z.so，运行时自动 push 到设备）
resources/    应用图标（ico/png）、rc、qrc
scripts/      pack-windows.sh（Windows 打包）、pack-macos.sh（macOS 打包）、make_icon.py
.github/      GitHub Actions：macOS 云构建（.app + .dmg）
scrcpy-server scrcpy 设备侧采集服务（随仓库/安装包分发）
docs/         架构、构建指南、7.0 兼容性分析、逆向分析、需求文档
```

## 构建

> 完整环境搭建步骤见 [docs/build-guide.md](docs/build-guide.md)。

依赖：Qt 6（MinGW 版）、CMake 3.21+、Ninja、MinGW-w64、FFmpeg 与 gRPC/protobuf 开发库（Windows 上可用 MSYS2 `mingw-w64-x86_64-{ffmpeg,grpc,protobuf}`，通过 pkg-config 发现）、HDC 工具链。

```bash
export PATH="<Qt>/Tools/mingw1510_64/bin:<Qt>/6.12.1/mingw_64/bin:/c/msys64/mingw64/bin:$PATH"
cmake -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
```

构建后设备侧 `server/` 会自动拷贝到 `build/`，可直接运行 `build/OmniCast.exe`（运行时 DLL 需先用 windeployqt 收集到该目录）。

## 打包（Windows 绿色包）

```bash
bash scripts/pack-windows.sh
```

产出 `dist/OmniCast/`（免安装目录）与 `dist/OmniCast-windows.zip`，内置 Qt/FFmpeg/gRPC 全部 DLL、Qt 插件、设备侧 so、hdc、scrcpy+adb，解压即用。

> 脚本内的 `QT_BIN / MSYS / HDC` 路径为当前开发机配置，换机器需按实际安装路径调整。

### macOS（云构建）

构建运行在 GitHub Actions（`.github/workflows/macos-build.yml`）：push 自动触发或在 Actions 页手动触发，产物为 `OmniCast-macos.dmg`（Artifacts 下载）。本地构建需 macOS 12+ 与 Homebrew 依赖（qt ffmpeg grpc protobuf openssl@3 android-platform-tools），运行 `bash scripts/pack-macos.sh`。

注意：macOS 包目前默认不含 hdc（鸿蒙通道），需自装后置于应用 `Resources/hdc` 或 PATH；安卓通道开箱即用。

## 使用

1. 手机开启开发者模式与 USB 调试，数据线连接电脑（首次需在手机上允许调试）
2. 双击 `OmniCast.exe`，程序自动检测并投屏
3. 鼠标点击/拖动操控手机；键盘直接打字（中文：电脑切中文输入法；安卓需设备已装 ADBKeyboard）
4. 「无线投屏」：USB 设备一键切 Wi-Fi（成功后可拔线），或手动连接 `IP:端口`；已保存目标断线自动重连
5. 侧栏按钮执行按键、截屏、录屏、缩放等操作；设备列表可按 USB/无线过滤

## 已知限制

- **OpenHarmony 7.0 视频流不可用**：现有 server 的 `VirtualScreenOption` 结构体布局与 7.0 不兼容（`CreateVirtualScreen` ABI 变化），自动走图片流兜底（USB 约 2 fps，无线视链路而定）。拿到匹配 7.0 的 server 后视频流无需改动即可恢复，详见 [docs/7.0-compat.md](docs/7.0-compat.md)
- **安卓中文输入依赖 ADBKeyboard**：`adb input text` 不支持非 ASCII。设备已装 ADBKeyboard 时自动启用（输入后还原原输入法）；未安装时仅支持英文，可自行安装后自动识别
- **部分机型无线 adb 带宽受限**（如部分 ColorOS 设备），视频流不可用时以图片兜底，帧率受链路带宽限制
- 剪贴板同步、文件传输尚未实现；Android 11+ 纯无线调试配对（免 USB）未做 UI
- macOS 版构建链路已就绪（GitHub Actions 云构建），首发仅 Windows

## 开发计划

- [x] M1 可行性验证：HDC 屏幕采集 + 端口转发 + 输入注入
- [x] M2 MVP：投屏 + 鼠标控制 + 多设备热插拔
- [x] 无线投屏：鸿蒙 + 安卓（一键切换 / 断线自动重连 / 切换无缝接管）
- [x] M3 键盘与中文输入（含 ADBKeyboard 方案）
- [x] M3.5 安卓视频流重写：scrcpy server 设备侧硬编码（对标 scrcpy 流畅度）
- [x] macOS 构建链路（GitHub Actions 云构建 + .dmg 打包脚本）
- [ ] M4 macOS 首个构建出包、剪贴板同步、文件传输
- [ ] M5 7.0 视频流适配、Android 11+ 纯无线配对 UI

## 许可证

本项目采用 **GPL-3.0-or-later**，Copyright (C) 2026 chenao_mt。全文见 [LICENSE](LICENSE)。

选用 GPL-3.0 的原因：发布包内附的 FFmpeg 为启用 x264/x265 的 GPL 构建，动态链接后整体二进制受 GPL 约束。

第三方组件（Qt、FFmpeg、gRPC/protobuf、HOScrcpy 设备侧 so、hdc、scrcpy/adb）的许可与分发注意事项见 [THIRD-PARTY.md](THIRD-PARTY.md)。
