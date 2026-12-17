#!/bin/bash
# Needs a C compiler and ffmpeg. Writes docs/demo.gif and build/demo.mp4.
set -euo pipefail
cd "$(dirname "$0")/.."
LV=firmware/third_party/SenseCAP_Indicator_ESP32/components/lvgl
rm -rf build/frames; mkdir -p build/frames build/lv
DEFS=(-DLV_CONF_SKIP -DLV_COLOR_DEPTH=16 -DLV_USE_PERF_MONITOR=0 -DLV_FONT_MONTSERRAT_20=1 "-DLV_MEM_SIZE=(1024U*1024U)" -DLV_DISP_DEF_REFR_PERIOD=10)
if [ ! -f build/lv/lvgl.a ]; then
    (cd build/lv && find "../../$LV/src" -name '*.c' -print0 | xargs -0 -P 8 -n 12 cc -w -O2 -c "${DEFS[@]}" -I"../../$LV" && ar rcs lvgl.a ./*.o)
fi
cc -O2 -Wall "${DEFS[@]}" -DLV_LVGL_H_INCLUDE_SIMPLE -I"$LV" -Ifirmware/main tests/preview.c firmware/main/ui.c firmware/main/ui_settings.c firmware/main/icons.c firmware/main/fonts/*.c build/lv/lvgl.a -lm -o build/preview
build/preview build/frames
ffmpeg -y -loglevel error -framerate 25 -i build/frames/%04d.ppm -vf "fps=20,split[a][b];[a]palettegen[p];[b][p]paletteuse=dither=none" docs/demo.gif
ffmpeg -y -loglevel error -framerate 25 -i build/frames/%04d.ppm -vf "scale=1080:1080:flags=neighbor" -pix_fmt yuv420p build/demo.mp4
echo "docs/demo.gif and build/demo.mp4 written"
