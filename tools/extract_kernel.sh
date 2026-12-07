#!/bin/bash
# 从兼容基础镜像生成发布版所用的 WPA2 内核。
# 用法: ./tools/extract_kernel.sh [基础固件路径或 URL]
set -e
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
SRC="${1:-}"
OUT="${OUT:-$ROOT/kernel/A1_kernel_wpa2.bin}"
CACHE="$ROOT/.cache/base_firmware.bin"

DEFAULT_URL="https://github.com/a2633063/zA1/releases/download/v0.3.1/zA1%40MK3080B%40moc.ota.bin"

if [ -z "$SRC" ]; then
    mkdir -p "$(dirname "$CACHE")"
    if [ -f "$CACHE" ]; then
        echo "使用已缓存的基础固件: $CACHE"
    else
        echo "下载基础固件: $DEFAULT_URL"
        curl -fL --retry 3 --connect-timeout 20 -o "$CACHE" "$DEFAULT_URL"
    fi
    SRC="$CACHE"
elif [[ "$SRC" =~ ^https?:// ]]; then
    mkdir -p "$(dirname "$CACHE")"
    echo "下载: $SRC"
    curl -fL --retry 3 --connect-timeout 20 -o "$CACHE" "$SRC"
    SRC="$CACHE"
fi

[ -f "$SRC" ] || { echo "文件不存在: $SRC"; exit 1; }
[ "$(stat -c%s "$SRC")" -ge $((0x75000)) ] || { echo "文件太小，不是有效的整机固件"; exit 1; }

mkdir -p "$(dirname "$OUT")"
workdir="$(mktemp -d)"
trap 'rm -r -- "$workdir"' EXIT
head -c "$((0x75000))" "$SRC" > "$workdir/base.bin"
python3 "$ROOT/tools/patch_a1_wpa2_transition.py" --kernel-only "$workdir/base.bin" "$OUT"
