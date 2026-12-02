# OmniCast 架构设计

## 1. 项目定位

鸿蒙手机（HarmonyOS NEXT / 7.0）USB 投屏与控制桌面客户端，对标 Android 生态的 scrcpy。

- **MVP 范围**：USB 投屏 + 鼠标点击/滑动控制
- **技术栈**：Qt 6（QWidget）+ FFmpeg + HDC 工具链
- **构建**：CMake

## 2. 整体数据流

```
┌─────────────┐          H.264 视频流（HDC 端口转发）          ┌─────────────┐
│  鸿蒙手机    │ ───────────────────────────────────────────▶ │  OmniCast │
│ (HarmonyOS) │                                              │   (Qt 客户端) │
│             │ ◀─────────────────────────────────────────── │             │
│ 屏幕采集编码 │          uinput 输入指令（HDC shell）          │ FFmpeg 解码  │
└─────────────┘                                              │ 渲染 + 输入  │
                                                             └─────────────┘
```

**去程（投屏）**：设备侧屏幕采集 → H.264 硬件编码 → HDC 端口转发（默认 5000）→ 客户端 FFmpeg 解码 → QWidget 渲染。

**回程（控制）**：客户端鼠标事件 → 坐标换算（窗口坐标 → 设备物理像素坐标）→ `uinput` 指令 → HDC shell 注入设备。

## 3. 模块划分

```
src/
├── main.cpp                  # 程序入口
├── core/                     # 核心逻辑（与 UI 解耦）
│   ├── DeviceManager          # 设备检测与管理（hdc list targets）
│   ├── ScreenStream           # 屏幕视频流接收（连接 HDC 转发端口）
│   ├── VideoDecoder           # FFmpeg H.264 解码
│   └── InputController        # uinput 输入注入 + 坐标映射
└── ui/                       # 界面层
    ├── MainWindow             # 主窗口（工具栏、状态栏）
    └── ScreenWidget           # 视频渲染控件（接收解码帧绘制）
```

### 3.1 DeviceManager
- 职责：调用 `hdc list targets` 枚举设备；获取设备信息（序列号、型号、分辨率）。
- 接口：`QList<DeviceInfo> listDevices()`、`bool connect(const DeviceInfo&)`。

### 3.2 ScreenStream
- 职责：设备侧采集服务部署 + gRPC 连接 + 视频流接收。
- 部署链路（已真机验证）：push `libscreen_casting.z.so` → `uitest start-daemon` →
  `fport tcp:5000 localabstract:scrcpy_grpc_socket`。
- gRPC：调用 `ScrcpyService.onStart`，流式接收 `ReplyMessage.data`（H.264）。
- 接口：`bool start(const QString& serial, int localPort = 5000)`、信号 `dataReady(QByteArray)`。

### 3.3 VideoDecoder
- 职责：用 FFmpeg 把 H.264 码流解码为 RGB 帧。
- 接口：`bool open()`、`QImage decode(const QByteArray& h264Data)`、`void close()`。

### 3.4 InputController
- 职责：把鼠标/键盘事件转换为 `uinput` 命令并下发。
- 坐标映射：`windowPoint → devicePoint`（按缩放比例 + 旋转换算）。
- 接口：`void tap(const QPoint&)`、`void swipe(const QPoint& from, const QPoint& to, int durationMs)`、`void key(int keyCode)`、`void text(const QString&)`。

### 3.5 MainWindow / ScreenWidget
- MainWindow：工具栏（连接、旋转、全屏、录屏、截屏、音量、设置）、状态栏（帧率/延迟）。
- ScreenWidget：接收 `VideoDecoder` 输出的 QImage 并绘制，转发鼠标事件给 InputController。

## 4. 关键 HDC 命令

```bash
hdc list targets                         # 枚举设备
hdc -t <serial> shell ...                # 指定设备执行 shell 命令
hdc shell uinput -M -m <x> <y>           # 鼠标移动
hdc shell uinput -M -c 0                 # 左键点击
hdc shell uinput -M -g <x1> <y1> <x2> <y2> <ms>   # 拖拽/滑动
hdc shell uinput -K <键码>               # 键盘按键
hdc shell uitest uiInput text "<中文>"   # 文本（含中文）输入
```

> 坐标单位为设备物理像素（px），原点在屏幕左上角。

## 5. 技术验证状态（见 docs/m1-probe-report.md）

| 技术点 | 状态 |
|--------|------|
| 设备枚举（hdc list targets） | ✅ 已实测 |
| 输入控制（uinput -T 触摸绝对坐标） | ✅ 已实测，语法确认 |
| 端口转发（fport/rport） | ✅ 命令可用 |
| 单帧截图（snapshot_display，1280×2832） | ✅ 已实测 |
| **实时屏幕流采集** | ⚠️ **核心阻塞项**：设备无 screenrecord，需自研/复用设备侧采集服务（HAP） |

> **架构关键调整**：实时投屏无法靠 shell 命令实现，项目需增加「设备侧采集组件」
> （ArkTS 采集屏幕 + H.264 编码 + socket 输出），客户端经 `fport` 端口转发接收码流。
> 建议直接研究/复用 HOScrcpy 的设备侧实现。

## 6. 参考项目

- **HOScrcpy**（gitcode.com/OpenHarmonyToolkitsPlaza/HOScrcpy）：最成熟的类 scrcpy 方案，120FPS、延迟 <100ms。**设备侧采集方案优先参考它**。
- **鸿镜**：OpenHarmony 投屏调试工具。
- **QtScrcpy**：Qt 实现的安卓 scrcpy 客户端（QWidget + OpenGL 渲染，UI 层可借鉴）。
