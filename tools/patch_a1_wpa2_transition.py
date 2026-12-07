#!/usr/bin/env python3
"""Apply the WPA2 transition patch to an A1 kernel or OTA image."""

import argparse
import hashlib
from pathlib import Path
import subprocess
import tempfile

FLASH_BASE = 0x08013000
KERNEL_SIZE = 0x75000
KERNEL_SHA256 = "f22ad344286bb97755ab7ba2fb18e8768140c5383875098dfb0449d2184abc74"
PATCH_ADDRESS = 0x08082000
PATCH_CAPACITY = 0x1000
HOOKS = {
    # 0x08035064 is a separate entry used by non-RSN elements.
    ".hook_assoc_converted": (0x08034EA6, bytes.fromhex("00f0dcf8")),
    ".hook_assoc_original": (0x08034EBE, bytes.fromhex("00f0d0f8")),
    ".hook_m2": (0x080458E0, bytes.fromhex("5f300690")),
    ".hook_m3": (0x08045D58, bytes.fromhex("9df82001")),
}
CONTINUATIONS = {
    "original_add_ie": 0x08032924,
    "resume_m2": 0x080458E4,
    "resume_m3": 0x08045D5C,
}


def run_tool(program, *args):
    subprocess.run([f"arm-none-eabi-{program}", *args], check=True)


def build_sections():
    addresses = {name: address for name, (address, _) in HOOKS.items()}
    addresses[".patch"] = PATCH_ADDRESS
    source = Path(__file__).resolve().parents[1] / "kernel/patches/a1_wpa2_transition_patch.S"
    with tempfile.TemporaryDirectory() as temp:
        obj = Path(temp, "patch.o")
        elf = Path(temp, "patch.elf")
        run_tool("as", "-mthumb", "-mcpu=cortex-m4", "-o", str(obj), str(source))
        placement = [f"--section-start={name}={address:#x}" for name, address in addresses.items()]
        symbols = [f"--defsym={name}={address:#x}" for name, address in CONTINUATIONS.items()]
        run_tool("ld", *placement, *symbols, "-e", "0", "-o", str(elf), str(obj))

        sections = {}
        for name, address in addresses.items():
            binary = Path(temp, f"{name}.bin")
            run_tool("objcopy", "-O", "binary", "-j", name, str(elf), str(binary))
            sections[name] = address, binary.read_bytes()
        return sections


def patch_kernel(kernel):
    if hashlib.sha256(kernel).hexdigest() != KERNEL_SHA256:
        raise ValueError("Input does not contain the supported 3080B002.024 kernel")
    kernel = bytearray(kernel)

    for name, (address, replacement) in build_sections().items():
        offset = address - FLASH_BASE
        if name == ".patch":
            if not 0 < len(replacement) <= PATCH_CAPACITY:
                raise ValueError("Patch code exceeds reserved space")
            expected = b"\xff" * PATCH_CAPACITY
        else:
            _, expected = HOOKS[name]
            if len(replacement) != len(expected):
                raise ValueError(f"Unexpected branch size at {address:#x}")
        if kernel[offset:offset + len(expected)] != expected:
            raise ValueError(f"Unexpected original bytes at {address:#x}")
        kernel[offset:offset + len(replacement)] = replacement

    return bytes(kernel)


def patch_image(image):
    if len(image) <= KERNEL_SIZE + 16 or hashlib.md5(image[:-16]).digest() != image[-16:]:
        raise ValueError("Input is not an A1 OTA image with a valid MD5 trailer")
    payload = patch_kernel(image[:KERNEL_SIZE]) + image[KERNEL_SIZE:-16]
    return payload + hashlib.md5(payload).digest()


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--kernel-only", action="store_true", help="Patch a raw kernel without an application or OTA trailer")
    parser.add_argument("input", type=Path, help="Original kernel or packed A1 OTA image")
    parser.add_argument("output", type=Path, help="New patched kernel or OTA image")
    args = parser.parse_args()
    try:
        input_bytes = args.input.read_bytes()
        patched = patch_kernel(input_bytes) if args.kernel_only else patch_image(input_bytes)
        with args.output.open("xb") as stream:
            stream.write(patched)
    except (OSError, ValueError, subprocess.CalledProcessError) as exc:
        parser.exit(1, f"{exc}\n")
    print(f"{args.output} ({len(patched)} bytes)")


if __name__ == "__main__":
    main()
