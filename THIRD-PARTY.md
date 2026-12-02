# 第三方组件与许可说明

OmniCast 自身代码采用 **GPL-3.0-or-later**（见 `LICENSE`）。
本文件说明项目使用/随包分发的第三方组件及其许可证。

## 源码依赖（动态链接）

| 组件 | 许可证 | 用途 |
|------|--------|------|
| Qt 6（Widgets / Network / Gui / Core） | LGPL-3.0 / 商业双许可 | UI 与渲染，动态链接 |
| FFmpeg（libavcodec / libavformat / libavutil / libswscale / libswresample） | LGPL-2.1+；本机 MSYS2 构建启用 x264/x265，为 **GPL-2.0+** 版本 | H.264 解码，动态链接 |
| gRPC / Abseil | Apache-2.0 | 与设备侧采集服务通信 |
| protobuf | BSD-3-Clause | 协议序列化 |
| MinGW-w64 运行时（libstdc++ / libgcc / libwinpthread） | GPL-3.0 + GCC Runtime Library Exception / Zlib 等 | C++ 运行时 |

> **发布包合规提示**：`dist/` 绿色包内附的是 GPL 构建的 FFmpeg 及其依赖 DLL。
> 分发该二进制包时须遵守 GPL：随包提供或书面承诺提供对应源码
> （MSYS2 各包源码见 <https://packages.msys2.org/>），并保留各组件的许可与版权声明。
> 若希望以非 GPL 方式分发，请改用 **LGPL 构建的 FFmpeg**（不含 x264/x265 等 GPL 组件）
> 并相应调整本项目许可。

## 随包分发的工具与设备侧组件

| 组件 | 来源 / 许可证 | 说明 |
|------|---------------|------|
| `server/libscrcpy_server_unix_6.4.z.so` | HOScrcpy SDK（MIT） | 鸿蒙设备侧屏幕采集服务，运行时 push 到设备 |
| `hdc/`（hdc.exe、libusb_shared.dll） | OpenHarmony 命令行工具（Apache-2.0；libusb 为 LGPL-2.1） | 鸿蒙设备连接 |
| `scrcpy/`（scrcpy、adb 等） | scrcpy：Apache-2.0；adb / platform-tools：Android SDK 许可 | 安卓投屏与设备连接 |

- HOScrcpy：<https://gitcode.com/OpenHarmonyToolkitsPlaza/HOScrcpy>（MIT，Copyright HOScrcpy authors）
- scrcpy：<https://github.com/Genymobile/scrcpy>（Apache-2.0，Copyright Genymobile）
- OpenHarmony：<https://gitee.com/openharmony>（Apache-2.0）

> 上述工具与 so 未纳入本仓库源码（打包时从本机安装目录收集），
> 其版权归各自作者所有，分发时须遵循对应许可条款。

## 参考实现

`docs/` 中的逆向分析与兼容性结论参考了 HOScrcpy（MIT）的公开实现，特此致谢。
