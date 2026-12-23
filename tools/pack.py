#!/usr/bin/env python3
"""pack.py IN.bin OUT.BIN - put the size and checksum into a main program.

The first 64 bytes of FILMBACK.BIN say where it goes and how to tell that it
arrived whole; see fb_main in boot/starter.h. The linker can't know the last
two, so they are filled in here.

GPL-2.0-or-later. Part of Filmback.
"""
import struct
import sys
import zlib

HEAD = 64


def main():
    data = bytearray(open(sys.argv[1], "rb").read())
    data += b"\0" * (-len(data) % 4)
    magic, at = struct.unpack_from("<II", data)
    if magic != 0x314D4246 or at != 0x984000:
        sys.exit("pack: that is not a Filmback main program")
    check = zlib.crc32(data[HEAD:]) or 1
    struct.pack_into("<II", data, 8, len(data), check)
    open(sys.argv[2], "wb").write(data)
    print(f"{sys.argv[2]}: {len(data)} bytes, check {check:08X}")


if __name__ == "__main__":
    main()
