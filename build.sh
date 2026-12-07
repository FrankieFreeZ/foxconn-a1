#!/bin/bash
# A1 air purifier custom firmware build script
# 用法: ./build.sh <app> [release|release_log|debug] [standard|firefly] [dht11|no-dht11]
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"
PY="$ROOT/tools/py27/bin/python"
APP="${1:-a1}"
BT="${2:-release}"
WEB_VARIANT="${3:-standard}"
SENSOR="${4:-dht11}"
TARGET="${APP}@MK3080B@mocOS@mocIP@mocSSL@${BT}"

cd "$ROOT"
if [ "$APP" = "a1" ]; then
    python3 tools/web-preview/compress-pages.py "$WEB_VARIANT" "$SENSOR"
fi
make -f mico-os/makefiles/Makefile \
     HOST_OS=Linux64 \
     PYTHON="$PY" \
     DISABLE_MICO_BLUENRG=1 \
     "$TARGET"

echo
echo "Output: $ROOT/build/$TARGET/binary/"
ls -la "$ROOT/build/$TARGET/binary/"*.ota.bin "$ROOT/build/$TARGET/binary/"*.all.bin 2>/dev/null || true

if [ "$APP" = "a1" ] && { [ -n "${A1_KERNEL:-}" ] || [ -f "$ROOT/kernel/A1_kernel_wpa2.bin" ]; }; then
    echo
    "$ROOT/pack.sh" "$BT" "$WEB_VARIANT" "$SENSOR"
fi
