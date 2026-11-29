#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""
Stamp the IEEE 802.3 CRC-32 of the embedded 96-byte VMK UF2 config block
directly inside a built UF2 image while preserving every other byte.
"""

import argparse
import struct
import sys
import zlib

UF2_MAGIC_START0 = 0x0A324655
UF2_MAGIC_START1 = 0x9E5D5157
UF2_MAGIC_END = 0x0AB16F30
UF2_FLAG_FAMILY_ID_PRESENT = 0x00002000

VMK_MAGIC_HEAD = b"VMKCFG1\x00"
VMK_MAGIC_TAIL = b"1GFCKMV\x00"
VMK_BOARD_TAG = b"toucan2-xiao\x00\x00\x00\x00"
VMK_FORMAT_VERSION = 1
VMK_SCHEMA_VERSION = 1
VMK_BLOCK_SIZE = 96
VMK_BOARD_ID = 0x54434E32  # "TCN2"
VMK_FAMILY_ID = 0xADA52840
VMK_CRC_OFFSET = 84


def stamp_uf2(path: str) -> None:
    raw = bytearray(open(path, "rb").read())
    if not raw or len(raw) % 512 != 0:
        raise ValueError(f"Invalid UF2 size: {len(raw)}")

    block_count = len(raw) // 512
    segments = []
    for i in range(block_count):
        base = i * 512
        magic0, magic1, flags, target_addr, payload_size, block_no, num_blocks, family_id = (
            struct.unpack_from("<8I", raw, base)
        )
        magic_end = struct.unpack_from("<I", raw, base + 508)[0]
        if magic0 != UF2_MAGIC_START0 or magic1 != UF2_MAGIC_START1 or magic_end != UF2_MAGIC_END:
            raise ValueError(f"Corrupt UF2 magic at block {i}")
        if not (flags & UF2_FLAG_FAMILY_ID_PRESENT) or family_id != VMK_FAMILY_ID:
            raise ValueError(f"Unexpected UF2 family 0x{family_id:08X} at block {i}")
        if block_no != i or num_blocks != block_count:
            raise ValueError(f"Unexpected UF2 block numbering {block_no}/{num_blocks} at block {i}")
        if payload_size == 0 or payload_size > 476:
            raise ValueError(f"Invalid UF2 payload size {payload_size} at block {i}")
        segments.append((target_addr, base + 32, payload_size))

    segments.sort(key=lambda s: s[0])

    # Build contiguous flash runs (usually one single run for Zephyr app images).
    runs = []
    for target_addr, file_off, size in segments:
        if runs and runs[-1]["end"] == target_addr:
            runs[-1]["bytes"].extend(raw[file_off : file_off + size])
            runs[-1]["map"].append((target_addr, file_off, size))
            runs[-1]["end"] += size
        else:
            runs.append(
                {
                    "start": target_addr,
                    "end": target_addr + size,
                    "bytes": bytearray(raw[file_off : file_off + size]),
                    "map": [(target_addr, file_off, size)],
                }
            )

    matches = []
    for run in runs:
        buf = run["bytes"]
        start = 0
        while True:
            idx = buf.find(VMK_MAGIC_HEAD, start)
            if idx < 0:
                break
            start = idx + 1
            if idx + VMK_BLOCK_SIZE > len(buf):
                continue
            cand = bytes(buf[idx : idx + VMK_BLOCK_SIZE])
            if cand[88:96] != VMK_MAGIC_TAIL:
                continue
            fmt_ver, blk_size, board_id, family_id, role, schema_ver = struct.unpack_from(
                "<HHIIHH", cand, 8
            )
            board_tag = cand[28:44]
            if (
                fmt_ver == VMK_FORMAT_VERSION
                and blk_size == VMK_BLOCK_SIZE
                and board_id == VMK_BOARD_ID
                and family_id == VMK_FAMILY_ID
                and schema_ver == VMK_SCHEMA_VERSION
                and role in (1, 2)
                and board_tag == VMK_BOARD_TAG
            ):
                matches.append((run, idx, run["start"] + idx, cand))

    if len(matches) != 1:
        raise ValueError(f"Expected exactly 1 valid VMK UF2 config block, found {len(matches)}")

    run, _idx, flash_addr, cand = matches[0]
    crc = zlib.crc32(cand[:VMK_CRC_OFFSET]) & 0xFFFFFFFF
    crc_bytes = struct.pack("<I", crc)

    # Map the 4 CRC flash addresses back to exact file byte offsets in the UF2.
    def flash_addr_to_file_off(addr: int) -> int:
        for seg_addr, file_off, size in run["map"]:
            if seg_addr <= addr < seg_addr + size:
                return file_off + (addr - seg_addr)
        raise ValueError(f"Flash address 0x{addr:08X} not found in UF2 segments")

    before = bytes(raw)
    touched = set()
    for byte_i, b in enumerate(crc_bytes):
        foff = flash_addr_to_file_off(flash_addr + VMK_CRC_OFFSET + byte_i)
        raw[foff] = b
        touched.add(foff)

    # Verify strict byte preservation outside the 4-byte CRC slot.
    for i in range(len(raw)):
        if i not in touched and raw[i] != before[i]:
            raise RuntimeError(f"Unexpected mutation outside CRC slot at file offset {i}")

    with open(path, "wb") as handle:
        handle.write(raw)

    print(
        f"Stamped VMK UF2 config CRC-32 0x{crc:08X} at flash 0x{flash_addr:08X} ({path})"
    )


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--uf2", required=True, help="Path to built Zephyr UF2 image")
    args = parser.parse_args()
    stamp_uf2(args.uf2)
    return 0


if __name__ == "__main__":
    sys.exit(main())
