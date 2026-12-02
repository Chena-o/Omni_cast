# M1 真机探测报告

> 探测时间：2026-11-30
> 设备：HUAWEI Mate 80（VYG-AL30）
> 系统：OpenHarmony 7.0.0.111（HarmonyOS NEXT）
> HDC：3.2.0c

## 一、环境与连接

| 项 | 结果 |
|----|------|
| hdc 可用性 | ✅ `hdc -v` → 3.2.0c |
| 设备枚举 | ✅ `hdc list targets` → `7GK0226304015163`（USB / Connected） |
| 设备信息 | 型号 VYG-AL30，产品名 HUAWEI Mate 80，OpenHarmony-7.0.0.111 |

## 二、屏幕采集能力

| 能力 | 结果 |
|------|------|
| 单帧截图 | ✅ `snapshot_display -f <path>` 成功，**分辨率 1280×2832** |
| 实时录屏 | ❌ 无 `screenrecord` 命令（仅 `snapshot_display`） |
| 端口转发 | ✅ `fport` / `rport` 可用（投屏流传输通道） |

**结论**：单帧截图可行，但**实时视频流需要设备侧采集服务**（HAP 应用 / 系统服务），
无法靠 shell 命令直接实现。这是 M1 剩余的核心工作，对标 HOScrcpy 的设备侧采集方案。

## 三、输入控制能力（uinput 实测语法）

触摸事件 `uinput -T` 采用**绝对坐标**（正是投屏坐标映射所需）：

```bash
uinput -T -c <x> <y>                      # 触摸点击（绝对坐标）
uinput -T -d <x> <y>                      # 按下
uinput -T -u <x> <y>                      # 释放
uinput -T -m <x1> <y1> <x2> <y2> [keep] [smooth]   # 平滑移动（支持三指）
uinput -T -g <x1> <y1> <x2> <y2> [press] [total]   # 拖拽
```

鼠标 `-M`（相对坐标，不适用于绝对坐标映射）、键盘 `-K`、手写笔 `-S`、触摸板 `-P` 亦可用。
文本输入：`uinput -K -t <text>`（帮助说明 text 不能与其他命令组合）。

## 四、对代码的影响（已完成修正）

| 模块 | 修正 |
|------|------|
| InputController | 从 `-M`（鼠标相对坐标）改为 `-T`（触摸绝对坐标） |
| ScreenWidget | 按下/抬起判定点击 vs 滑动（位移阈值 8px） |
| 分辨率 | 确认 1280×2832，可硬编码或从 snapshot_display 解析 |

## 五、M1 剩余待办

1. **实时屏幕流采集**（核心阻塞项）：需开发设备侧采集服务，用 ArkTS 采集屏幕 + H.264 编码，
   经 `fport` 端口转发到客户端。建议直接研究/复用 HOScrcpy 设备侧实现。
2. **键码映射**：返回/Home/多任务等物理键的键码值需实测确认。
3. **帧率/延迟压测**：采集服务就绪后，测 USB 下的最大帧率与端到端延迟。
4. Git Bash 路径转换：调用 hdc 时需 `MSYS_NO_PATHCONV=1` 前缀（否则设备路径被误转）。
