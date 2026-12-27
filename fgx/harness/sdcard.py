#!/usr/bin/env python3
"""sdcard.py DISK.fs CARD.img: a whole SD card to start FGX from, for the A2FPGA card's own slot: a PC partition table,
and the disk as its first partition, the active one.  It is written to the SD card from its first sector on.  The IIgs
still starts from its SmartPort disk, with any FGX on it, whose boot program goes on from the SD card (mmc(4))."""
import struct, sys

START = 2048                           # sectors before the partition
disk = open(sys.argv[1], "rb").read()
table = bytearray(512)
struct.pack_into("<B3sB3sII", table, 446, 0x80, b"\xfe\xff\xff", 0x9F, b"\xfe\xff\xff", START, len(disk) // 512)
table[510:] = b"\x55\xaa"
open(sys.argv[2], "wb").write(bytes(table).ljust(START * 512, b"\0") + disk)
print("%s: %d bytes" % (sys.argv[2], START * 512 + len(disk)))
