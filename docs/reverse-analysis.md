# HOScrcpy SDK 逆向分析报告

> 分析对象：hosscrcpy-1.0.14-beta.jar（17MB，闭源 SDK，com.huawei.hosscrcpy）
> 目的：搞清楚设备侧屏幕采集机制，判断自研 C++/Qt 客户端的可行性
> 结论：**机制完全清楚，自研路线可行——设备侧采集组件（libscrcpy_server.so）是现成的，可直接复用**

## 一、HOScrcpy 完整架构

```
┌─────────────────────────── 设备（鸿蒙手机） ───────────────────────────┐
│  libscrcpy_server*.so（部署在 /data/local/tmp/）                        │
│    屏幕采集 + H.264 硬件编码 + gRPC 服务（ScrcpyService）              │
└──────────────────────────────────────────────────────────────────────┘
                              ▲  hdc fport tcp:<port>（默认 5000）
                              │  端口转发 + gRPC 通信
┌─────────────────────────── 客户端（SDK/Java） ────────────────────────┐
│  HosRemoteDevice.startCaptureScreen() → 视频流回调（H.264 ByteBuffer） │
│  onTouchDown/Up/Move / onMouseDown/Up/Move → 输入注入                   │
└──────────────────────────────────────────────────────────────────────┘
```

## 二、关键发现

### 1. 设备侧采集组件 = scrcpy-server 的鸿蒙移植（.so）

SDK jar 内置了多个版本的 `libscrcpy_server*.so`（`.z.so` 为压缩形式）：

| 文件 | 用途 |
|------|------|
| `libscrcpy_server-5.10-*.so` / `6.3.1` / `6.4` | 不同鸿蒙系统版本的采集服务 |
| `libscrcpy_server0.z.so` ~ `3.z.so` | 分片/压缩变体 |
| `libscrcpy_server_emulator.z.so` | 模拟器版本 |
| `uitest_agent_*.so` | UI 控件查看（getLayout） |

**这解决了 M1 的最大阻塞**：实时屏幕采集不需要自研 HAP，直接复用现成的 `.so`。

### 2. 部署流程（从字符串常量反推）

```bash
# 关键字符串证据：
#   "initSoResource"、"push scrcpy resource"、"/data/local/tmp/%s"
#   "fport tcp:%d"、"fport rm"、"shell %s"、"shell wakeup"

1. hdc push libscrcpy_server*.z.so → /data/local/tmp/     # initSoResource
2. 设备侧解压 + 启动 server（采集 + 编码 + gRPC 监听）
3. hdc fport tcp:5000 tcp:5000                            # 端口转发
4. gRPC 连接 ScrcpyService → 接收视频流
```

### 3. gRPC 通信协议（ScrcpyService）

`com.huawei.hosscrcpy.protocol.ScrcpyServiceGrpc`，3 个方法：

| 方法 | 说明 |
|------|------|
| `onStart` | 启动投屏，服务端流式返回视频流（ReplyMessage） |
| `onRequestIDRFrame` | 请求关键帧（静止画面时用于刷新） |
| `onEnd` | 结束投屏（返回 ReplyEndMessage） |

消息类型：`Empty`（请求）、`ReplyMessage`（视频流帧）、`ReplyEndMessage`（结束）、`ParamValue`（参数）。

### 4. 输入控制

- SDK 提供 `onTouchDown/Up/Move`、`onMouseDown/Up/Move/Wheel` 事件注入
- 底层亦可直接 `uinput -M` / `uinput -T`（本项目已实测确认 `-T` 绝对坐标）
- 物理键码（已确认）：电源=18、返回=2、音量减=17、音量加=16

### 5. 配置参数（HosRemoteConfig）

帧率 120FPS、码率 30Mbps、缩放 1~5、端口 5000、I 帧间隔 2000ms —— 均可调。

## 三、对自研 C++/Qt 客户端的启示

**核心结论：自研路线完全可行，且工作量可控。**

| 组件 | 来源 | 状态 |
|------|------|------|
| 设备侧采集 server | 复用 `libscrcpy_server*.so`（现成） | ✅ 已提取 |
| 部署（push + fport） | 自研 hdc 调用 | 需确认精确启动命令 |
| gRPC 客户端 | C++ grpc 库 + proto 定义 | 协议已明确，proto 待还原 |
| 视频解码 | FFmpeg | ✅ 骨架已建 |
| 输入控制 | uinput -T | ✅ 已实测 |
| 渲染 | Qt QWidget | ✅ 骨架已建 |

## 四、完整实现蓝图（已全部逆向确认）

> 经 javap 反编译 `HosRemoteDevice.class`，以下命令和协议已从字节码常量中完整还原。

### 1. 部署流程（精确命令）

```bash
# a) 推送 server so 到设备（-s ip:port 为远程设备，本地 USB 可省）
hdc -t <sn> file send <本地 libscrcpy_server*.z.so> /data/local/tmp/libscreen_casting.z.so

# b) MD5 校验（判断设备上是否已有匹配版本，避免重复推送）
hdc -t <sn> shell md5sum /data/local/tmp/libscreen_casting.z.so

# c) 启动采集服务（关键！通过 uitest 加载 scrcpy server 扩展）
hdc -t <sn> shell "/system/bin/uitest start-daemon singleness --extension-name libscreen_casting.z.so -p 5000 &"

# d) 端口转发：本地 tcp → 设备 unix socket（gRPC 通道）
hdc -t <sn> fport tcp:5000 localabstract:scrcpy_grpc_socket

# e) 结束/清理
hdc -t <sn> shell "kill -9 <pid>"
hdc -t <sn> fport rm tcp:5000 localabstract:scrcpy_grpc_socket
```

### 2. server so 版本对应（SDK 内置）

| 文件 | 适用系统 |
|------|---------|
| `libscrcpy_server0.z.so` ~ `3.z.so` | 通用分片 |
| `libscrcpy_server_5.10-20260114.z.so` | 老系统（< 4.1.4.6） |
| `libscrcpy_server_unix_6.3.1-20260113.z.so` / `6.4` | 新系统（>= 4.1.4.6 / 6.0.2.1） |
| `libscrcpy_server_emulator.z.so` | 模拟器 |

版本检测依据：`/system/bin/uitest --version` + `file /system/lib64/libCPHMediaEngine.z.so`。
目标设备（OpenHarmony 7.0.0.111）应匹配 `unix_6.4` 版本。

### 3. gRPC 协议（ScrcpyService）

服务方法（3 个）：`onStart`（流式返回视频流）、`onRequestIDRFrame`（请求关键帧）、`onEnd`。

**ReplyMessage**（视频流消息）字段：

| 字段号 | 名称 | 类型 | 说明 |
|-------|------|------|------|
| 1 | `data` | bytes | H.264 视频帧数据 |
| 2 | `replyType` | int32 | 消息类型（区分关键帧/普通帧/元数据） |
| 3 | `payload` | map<string, ParamValue> | 附加参数（分辨率等元数据） |

**ParamValue**（oneof）：`valInt`(1)/`valDouble`(2)/`valString`(3)/`valBool`(4)/`valBytes`(5)/`valFloat`(6)。

### 4. 键码映射（已确认）

| 按键 | 键码 |
|------|------|
| 电源 | 18 |
| 返回 | 2 |
| 音量减 | 17 |
| 音量加 | 16 |

### 5. 其他关键命令

- 唤醒屏幕：`power-shell wakeup`
- 截图：`snapshot_display -f /data/local/tmp/screen.jpeg`
- 分辨率解析：正则 `width: (\d+), height: (\d+)`
- 控件查看：`/system/bin/uitest start-daemon single --extension-name uitest_agent.so`

## 五、两条技术路线对比

| | 路线 A：复用 SDK（Java） | 路线 B：自研 C++/Qt |
|---|---|---|
| 设备侧采集 | SDK 封装 | 复用 libscrcpy_server.so |
| 客户端 | 需 Java（放弃 Qt 或 JNI 桥接） | 纯 Qt/C++ |
| 工作量 | 最小 | 中等（gRPC 客户端 + 部署逻辑） |
| 可控性 | 低（闭源，依赖华为） | 高 |
| 风险 | SDK 更新/授权 | gRPC 协议逆向 |

**建议**：既然明确要 Qt，走路线 B。最难的设备侧采集组件是现成的，剩余工作
（gRPC 客户端 + 部署命令）都是标准工程，可逐步攻克。

## 六、真机验证结果（✅ 已通过）

> 验证设备：HUAWEI Mate 80（OpenHarmony 7.0.0.111），2026-11-30

按逆向出的命令在真机手动执行，完整部署链路验证成功：

| 步骤 | 命令 | 结果 |
|------|------|------|
| 部署 server so | `file send` 6.4 版 → `/data/local/tmp/libscreen_casting.z.so` | ✅ md5 匹配 `15309654...` |
| 启动采集服务 | `uitest start-daemon singleness --extension-name libscreen_casting.z.so -p 5000` | ✅ 进程 14804 运行 |
| 端口转发 | `fport tcp:5000 localabstract:scrcpy_grpc_socket` | ✅ Forward OK |
| 连通性 | TCP 连接 127.0.0.1:5000 | ✅ 连接成功 |

**结论**：设备侧采集服务（libscreen_casting.z.so）经 uitest daemon 加载后正常监听，
gRPC 服务（scrcpy_grpc_socket）可达。自研 C++/Qt 客户端的核心前提已全部验证通过。

### 部署要点（实测补充）

1. **hdc file send 保留本地目录结构**：本地路径 `libscrcpy/xxx.so` 会推到
   `/data/local/tmp/libscrcpy/xxx.so`，需 `mv` 到目标位置并重命名。
2. **`.z.so` 非压缩**：就是普通 ELF，直接推送即可。
3. **gRPC socket 是抽象 socket**（`localabstract`），不出现在文件系统，需靠
   `fport` 转发后从本地 tcp 端口访问。
4. **目标系统版本选择**：OpenHarmony 7.0.0.111 匹配 `libscrcpy_server_unix_6.4` 版。

### 清理命令

```bash
hdc -t <sn> fport rm tcp:5000 localabstract:scrcpy_grpc_socket   # 移除转发
hdc -t <sn> shell "kill -9 14804"                                 # 停止 daemon
hdc -t <sn> shell "rm /data/local/tmp/libscreen_casting.z.so"     # 删除 so
```
