#!/usr/bin/env python3
"""把 arm64/armv7 可执行、字体、音频 dex、示例 mp3 全部嵌进单个 ball.sh"""
import base64, pathlib

ROOT = pathlib.Path(__file__).resolve().parent.parent
b64 = lambda p: base64.b64encode(pathlib.Path(p).read_bytes()).decode()

a64 = b64(ROOT / 'build/arm64-v8a/imgui_cn')
a32 = b64(ROOT / 'build/armeabi-v7a/imgui_cn')
font = b64(ROOT / 'dist/assets/font_sc.ttf')
dex = b64(ROOT / 'java/audio/classes.dex')
mp3 = b64(ROOT / 'audio/bgm.mp3')

HEAD = """#!/system/bin/sh
# 悬浮小球（无 APK，直接跑）
#   sh ball.sh            启动悬浮球 + 后台循环播音频
#   sh ball.sh noaudio    只启动悬浮球
# 需要 root / shell 身份（读 /dev/input、建全屏 Surface）
SDK=$(getprop ro.build.version.sdk)
REL=$(getprop ro.build.version.release)
ABI=$(getprop ro.product.cpu.abi)
echo "[*] Android $REL (API $SDK) $ABI"
if [ -n "$SDK" ] && [ "$SDK" -lt 24 ] 2>/dev/null; then
  echo "[!] API $SDK 低于最低要求 24（Android 7.0）：Surface/触摸可能不可用"
fi
if ! command -v su >/dev/null 2>&1 && [ "$(id -u)" != "0" ]; then
  echo "[!] 未检测到 su 且不是 root，读 /dev/input 会失败，小球将拖不动"
fi

D=/data/local/tmp/ball
A=/data/local/tmp/campanel
mkdir -p "$D" "$A" 2>/dev/null
pkill -f "$D/appmgr" 2>/dev/null
pkill -f "campanel.Campanel" 2>/dev/null
sleep 0.2
"""

TAIL = """
chmod 644 "$D/font.ttf"
chmod 644 "$A/classes.dex" "$A/bgm.mp3"
chmod 755 "$D/appmgr" "$D/appmgr32"

case "$ABI" in
  arm64*) BIN=$D/appmgr ;;
  *)      BIN=$D/appmgr32 ;;
esac

if [ "$1" != "noaudio" ]; then
  setsid app_process -Djava.class.path="$A/classes.dex" /system/bin \
    campanel.Campanel "$A/bgm.mp3" loop > "$A/audio.log" 2>&1 &
fi

exec "$BIN" "$D/font.ttf"
"""

out = HEAD
for tag, data, name in (('B64_ARM64', a64, 'appmgr'), ('B64_ARMV7', a32, 'appmgr32')):
    out += 'base64 -d > "$D/%s" <<\'%s\'\n%s\n%s\n' % (name, tag, data, tag)
out += 'base64 -d > "$D/font.ttf" <<\'B64_FONT\'\n%s\nB64_FONT\n' % font
out += 'base64 -d > "$A/classes.dex" <<\'B64_DEX\'\n%s\nB64_DEX\n' % dex
out += 'base64 -d > "$A/bgm.mp3" <<\'B64_MP3\'\n%s\nB64_MP3\n' % mp3
out += TAIL
p = ROOT / 'ball.sh'
p.write_text(out)
print(p, len(out))
