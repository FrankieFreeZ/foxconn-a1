#!/usr/bin/env bash
set -euo pipefail

usage() {
    cat <<'USAGE'
用法:
  ./flash_stlink.sh [固件.bin]     烧录 A1 内核分区 2
  ./flash_stlink.sh --full [all.bin]  烧录 boot / kernel / ATE（分区 1 / 2 / 3）
  ./flash_stlink.sh --probe        探测 ST-Link / A1 SWD 链路

内核固件默认取当前 A1_VERSION 对应的 dist/FX_A1_v<版本>.bin。
完整镜像默认取 STLINK烧录/firmware/all.bin。
WSL 2 须通过 usbipd attach 把 ST-Link 接入 WSL。
USAGE
}

fail() {
    printf '错误：%s\n' "$*" >&2
    exit 1
}

root=$(cd -- "$(dirname -- "${BASH_SOURCE[0]}")" && pwd)
assets="$root/STLINK烧录"
mode=kernel
case "${1:-}" in
    -h|--help) usage; exit 0 ;;
    --probe) mode=probe; shift ;;
    --full) mode=full; shift ;;
    -*) usage >&2; exit 2 ;;
esac
if (( $# > 1 )) || [[ $mode == probe && $# != 0 ]]; then
    usage >&2
    exit 2
fi

if [[ $mode != probe ]]; then
    if (( $# == 1 )); then
        image=$1
    elif [[ $mode == full ]]; then
        image="$assets/firmware/all.bin"
    else
        version=$(sed -n 's/^#define A1_VERSION "\([^"]*\)".*/\1/p' "$root/a1/main.c")
        image="$root/dist/FX_A1_v$version.bin"
    fi
    [[ -f "$image" && -r "$image" ]] || fail "找不到可读固件 $image，请先编译或指定 .bin 文件。"
    image=$(realpath -- "$image")
    size=$(stat -c %s -- "$image")

    if [[ $mode == full ]]; then
        (( size > 832 * 1024 && size <= 1088 * 1024 )) ||
            fail "all.bin 大小无效（$size 字节）。"
        magic=$(dd if="$image" bs=1 skip=$((76 * 1024)) count=8 status=none | od -An -tx1)
    else
        (( size >= 0x75000 && size <= 724 * 1024 )) ||
            fail "内核镜像大小无效（$size 字节），完整镜像请用 --full。"
        magic=$(head -c 8 -- "$image" | od -An -tx1)
    fi
    [[ $magic == ' 38 31 39 35 38 37 31 31' ]] || fail "固件缺少 A1 内核镜像头。"
fi

command -v openocd >/dev/null || fail "找不到 Linux OpenOCD，可运行 sudo apt install openocd。"
if [[ $(uname -r) == *[Mm]icrosoft* && ! -d /dev/bus/usb ]]; then
    fail "WSL 尚未看到 USB 设备。请在 Windows 执行 usbipd list 和 usbipd attach --wsl --busid <BUSID>。"
fi

# OpenOCD 的 Tcl 烧录程序从工作目录加载 flash_prog.elf。
workdir=$(mktemp -d)
trap 'rm -rf -- "$workdir"' EXIT
cd -- "$workdir"
ln -s -- "$assets/openocd" openocd
args=(-s "$assets" -f interface/stlink-dap.cfg
      -f openocd/scripts/target/MX1290/MX1290_stlink.cfg
      -c 'gdb_port disabled; tcl_port disabled; telnet_port disabled')

operations=init
if [[ $mode != probe ]]; then
    printf '固件：%s（%s 字节）\n' "$image" "$size"
    ln -s -- "$assets/flash_prog.elf" flash_prog.elf
    args+=(-f sflash_write.tcl)
    if [[ $mode == full ]]; then
        dd if="$image" of=boot.bin bs=1024 count=72 status=none
        dd if="$image" of=kernel.bin bs=1024 skip=76 count=724 status=none
        dd if="$image" of=ate.bin bs=1024 skip=832 count=256 status=none
        operations='sflash_write_file boot.bin 1 0x0 MK3080B 0;
                    sflash_write_file kernel.bin 2 0x0 MK3080B 0;
                    sflash_write_file ate.bin 3 0x0 MK3080B 0; reset run'
    else
        ln -s -- "$image" kernel.bin
        operations='sflash_write_file kernel.bin 2 0x0 MK3080B 0; reset run'
    fi
fi

openocd "${args[@]}" -c "if {[catch {$operations} message]} {echo \$message; shutdown error}; shutdown"
