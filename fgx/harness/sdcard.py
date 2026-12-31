#!/usr/bin/env python3
"""sdcard.py DISK.fs CARD.img [GAMES.fs]: a whole SD card to start FGX from, for the A2FPGA card's own slot: a PC partition
table, and the disk as its first partition, the active one.  With a games disk that is the third, and the second is as large
as the first and empty, for the system that `reimage -b' brings.  It is written to the SD card from its first sector on.  The
IIgs still starts from its SmartPort disk, with any FGX on it, whose boot program goes on from the SD card (mmc(4))."""
import struct, sys

START = 2048                           # sectors before the first partition
disk = open(sys.argv[1], "rb").read()
parts = [disk]
if len(sys.argv) > 3:
    parts += [bytes(len(disk)), open(sys.argv[3], "rb").read()]
table = bytearray(512)
at, card = START, b""
for i, p in enumerate(parts):
    struct.pack_into("<B3sB3sII", table, 446 + 16 * i, 0x80 if i == 0 else 0, b"\xfe\xff\xff", 0x9F, b"\xfe\xff\xff", at, len(p) // 512)
    at += len(p) // 512
    card += p
table[510:] = b"\x55\xaa"
open(sys.argv[2], "wb").write(bytes(table).ljust(START * 512, b"\0") + card)
print("%s: %d bytes" % (sys.argv[2], START * 512 + len(card)))
