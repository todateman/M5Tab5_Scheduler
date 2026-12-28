#!/bin/sh
# src/main.cpp を PC 向けにビルドし、擬似スクリーンショットを docs/ に出力する。
#
#   ./tools/sim/build.sh            # ビルドして撮影（2026/10/24 13:50:00 の画面）
#   ./tools/sim/build.sh "2026/10/25 12:40:00"
#   ./tools/sim/build.sh "2026/10/25 12:40:00" d1   # SenseCAP Indicator D1（docs/d1/ に出力）
#   ./tools/sim/build.sh speech     # 読み上げの試験（音声は tools/sim/build/speech_tab5/ に出力）
#   ./tools/sim/build.sh speech d1  # 同じく D1（speech_d1/ に出力）
#
# 必要なもの: clang++、SDL2 のヘッダーとライブラリ（macOS は `brew install sdl2`）、
#             一度 PlatformIO でビルドして .pio/libdeps に取得済みの M5GFX と KoyoriNano
set -eu

ROOT=$(cd "$(dirname "$0")/../.." && pwd)
SIM="$ROOT/tools/sim"
OUT="$SIM/build"
TIME="${1:-2026/10/24 13:50:00}"
BOARD="${2:-tab5}"
MAIN=sim_main
if [ "$TIME" = speech ]; then
  MAIN=speech_test
fi

case "$BOARD" in
  tab5) DEFINE=BOARD_TAB5;        DOCS="$ROOT/docs" ;;
  d1)   DEFINE=BOARD_SENSECAP_D1; DOCS="$ROOT/docs/d1" ;;
  *)    echo "機種は tab5 か d1 を指定してください: $BOARD" >&2; exit 1 ;;
esac

# M5GFX はどちらの env のものでもよい（PC 用の部分だけを使う）
M5GFX=""
for env in esp32-p4 sensecap-d1; do
  if [ -d "$ROOT/.pio/libdeps/$env/M5GFX/src" ]; then
    M5GFX="$ROOT/.pio/libdeps/$env/M5GFX/src"
    break
  fi
done
SDL_PREFIX=$(brew --prefix sdl2 2>/dev/null || echo /usr/local)

if [ -z "$M5GFX" ]; then
  echo "M5GFX が見つかりません。先に PlatformIO でビルドしてください" >&2
  exit 1
fi

CFLAGS="-O2 -w -I$M5GFX -I$SDL_PREFIX/include"
CXXFLAGS="$CFLAGS -std=c++17"

# 音声合成は実機と同じものを使う（スピーカーへの出力だけ tools/sim/stubs で置き換える）
KOYORI=""
for env in esp32-p4 sensecap-d1; do
  if [ -d "$ROOT/.pio/libdeps/$env/KoyoriNano/src" ]; then
    KOYORI="$ROOT/.pio/libdeps/$env/KoyoriNano/src"
    break
  fi
done
if [ -z "$KOYORI" ]; then
  echo "KoyoriNano が見つかりません。先に PlatformIO でビルドしてください" >&2
  exit 1
fi
KOYORI_SRCS="$KOYORI/KoyoriNano.cpp $KOYORI/KoyoriVoice.cpp $KOYORI/koyori.cpp $KOYORI/frontend/reading.cpp"

mkdir -p "$OUT/lib"
for src in \
  lgfx/v1/LGFXBase.cpp lgfx/v1/LGFX_Sprite.cpp lgfx/v1/LGFX_Button.cpp lgfx/v1/lgfx_fonts.cpp \
  lgfx/v1/misc/common_function.cpp lgfx/v1/misc/DividedFrameBuffer.cpp \
  lgfx/v1/misc/pixelcopy.cpp lgfx/v1/misc/SpriteBuffer.cpp \
  lgfx/v1/panel/Panel_Device.cpp lgfx/v1/platforms/sdl/common.cpp \
  lgfx/utility/lgfx_miniz.c lgfx/utility/lgfx_pngle.c lgfx/utility/lgfx_qoi.c \
  lgfx/utility/lgfx_qrcode.c lgfx/utility/lgfx_tjpgd.c \
  lgfx/Fonts/IPA/lgfx_font_japan.c lgfx/Fonts/efont/lgfx_efont_ja.c lgfx/Fonts/efont/lgfx_efont_cn.c \
  lgfx/Fonts/efont/lgfx_efont_kr.c lgfx/Fonts/efont/lgfx_efont_tw.c
do
  obj="$OUT/lib/$(echo "$src" | tr '/' '_').o"
  if [ ! -f "$obj" ]; then
    echo "compile $src"
    case "$src" in
      *.c)   clang   $CFLAGS   -c "$M5GFX/$src" -o "$obj" ;;
      *.cpp) clang++ $CXXFLAGS -c "$M5GFX/$src" -o "$obj" ;;
    esac
  fi
done

echo "compile src/main.cpp (tools/sim/$MAIN.cpp)"
# shellcheck disable=SC2086  # CXXFLAGS と KOYORI_SRCS は空白で分割する
clang++ $CXXFLAGS -DSIM_BUILD -D$DEFINE -I"$SIM/stubs" -I"$ROOT/include" -I"$KOYORI" "$SIM/$MAIN.cpp" $KOYORI_SRCS "$OUT"/lib/*.o \
  -L"$SDL_PREFIX/lib" -lSDL2 -o "$OUT/${BOARD}_$MAIN"

if [ "$MAIN" = speech_test ]; then
  mkdir -p "$OUT/speech_$BOARD"
  "$OUT/${BOARD}_$MAIN" "$OUT/speech_$BOARD" "$ROOT/microsd"
  exit
fi

mkdir -p "$DOCS"
"$OUT/${BOARD}_$MAIN" "$DOCS" "$ROOT/microsd" "$TIME"
