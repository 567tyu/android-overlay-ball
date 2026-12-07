#!/bin/sh
set -e
cd "$(dirname "$0")/.."
mkdir -p /tmp/deskstub
cp dist/assets/font_sc.ttf /tmp/deskstub/font.ttf
g++ -std=c++20 -fno-rtti -w -DIMGUI_IMPL_OPENGL_ES3 -DIMGUI_DEFINE_MATH_OPERATORS \
  -Isrc -Imodules -Iincludes -Ithird_party/imgui -Ithird_party/imgui/backends \
  tools/preview.cpp third_party/imgui/imgui.cpp third_party/imgui/imgui_draw.cpp \
  third_party/imgui/imgui_tables.cpp third_party/imgui/imgui_widgets.cpp \
  third_party/imgui/backends/imgui_impl_opengl3.cpp -lEGL -lGLESv2 -lpthread -o /tmp/deskstub/ball
LIBGL_ALWAYS_SOFTWARE=1 /tmp/deskstub/ball /tmp/deskstub/font.ttf >/dev/null
python3 - "${1:-preview_ball.png}" <<'PY'
import sys
from PIL import Image
raw = open('/tmp/deskstub/ball.raw','rb').read()
Image.frombytes('RGBA',(720,1600),raw).transpose(Image.FLIP_TOP_BOTTOM).convert('RGB').save(sys.argv[1])
print('saved', sys.argv[1])
PY
