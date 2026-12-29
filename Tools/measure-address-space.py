"""Report how much 32-bit address space a running game has left, from outside the process.

    python Tools/measure-address-space.py            # the running Civ4BeyondSword.exe
    python Tools/measure-address-space.py --pid 1234

A memory allocation failure means no free ADDRESS block was large enough. That is a different number from the
RAM figure in Task Manager: a mapped FPK takes its full size in address space whether or not its pages are in RAM.
"If FPKs were unmapped" recomputes the free space with the mod's archives (C2C*.fpk) gone.

Read-only: the process is opened with PROCESS_QUERY_INFORMATION and nothing else.
"""
import argparse
import ctypes
import ntpath
import struct
import subprocess
import sys
from ctypes import wintypes

GAME = "Civ4BeyondSword.exe"
PROCESS_QUERY_INFORMATION = 0x0400
MEM_COMMIT, MEM_RESERVE, MEM_FREE = 0x1000, 0x2000, 0x10000
MEM_PRIVATE, MEM_MAPPED, MEM_IMAGE = 0x20000, 0x40000, 0x1000000
GRANULARITY = 0x10000  # Windows hands out address space on 64 KB boundaries
LARGE_ADDRESS_AWARE = 0x20
MIB = 1024.0 * 1024.0


class MemoryRegion(ctypes.Structure):
    _fields_ = [("base", ctypes.c_uint64), ("allocation_base", ctypes.c_uint64),
                ("allocation_protect", wintypes.DWORD), ("partition", wintypes.DWORD),
                ("size", ctypes.c_uint64), ("state", wintypes.DWORD),
                ("protect", wintypes.DWORD), ("type", wintypes.DWORD), ("padding", wintypes.DWORD)]


class MemoryCounters(ctypes.Structure):
    _fields_ = [("cb", wintypes.DWORD), ("page_faults", wintypes.DWORD)] + [
        (name, ctypes.c_size_t) for name in (
            "peak_working_set", "working_set", "peak_paged_pool", "paged_pool",
            "peak_nonpaged_pool", "nonpaged_pool", "pagefile", "peak_pagefile")]


kernel32 = ctypes.WinDLL("kernel32", use_last_error=True)
kernel32.OpenProcess.restype = wintypes.HANDLE
kernel32.OpenProcess.argtypes = [wintypes.DWORD, wintypes.BOOL, wintypes.DWORD]
kernel32.CloseHandle.argtypes = [wintypes.HANDLE]
kernel32.VirtualQueryEx.restype = ctypes.c_size_t
kernel32.VirtualQueryEx.argtypes = [wintypes.HANDLE, ctypes.c_void_p, ctypes.POINTER(MemoryRegion), ctypes.c_size_t]
kernel32.K32GetMappedFileNameW.argtypes = [wintypes.HANDLE, ctypes.c_void_p, wintypes.LPWSTR, wintypes.DWORD]
kernel32.K32GetProcessMemoryInfo.argtypes = [wintypes.HANDLE, ctypes.POINTER(MemoryCounters), wintypes.DWORD]
kernel32.QueryFullProcessImageNameW.argtypes = [
    wintypes.HANDLE, wintypes.DWORD, wintypes.LPWSTR, ctypes.POINTER(wintypes.DWORD)]


def fail(message):
    sys.exit("measure-address-space: " + message)


def find_game():
    listing = subprocess.run(["tasklist", "/FI", "IMAGENAME eq " + GAME, "/FO", "CSV", "/NH"],
                             capture_output=True, text=True).stdout
    pids = [int(line.split('","')[1]) for line in listing.splitlines() if line.lower().startswith('"' + GAME.lower())]
    if len(pids) != 1:
        fail("%s running copies of %s found; start one, or pass --pid" % (len(pids) or "no", GAME))
    return pids[0]


def address_limit(image_path):
    """The user address space of a 32-bit image on 64-bit Windows: 4 GB if large-address-aware, else 2 GB."""
    with open(image_path, "rb") as image:
        header = image.read(4096)
    pe_offset = struct.unpack_from("<I", header, 0x3C)[0]
    machine = struct.unpack_from("<H", header, pe_offset + 4)[0]
    if machine != 0x14C:
        fail("%s is not a 32-bit x86 program" % image_path)
    characteristics = struct.unpack_from("<H", header, pe_offset + 22)[0]
    return 0x100000000 if characteristics & LARGE_ADDRESS_AWARE else 0x80000000


def read_regions(process, limit):
    """[(base, size, state, type, mapped file name)] covering [0, limit) with no gaps."""
    regions = []
    names = {}
    address = 0
    while address < limit:
        info = MemoryRegion()
        if not kernel32.VirtualQueryEx(process, address, ctypes.byref(info), ctypes.sizeof(info)):
            fail("VirtualQueryEx failed at 0x%08X (error %d)" % (address, ctypes.get_last_error()))
        size = min(info.base + info.size, limit) - address
        name = ""
        if info.state != MEM_FREE and info.type == MEM_MAPPED:
            if info.allocation_base not in names:
                path = ctypes.create_unicode_buffer(1024)
                kernel32.K32GetMappedFileNameW(process, address, path, 1024)
                names[info.allocation_base] = ntpath.basename(path.value)
            name = names[info.allocation_base]
        regions.append((address, size, info.state, info.type, name))
        address += size
    return regions


def is_mod_archive(name):
    return name.lower().startswith("c2c") and name.lower().endswith(".fpk")


def free_blocks(regions, treat_as_free=lambda region: False):
    """Allocatable free blocks, largest first: neighbours joined, trimmed to the 64 KB allocation boundary."""
    spans = []
    for region in regions:
        base, size, state = region[:3]
        if state != MEM_FREE and not treat_as_free(region):
            continue
        if spans and spans[-1][1] == base:
            spans[-1][1] = base + size
        else:
            spans.append([base, base + size])
    sizes = [end - ((start + GRANULARITY - 1) & ~(GRANULARITY - 1)) for start, end in spans]
    return sorted((size for size in sizes if size > 0), reverse=True)


def self_check():
    page = 0x1000
    regions = [(0, page, MEM_FREE, 0, ""),
               (page, GRANULARITY - page, MEM_COMMIT, MEM_PRIVATE, ""),
               (GRANULARITY, GRANULARITY, MEM_FREE, 0, ""),
               (2 * GRANULARITY, GRANULARITY, MEM_COMMIT, MEM_MAPPED, "C2C0.FPK"),
               (3 * GRANULARITY, GRANULARITY, MEM_FREE, 0, ""),
               (4 * GRANULARITY, GRANULARITY, MEM_COMMIT, MEM_MAPPED, "Assets0.fpk"),
               (5 * GRANULARITY + page, page, MEM_FREE, 0, "")]
    assert free_blocks(regions) == [GRANULARITY, GRANULARITY, page]
    assert free_blocks(regions, lambda region: is_mod_archive(region[4])) == [3 * GRANULARITY, page]


def main():
    parser = argparse.ArgumentParser(description="Report the free 32-bit address space of a running game.")
    parser.add_argument("--pid", type=int, help="process id (default: the running %s)" % GAME)
    pid = parser.parse_args().pid or find_game()
    self_check()

    process = kernel32.OpenProcess(PROCESS_QUERY_INFORMATION, False, pid)
    if not process:
        fail("cannot open process %d (error %d); if the game runs as administrator, so must this"
             % (pid, ctypes.get_last_error()))
    try:
        path = ctypes.create_unicode_buffer(1024)
        length = wintypes.DWORD(1024)
        if not kernel32.QueryFullProcessImageNameW(process, 0, path, ctypes.byref(length)):
            fail("cannot read the program path (error %d)" % ctypes.get_last_error())
        limit = address_limit(path.value)
        counters = MemoryCounters()
        counters.cb = ctypes.sizeof(counters)
        if not kernel32.K32GetProcessMemoryInfo(process, ctypes.byref(counters), counters.cb):
            fail("cannot read the memory counters (error %d)" % ctypes.get_last_error())
        regions = read_regions(process, limit)
    finally:
        kernel32.CloseHandle(process)
    assert sum(region[1] for region in regions) == limit

    def total(wanted):
        return sum(region[1] for region in regions if region[2] != MEM_FREE and wanted(region)) / MIB

    def show(label, value):
        print("  %-36s %8.1f MiB" % (label, value))

    print("%s (pid %d)" % (ntpath.basename(path.value), pid))
    print("\nAddress space")
    show("limit", limit / MIB)
    show("in use", total(lambda region: True))
    show("  private, committed", total(lambda region: region[3] == MEM_PRIVATE and region[2] == MEM_COMMIT))
    show("  private, reserved only", total(lambda region: region[3] == MEM_PRIVATE and region[2] == MEM_RESERVE))
    show("  programs and DLLs", total(lambda region: region[3] == MEM_IMAGE))
    show("  mapped: mod FPKs", total(lambda region: is_mod_archive(region[4])))
    show("  mapped: everything else",
         total(lambda region: region[3] == MEM_MAPPED and not is_mod_archive(region[4])))

    for title, blocks in (("Free now", free_blocks(regions)),
                          ("If FPKs were unmapped", free_blocks(regions, lambda region: is_mod_archive(region[4])))):
        print("\n" + title)
        show("free, total", sum(blocks) / MIB)
        show("largest free block", (blocks[0] if blocks else 0) / MIB)
        print("  %-36s %s" % ("next largest (MiB)", ", ".join("%.1f" % (size / MIB) for size in blocks[1:6]) or "none"))

    files = {}
    for region in regions:
        if region[4]:
            files[region[4]] = files.get(region[4], 0) + region[1]
    print("\nLargest mapped files")
    for name, size in sorted(files.items(), key=lambda item: -item[1])[:10]:
        show(name, size / MIB)

    print("\nRAM, for comparison with Task Manager")
    show("working set", counters.working_set / MIB)
    show("committed", counters.pagefile / MIB)


if __name__ == "__main__":
    main()
