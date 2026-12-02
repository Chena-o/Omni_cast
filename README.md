# OmniCast

鸿蒙 / 安卓手机 USB 投屏与控制桌面客户端（Windows），对标 scrcpy。

- **鸿蒙（HarmonyOS NEXT / OpenHarmony）**：hdc + 设备侧采集服务 + gRPC H.264 视频流
- **安卓（Android）**：内置 adb，`screenrecord` H.264 流
- 视频流不可用时自动降级为**图片流**兜底（三段流水线并行，约 1.8 fps），控制不受影响

## 功能

| 分类 | 功能 |
|------|------|
| 投屏 | 双管线实时投屏；横竖屏自动适配（方向变化重启编码会话）；画面缩放（±/1:1/滚轮）；窗口高度取屏幕 3/5 并锁定宽高比 |
| 控制 | 鼠标单击 = 触摸点击，按住拖动 = 滑动；返回 / 主页 / 任务台 / 音量± / 电源 |
| 多设备 | 每 2 秒热插拔检测；插入自动投屏（可关）；每台设备独立窗口；拔出自动关闭 |
| 无线投屏 | 鸿蒙（`tmode port` + `tconn`）与安卓（`adb tcpip` + `connect`）均支持 USB 一键切 Wi-Fi；记住目标断线自动重连；无线窗口断网不闪断 |
| 设备面板 | 侧栏「展开设备列表」→ 右侧关联窗口（随主窗移动/缩放），含设备树、刷新、全部断开 |
| 兜底 | 无设备连接时显示设备列表窗口，插入后自动隐藏 |
| 画面工具 | 截屏（PNG）、录屏（H.264 裸流） |
| 外观 | 深色主题 + Windows 深色标题栏 + 自定义图标；托盘常驻 |
| 稳定性 | 「全部断开」强杀采集子进程且不重新枚举设备，UI 不阻塞 |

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
scripts/      pack-windows.sh（打包）、make_icon.py（生成图标）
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

## 使用

1. 手机开启开发者模式与 USB 调试，数据线连接电脑（首次需在手机上允许调试）
2. 双击 `OmniCast.exe`，程序自动检测并投屏
3. 鼠标点击/拖动操控手机；侧栏按钮执行按键、截屏、录屏、缩放等操作

## 已知限制

- **OpenHarmony 7.0 视频流不可用**：现有 server 的 `VirtualScreenOption` 结构体布局与 7.0 不兼容（`CreateVirtualScreen` ABI 变化），当前自动走图片流。拿到匹配 7.0 的 server 后视频流无需改动即可恢复，详见 [docs/7.0-compat.md](docs/7.0-compat.md)
- **图片流帧率上限约 2 fps**：设备侧 `snapshot_display` 单次约 0.5 秒，降分辨率无效；已用三段流水线把 1.48 fps 提到 1.86 fps
- 键盘/中文输入、剪贴板同步、文件传输尚未实现；安卓无线需先从 USB 连接过的设备切换（Android 11+ 纯无线调试配对未做 UI）
- 仅支持 Windows 10/11

## 开发计划

- [x] M1 可行性验证：HDC 屏幕采集 + 端口转发 + 输入注入
- [x] M2 MVP：投屏 + 鼠标控制 + 多设备热插拔
- [x] 无线投屏：鸿蒙 + 安卓（一键切换 / 断线自动重连 / 无线码率自适应）
- [ ] M3 完善：键盘/中文输入、剪贴板、文件传输
- [ ] M4 发布：7.0 视频流适配、稳定性优化

详见 [docs/architecture.md](docs/architecture.md) 与 [docs/需求文档.md](docs/需求文档.md)。

## 许可证

本项目采用 **GPL-3.0-or-later**，Copyright (C) 2026 chenao_mt。全文见 [LICENSE](LICENSE)。

选用 GPL-3.0 的原因：发布包内附的 FFmpeg 为启用 x264/x265 的 GPL 构建，动态链接后整体二进制受 GPL 约束。

第三方组件（Qt、FFmpeg、gRPC/protobuf、HOScrcpy 设备侧 so、hdc、scrcpy/adb）的许可与分发注意事项见 [THIRD-PARTY.md](THIRD-PARTY.md)。
