#!/usr/bin/env bash
# OmniCast macOS 打包脚本（在 macOS 上运行；CI 与本地通用）
# 产物：dist/OmniCast.app + dist/OmniCast-macos.dmg
# 依赖：Homebrew 中的 qt ffmpeg grpc protobuf openssl@3 android-platform-tools
set -e
cd "$(dirname "$0")/.."

QT_BIN="$(brew --prefix qt)/bin"
BUILD="build"
APP="dist/OmniCast.app"

echo "== 1. Release 编译 =="
cmake -B "$BUILD" -DCMAKE_BUILD_TYPE=Release >/dev/null
cmake --build "$BUILD" >/dev/null

echo "== 2. 组装 .app =="
rm -rf dist
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources"
cp "$BUILD/OmniCast.app/Contents/MacOS/OmniCast" "$APP/Contents/MacOS/"
cp "$BUILD/OmniCast.app/Contents/Info.plist" "$APP/Contents/" 2>/dev/null || true

# Qt 依赖部署
"$QT_BIN/macdeployqt" "$APP" -no-strip >/dev/null

# 设备侧采集 so（鸿蒙 gRPC 通道）
cp -r server "$APP/Contents/Resources/server"

# scrcpy server（安卓 scrcpy 视频流通道，平台无关；随仓库分发）
cp scrcpy-server "$APP/Contents/Resources/scrcpy-server"

# adb（安卓通道；brew 版自带依赖完整）
ADB_PATH="$(brew --prefix android-platform-tools)/bin/adb"
[ -f "$ADB_PATH" ] && cp "$ADB_PATH" "$APP/Contents/Resources/adb" && chmod +x "$APP/Contents/Resources/adb"

# hdc（鸿蒙通道；可选——未安装则用户自装，应用从 PATH 查找）
if [ -f "$HOME/hdc/hdc" ]; then
  mkdir -p "$APP/Contents/Resources/hdc"
  cp "$HOME/hdc/hdc" "$APP/Contents/Resources/hdc/hdc"
fi

# 图标
if [ -f resources/icons/app.icns ]; then
  cp resources/icons/app.icns "$APP/Contents/Resources/app.icns"
fi

echo "== 3. 生成 DMG =="
mkdir -p dist
hdiutil create -volname OmniCast -srcfolder "$APP" -ov -format UDZO dist/OmniCast-macos.dmg

echo "完成：dist/OmniCast-macos.dmg"
