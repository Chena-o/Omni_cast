#!/usr/bin/env bash
# OmniCast Windows 绿色包打包脚本（Git Bash 运行）
# 产物：dist/OmniCast/（免安装目录）+ dist/OmniCast-windows.zip
set -e
cd "$(dirname "$0")/.."

QT_BIN="/d/Tools/Qt/6.12.1/mingw_64/bin"
MSYS="/c/msys64/mingw64/bin"
HDC="/d/HDC/command-line-tools/sdk/default/openharmony/toolchains"
BUILD="build"
DIST="dist/OmniCast"

echo "== 1. Release 编译 =="
export PATH="/d/Tools/Qt/Tools/mingw1510_64/bin:$QT_BIN:/c/msys64/mingw64/bin:$PATH"
/d/Tools/Qt/Tools/CMake_64/bin/cmake.exe -B "$BUILD" -G Ninja -DCMAKE_MAKE_PROGRAM=D:/Tools/Qt/Tools/Ninja/ninja.exe -DCMAKE_BUILD_TYPE=Release >/dev/null
/d/Tools/Qt/Tools/CMake_64/bin/cmake.exe --build "$BUILD" >/dev/null

echo "== 2. 组装目录 =="
rm -rf dist
mkdir -p "$DIST"
cp "$BUILD/OmniCast.exe" "$DIST/"
cp "$BUILD"/*.dll "$DIST/"                      # Qt + FFmpeg + gRPC + absl + 运行时（已验证组合）
for d in platforms imageformats styles iconengines generic tls networkinformation; do
  [ -d "$BUILD/$d" ] && cp -r "$BUILD/$d" "$DIST/"
done
cp -r server "$DIST/"                            # 设备侧采集 so（随仓库分发）
mkdir -p "$DIST/apk"                             # 安卓中文输入用的 ADBKeyboard
cp resources/apk/ADBKeyboard.apk "$DIST/apk/"
mkdir -p "$DIST/hdc"                            # 随包 hdc，免配置
cp "$HDC/hdc.exe" "$HDC/libusb_shared.dll" "$DIST/hdc/"
mkdir -p "$DIST/scrcpy"                          # 随包 scrcpy+adb，安卓投屏免配置
cp -r /d/Tools/scrcpy-win64-v4.1/. "$DIST/scrcpy/"

echo "== 3. windeployqt 补齐 Qt 插件 =="
"$QT_BIN/windeployqt.exe" --release --no-translations "$DIST/OmniCast.exe" >/dev/null
# absl 需要 MSYS2 版 libwinpthread（pthread_cond_timedwait64），覆盖 windeployqt 可能带入的版本
cp "$MSYS/libwinpthread-1.dll" "$DIST/"

echo "== 4. 说明文档 =="
cat > "$DIST/使用说明.txt" <<'EOF'
OmniCast — 鸿蒙手机 USB 投屏与控制（Windows 绿色版）

运行：双击 OmniCast.exe（无需安装 Qt / FFmpeg / hdc / adb / scrcpy，已内置）。
多设备：程序每 2 秒自动检测插入的鸿蒙(hdc)与安卓(adb)设备，
      勾选「插入设备自动投屏」后，每台设备自动打开一个投屏窗口；
      插入多台即显示多个画面，拔出自动关闭。
      安卓设备使用内置 scrcpy（流畅、可鼠标控制）；鸿蒙设备用内置管线。
连接：手机开启开发者模式与 USB 调试，用数据线连接电脑。
      首次使用请在手机上允许 USB 调试。

说明：
- 鸿蒙视频流不可用时（如 OpenHarmony 7.0 暂无兼容采集组件）自动切换图片流，
  帧率较低但点击 / 滑动控制不受影响。
- 鼠标左键单击 = 触摸点击；按住拖动 = 滑动。
- hdc / adb / scrcpy 均已内置，程序优先使用内置版本。
EOF

echo "== 5. 压缩 =="
powershell -NoProfile -Command "Compress-Archive -Path 'dist/OmniCast' -DestinationPath 'dist/OmniCast-windows.zip' -Force"
echo "完成：dist/OmniCast-windows.zip"
du -sh "$DIST" dist/OmniCast-windows.zip