"""Makes commpage.bin from Apple's published layout (xnu osfmk/i386/cpu_capabilities.h). No Mac needed.

The program fills in processor count, memory size and clocks when it starts.
"""
import struct, sys

MMX, SSE, SSE2, SSE3, CACHE64, FAST_TLS = 1, 2, 4, 8, 0x20, 0x80
SSSE3, SSE41, SSE42, AES = 0x100, 0x400, 0x800, 0x1000
AVX, RDRAND, F16C, FAST_COPY, FMA, AVX2, BMI1, BMI2 = (1 << n for n in range(24, 32))
ADX, RDSEED = 1 << 34, 1 << 35
features = (MMX | SSE | SSE2 | SSE3 | CACHE64 | FAST_TLS | SSSE3 | SSE41 | SSE42 | AES | AVX | RDRAND | F16C | FAST_COPY
            | FMA | AVX2 | BMI1 | BMI2 | ADX | RDSEED)
page = bytearray(4096)
page[0:16] = b"commpage 64-bit\0"
struct.pack_into("<Q", page, 0x10, features)
struct.pack_into("<H", page, 0x1E, 14)  # layout version
struct.pack_into("<I", page, 0x20, features & 0xFFFFFFFF)
struct.pack_into("<H", page, 0x26, 64)  # cache line
page[0x37] = 1  # processor clusters
struct.pack_into("<I", page, 0x40, 0x37FC219F)  # processor family, the same one sysctl reports
page[0x4D] = page[0x4E] = 12  # 4 KB pages
open(sys.argv[1], "wb").write(page)
