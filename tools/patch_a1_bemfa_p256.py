#!/usr/bin/env python3
"""Create a P-256 ClientHello comparison image from the known A1 WPA2 kernel."""

import argparse
import hashlib
from pathlib import Path

FLASH_BASE = 0x08013000
KERNEL_SIZE = 0x75000
KERNEL_SHA256 = "342a18da36b9decfcbf358eedc23821eb211c8bf238ea1a6b20e1c76d07ce777"
# ssl_connect_sni: enter the existing P-256 block without ALPN, then continue
# at wolfSSL_set_fd, skipping the P-384/P-521 key-exchange group calls.
PATCHES = (
    (0x08061026, bytes.fromhex("46b3"), bytes.fromhex("0ae0")),
    (0x08061052, bytes.fromhex("1821"), bytes.fromhex("12e0")),
)


def patch_image(image):
    payload = bytearray(image[:-16])
    if len(payload) <= KERNEL_SIZE or hashlib.md5(payload).digest() != image[-16:]:
        raise ValueError("Invalid A1 OTA image checksum or size")
    if hashlib.sha256(payload[:KERNEL_SIZE]).hexdigest() != KERNEL_SHA256:
        raise ValueError("Input must use the verified 3080B002.024 WPA2 kernel")

    for address, original, replacement in PATCHES:
        offset = address - FLASH_BASE
        if payload[offset:offset + len(original)] != original:
            raise ValueError(f"Unexpected instruction at {address:#x}")
        payload[offset:offset + len(original)] = replacement

    return bytes(payload) + hashlib.md5(payload).digest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("input", type=Path)
    parser.add_argument("output", type=Path)
    args = parser.parse_args()
    try:
        result = patch_image(args.input.read_bytes())
        with args.output.open("xb") as output:
            output.write(result)
    except (OSError, ValueError) as exc:
        parser.exit(1, f"{exc}\n")
    print(f"{args.output} ({len(result)} bytes)")


if __name__ == "__main__":
    main()
