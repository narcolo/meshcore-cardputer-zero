#!/usr/bin/env python3
"""Write a minimal sectioned ELF64/AArch64 fixture for release packaging tests."""

import os
import struct
import sys


def make_fixture(path: str, release_version: str, gui_version: str) -> None:
    text = b"\xc0\x03\x5f\xd6"  # AArch64 RET; the fixture is inspected, never executed.
    rodata = f"release={release_version}\0gui={gui_version}\0".encode()
    shstrtab = b"\0.text\0.rodata\0.shstrtab\0"

    text_offset = 64
    rodata_offset = text_offset + len(text)
    shstrtab_offset = rodata_offset + len(rodata)
    section_header_offset = (shstrtab_offset + len(shstrtab) + 7) & ~7

    ident = b"\x7fELF" + bytes((2, 1, 1, 0, 0)) + bytes(7)
    header = struct.pack(
        "<16sHHIQQQIHHHHHH",
        ident,
        2,  # ET_EXEC
        183,  # EM_AARCH64
        1,
        0,  # no program headers; the test only inspects and strips this fixture
        0,
        section_header_offset,
        0,
        64,
        0,
        0,
        64,
        4,
        3,
    )

    sections = [
        bytes(64),
        struct.pack("<IIQQQQIIQQ", 1, 1, 0x6, 0x400000, text_offset, len(text), 0, 0, 4, 0),
        struct.pack("<IIQQQQIIQQ", 7, 1, 0x2, 0x400004, rodata_offset, len(rodata), 0, 0, 1, 0),
        struct.pack("<IIQQQQIIQQ", 15, 3, 0, 0, shstrtab_offset, len(shstrtab), 0, 0, 1, 0),
    ]
    padding = bytes(section_header_offset - (shstrtab_offset + len(shstrtab)))
    with open(path, "wb") as fixture:
        fixture.write(header + text + rodata + shstrtab + padding + b"".join(sections))
    os.chmod(path, 0o755)


if __name__ == "__main__":
    if len(sys.argv) != 4:
        raise SystemExit(f"Usage: {sys.argv[0]} OUTPUT RELEASE_VERSION GUI_VERSION")
    make_fixture(sys.argv[1], sys.argv[2], sys.argv[3])
