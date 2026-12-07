#!/bin/sh
# 桌面渲染预览：./tools/preview.sh [scene] [out.png]
set -e
cd "$(dirname "$0")/.."
mkdir -p /tmp/deskstub/sys
cat > /tmp/deskstub/sys/system_properties.h <<'HD'
#pragma once
#include <string.h>
#define PROP_VALUE_MAX 92
#ifdef __cplusplus
extern "C" {
#endif
int __system_property_get(const char *name, char *value);
#ifdef __cplusplus
}
#endif
HD
cp dist/assets/font_sc.ttf /tmp/deskstub/font.ttf
g++ -std=c++20 -fno-rtti -w -DIMGUI_IMPL_OPENGL_ES3 -DIMGUI_DEFINE_MATH_OPERATORS \
  -I/tmp/deskstub -Isrc -Imodules -Iincludes -Ithird_party/imgui -Ithird_party/imgui/backends \
  tools/preview_harness.cpp \
  third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp third_party/imgui/imgui_tables.cpp \
  third_party/imgui/imgui_widgets.cpp third_party/imgui/backends/imgui_impl_opengl3.cpp \
  -lEGL -lGLESv2 -lpthread -o /tmp/deskstub/app
LIBGL_ALWAYS_SOFTWARE=1 /tmp/deskstub/app "${1:-0}" /tmp/deskstub/font.ttf > /dev/null
python3 - "$2" <<'PY'
import sys
from PIL import Image
raw = open('/tmp/deskstub/app.raw', 'rb').read()
out = sys.argv[1] if len(sys.argv) > 1 and sys.argv[1] else 'preview_appmgr.png'
Image.frombytes('RGBA', (720, 1600), raw).transpose(Image.FLIP_TOP_BOTTOM).convert('RGB').save(out)
print('saved', out)
PY
