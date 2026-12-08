#!/bin/bash
# 生成可刷写的最终固件 dist/FX_A1_v<版本>.bin
# 用法: ./pack.sh [release|release_log|debug] [standard|firefly] [dht11|no-dht11]
# 选项须与最近一次同构建类型的编译一致。
# 可选: 用 A1_KERNEL 指定内核；默认优先使用本地生成的 WPA2 兼容内核
# 发布镜像自动应用巴法 P-256 补丁，并同时输出 ST-Link 与网页 OTA 文件。
set -e
ROOT="$(cd "$(dirname "$0")" && pwd)"
BT="${1:-release}"
KERNEL="${A1_KERNEL:-$ROOT/kernel/A1_kernel_wpa2.bin}"
BUILD="$ROOT/build/a1@MK3080B@mocOS@mocIP@mocSSL@$BT/binary/a1@MK3080B@mocOS@mocIP@mocSSL@$BT.ota.bin"
VER="$(sed -n 's/^#define A1_VERSION "\(.*\)"/\1/p' "$ROOT/a1/main.c" | head -1)"
case "${2:-standard}" in
    standard) suffix="" ;;
    firefly) suffix="-firefly" ;;
    *) echo "网页版本须为 standard 或 firefly" >&2; exit 1 ;;
esac
case "${3:-dht11}" in
    dht11) ;;
    no-dht11) suffix="$suffix-no-dht11" ;;
    *) echo "传感器选项须为 dht11 或 no-dht11" >&2; exit 1 ;;
esac
OUT="$ROOT/dist/FX_A1_v${VER}${suffix}.bin"

[ -f "$KERNEL" ] || { echo "缺少内核文件: $KERNEL"; echo "请先用兼容固件提取: ./tools/extract_kernel.sh <base_firmware.bin>"; exit 1; }
[ -f "$BUILD" ]  || { echo "缺少编译产物: $BUILD"; exit 1; }
mkdir -p "$ROOT/dist"

echo "打包内核: $KERNEL"
python3 - "$KERNEL" "$BUILD" "$OUT" "$ROOT/tools" <<'EOF'
import sys, hashlib
from pathlib import Path

sys.path.insert(0, sys.argv[4])
from patch_a1_bemfa_p256 import patch_image
kernel = open(sys.argv[1], 'rb').read()
build = open(sys.argv[2], 'rb').read()
OFF = 0x75000
if len(kernel) > OFF:
    sys.exit("内核文件超过 0x75000")
body = kernel + b'\xff' * (OFF - len(kernel)) + build[OFF:-16]
try:
    image = patch_image(body + hashlib.md5(body).digest())
except ValueError as exc:
    sys.exit(f"发布内核无法应用巴法 P-256 补丁: {exc}")
output = Path(sys.argv[3])
output.write_bytes(image)
output.with_suffix(".ota.bin").write_bytes(image)
EOF

echo "输出: $OUT ($(stat -c%s "$OUT") 字节)"
echo "网页 OTA: ${OUT%.bin}.ota.bin"
md5sum "$OUT" "${OUT%.bin}.ota.bin"
