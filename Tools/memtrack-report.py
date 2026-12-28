#!/usr/bin/env python3
"""Name the functions behind Logs/MemTrack.log, the log of a MemTrack build.

    python Tools/memtrack-report.py                 what grew at each report
    python Tools/memtrack-report.py --stacks        with the largest call stack of each entry
    python Tools/memtrack-report.py --check         self-check, no game needed

The map must come from the same build as the log. Growth is booked to the first function on the stack that is not
the tracker or a container template. Memory the DLL allocates and the EXE frees stays listed until its address is
reused, so confirm an entry in a function the EXE calls before calling it a leak.
"""
import argparse
import bisect
import collections
import ctypes
import os
import re
import sys

ROOT = os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
LOG = os.path.join(os.path.expanduser("~"), "Documents", "My Games", "Beyond The Sword", "Logs", "MemTrack.log")
MAP = os.path.join(ROOT, "Build", "MemTrack", "CvGameCoreDLL.map")
MAP_SYMBOL = re.compile(r"^ ([0-9a-f]{4}):[0-9a-f]{8} +(\S+) +([0-9a-f]{8}) ")
PLUMBING = re.compile(r"^(MemTrack::|operator new|std::|stdext::|_STL|boost\w*::|bst::)")
MIB = 1024.0 * 1024.0


def load_symbols(lines):
    """Sorted (rva, decorated name) of every code symbol."""
    preferred_base = 0
    symbols = []
    for line in lines:
        if "Preferred load address is" in line:
            preferred_base = int(line.split()[-1], 16)
        match = MAP_SYMBOL.match(line)
        if match and match.group(1) == "0001":
            symbols.append((int(match.group(3), 16) - preferred_base, match.group(2)))
    symbols.sort()
    return symbols


def undecorate(name):
    if not name.startswith("?") or os.name != "nt":
        return name
    buffer = ctypes.create_string_buffer(2048)
    # UNDNAME_NAME_ONLY
    length = ctypes.windll.dbghelp.UnDecorateSymbolName(name.encode("ascii"), buffer, len(buffer), 0x1000)
    return buffer.value.decode("ascii", "replace") if length else name


class Resolver(object):
    def __init__(self, symbols):
        self.addresses = [rva for rva, _ in symbols]
        self.names = [name for _, name in symbols]
        self.cache = {}

    def name(self, address, module_base):
        # A return address can sit on the first byte of the next function.
        rva = address - module_base - 1
        if not self.addresses or rva < self.addresses[0] or rva > self.addresses[-1] + 0x10000:
            return "outside the DLL"
        index = bisect.bisect_right(self.addresses, rva) - 1
        if index not in self.cache:
            self.cache[index] = undecorate(self.names[index])
        return self.cache[index]


def owner_of(names):
    for name in names:
        if not PLUMBING.match(name):
            return name
    return names[-1] if names else "too many call stacks to separate"


def parse(lines):
    """(header fields, sites) per report; a site is (bytes change, blocks change, bytes, blocks, frames)."""
    reports = []
    for line in lines:
        fields = line.rstrip("\r\n").split("\t")
        if fields[0] == "REPORT" and len(fields) == 12:
            reports.append((fields[1:], []))
        elif fields[0] == "SITE" and reports:
            reports[-1][1].append(tuple(int(f) for f in fields[1:5]) + ([int(f, 16) for f in fields[5:]],))
    return reports


def group(sites, resolver, module_base):
    owners = collections.defaultdict(lambda: [0, 0, 0, 0, None])
    for site in sites:
        names = [resolver.name(frame, module_base) for frame in site[4]]
        entry = owners[owner_of(names)]
        for index in range(4):
            entry[index] += site[index]
        if entry[4] is None or site[0] > entry[4][0]:
            entry[4] = (site[0], names)
    return sorted(owners.items(), key=lambda item: -item[1][0])


def print_report(header, sites, resolver, top, stacks):
    moment, turn, base = header[0], header[1], int(header[2], 16)
    change, blocks_change, live, blocks, private, free, call_sites, unrecorded = [int(f) for f in header[3:]]
    print("\n== %s, game turn %s: DLL memory %+.2f MiB (%+d blocks), now %.1f MiB in %d blocks" % (
        moment, turn, change / MIB, blocks_change, live / MIB, blocks))
    print("   whole process: %.1f MiB private, %.1f MiB of address space free; %d call stacks, %d blocks unrecorded" % (
        private / MIB, free / MIB, call_sites, unrecorded))
    print("%12s %10s %12s %10s  %s" % ("change KiB", "blocks", "live KiB", "blocks", "function"))
    grouped = group(sites, resolver, base)
    for owner, entry in grouped[:top]:
        print("%+12.1f %+10d %12.1f %10d  %s" % (entry[0] / 1024.0, entry[1], entry[2] / 1024.0, entry[3], owner))
        if stacks and entry[4]:
            print("%50s%s" % ("", " < ".join(entry[4][1])))
    rest = change - sum(entry[0] for _, entry in grouped[:top])
    print("%+12.1f %35s everything else, including shrinkage" % (rest / 1024.0, ""))


def check():
    map_lines = [
        " Preferred load address is 10000000",
        " 0001:00000000       ??2@YAPAXI@Z               10001000 f   a.obj",
        " 0001:00000100       _grower                    10001100 f   a.obj",
        " 0001:00000200       _caller                    10001200 f   a.obj",
        " 0002:00000000       _data                      10700000     a.obj",
    ]
    resolver = Resolver(load_symbols(map_lines))
    base = 0x20000000
    assert resolver.name(base + 0x1100, base) == undecorate("??2@YAPAXI@Z")  # end of the function before
    assert resolver.name(base + 0x1150, base) == "_grower"
    assert resolver.name(0x00401000, base) == "outside the DLL"
    log = [
        "REPORT\tturn\t5\t20000000\t3072\t3\t3072\t3\t0\t0\t2\t0\n",
        "SITE\t2048\t2\t2048\t2\t20001010\t20001150\t20001250\n",
        "SITE\t1024\t1\t1024\t1\t20001010\t20001150\n",
    ]
    (header, sites), = parse(log)
    grouped = group(sites, resolver, base)
    if os.name == "nt":
        assert [(name, entry[:4]) for name, entry in grouped] == [("_grower", [3072, 3, 3072, 3])], grouped
    print("memtrack-report self-check passed")


def main():
    parser = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    parser.add_argument("--log", default=LOG)
    parser.add_argument("--map", default=MAP)
    parser.add_argument("--top", type=int, default=30)
    parser.add_argument("--stacks", action="store_true")
    parser.add_argument("--check", action="store_true")
    arguments = parser.parse_args()
    if arguments.check:
        check()
        return 0
    with open(arguments.map, "r", errors="replace") as map_file:
        resolver = Resolver(load_symbols(map_file))
    with open(arguments.log, "r", errors="replace") as log_file:
        reports = parse(log_file)
    if not reports:
        print("no reports in %s" % arguments.log)
        return 1
    for header, sites in reports:
        print_report(header, sites, resolver, arguments.top, arguments.stacks)
    return 0


if __name__ == "__main__":
    sys.exit(main())
