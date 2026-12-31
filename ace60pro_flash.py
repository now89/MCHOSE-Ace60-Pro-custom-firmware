#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
"""
ace60pro-flash - Linux port of the "Ace 60 Pro" FirmwareUpdateTool
(Ace60pro_APP_CS3A7EB35B_V109_20241219.exe, PE timestamp 2024-12-23).

The protocol below was recovered by static analysis of the Windows tool.
It has NOT been validated against real hardware - read README.md first.

Pure standard library. Talks to the keyboard through /dev/hidraw*.

    ace60pro_flash.py list
    ace60pro_flash.py extract  Ace60pro_...exe  -o fw.bin
    ace60pro_flash.py flash    --from-exe Ace60pro_...exe --dry-run
    ace60pro_flash.py flash    --from-exe Ace60pro_...exe
"""
from __future__ import annotations

import argparse
import glob
import hashlib
import os
import re
import select
import struct
import sys
import time
from dataclasses import dataclass, field
from typing import Callable, Dict, Iterable, Iterator, List, Optional, Sequence, Tuple

# --------------------------------------------------------------------------
# Constants recovered from the Windows binary
# --------------------------------------------------------------------------

PKT_LEN = 0x400            # hid_write() always builds a 1024-byte buffer; byte 0 = report ID (0)
CHUNK = 0x20               # firmware is streamed in 32-byte chunks
MAX_IMAGE = 0xC8000        # tool refuses images larger than this
DEFAULT_RESOURCE_ID = 134  # RT "BIN" #134 is the only image the tool ever flashes (#138 is unused)

# Bootloader interfaces (vendor usage page 0xFF00, usage 1)
BOOT_USAGE = (0xFF00, 0x0001)
BOOTLOADERS: Dict[Tuple[int, int], int] = {
    (0x19F5, 0xFF0F): 1,   # "mode 1" in the Windows tool
    (0x41E4, 0x2104): 2,   # "mode 2"
}

# Normal (application-mode) interfaces that accept the "reboot to bootloader" command.
# The Windows tool matches usage page 0x0001 / usage 0x0000 on these.
APP_USAGE = (0x0001, 0x0000)
APP_IDS: List[Tuple[int, int]] = [
    (0x19F5, 0xFC30),
    (0x19F5, 0xFC31),
    (0x41E4, 0x2101),
    (0x41E4, 0x2103),
]

# Command bytes (packet byte 1). Names for 0x80-0x84 are inferred from call order;
# the vendor tool does not name them.
CMD_ENTER_BOOTLOADER = 0x5F   # app mode
CMD_PASS1 = 0x80              # image stream, first pass  (probably "program")
CMD_INIT = 0x81               # begin session, payload = bootloader VID/PID
CMD_PASS2 = 0x82              # image stream, second pass (probably "verify")
CMD_DONE = 0x83
CMD_RESET = 0x84

# Known image from the analysed installer
KNOWN_IMAGES = {
    134: "e20eef5e9e1cab3008dce3653179c7cabacd46277b8c422ce595c20be6b631b1",
    138: "d6714b6ef7ea193e45687004d84cca7f6c13b3aed71724e0a1cce8e4c85bd5b9",
}


class FlashError(RuntimeError):
    pass


# --------------------------------------------------------------------------
# PE resource extraction (so the .exe itself can be the firmware source)
# --------------------------------------------------------------------------

def _rsrc_walk(d: bytes, base: int, off: int, path: list) -> Iterator[tuple]:
    _, _, _, _, n_named, n_id = struct.unpack_from("<IIHHHH", d, base + off)
    for i in range(n_named + n_id):
        name, ptr = struct.unpack_from("<II", d, base + off + 16 + 8 * i)
        if name & 0x80000000:
            o = base + (name & 0x7FFFFFFF)
            n = struct.unpack_from("<H", d, o)[0]
            key = d[o + 2:o + 2 + 2 * n].decode("utf-16le")
        else:
            key = name
        if ptr & 0x80000000:
            yield from _rsrc_walk(d, base, ptr & 0x7FFFFFFF, path + [key])
        else:
            rva, size, _, _ = struct.unpack_from("<IIII", d, base + ptr)
            yield path + [key], rva, size


def extract_pe_resource(exe_path: str, res_type: str = "BIN", res_id: int = DEFAULT_RESOURCE_ID) -> bytes:
    with open(exe_path, "rb") as f:
        d = f.read()
    if d[:2] != b"MZ":
        raise FlashError(f"{exe_path}: not a PE file")
    pe = struct.unpack_from("<I", d, 0x3C)[0]
    if d[pe:pe + 4] != b"PE\0\0":
        raise FlashError(f"{exe_path}: bad PE signature")
    nsec, = struct.unpack_from("<H", d, pe + 6)
    optsz, = struct.unpack_from("<H", d, pe + 20)
    opt = pe + 24
    magic, = struct.unpack_from("<H", d, opt)
    ddir = opt + (96 if magic == 0x10B else 112)
    sections = []
    for i in range(nsec):
        _, vs, va, rs, rp = struct.unpack_from("<8sIIII", d, opt + optsz + 40 * i)
        sections.append((va, max(vs, rs), rp))

    def rva2off(rva: int) -> int:
        for va, sz, rp in sections:
            if va <= rva < va + sz:
                return rva - va + rp
        raise FlashError("resource RVA outside any section")

    rsrc_rva, _ = struct.unpack_from("<II", d, ddir + 2 * 8)
    if not rsrc_rva:
        raise FlashError("no resource directory")
    base = rva2off(rsrc_rva)
    for path, rva, size in _rsrc_walk(d, base, 0, []):
        if str(path[0]).upper() == res_type.upper() and path[1] == res_id:
            o = rva2off(rva)
            return d[o:o + size]
    raise FlashError(f"resource {res_type}/{res_id} not found in {exe_path}")


# --------------------------------------------------------------------------
# HID report-descriptor parsing (needed because Linux hidraw exposes a whole
# interface, while Windows exposes one device per top-level collection)
# --------------------------------------------------------------------------

@dataclass
class Collection:
    usage_page: int
    usage: int
    in_bits: Dict[int, int] = field(default_factory=dict)    # report id -> bits
    out_bits: Dict[int, int] = field(default_factory=dict)
    feat_bits: Dict[int, int] = field(default_factory=dict)

    @staticmethod
    def _bytes(m: Dict[int, int], rid: int) -> Optional[int]:
        return None if rid not in m else (m[rid] + 7) // 8

    def out_len(self, rid: int = 0) -> Optional[int]:
        return self._bytes(self.out_bits, rid)

    def in_len(self, rid: int = 0) -> Optional[int]:
        return self._bytes(self.in_bits, rid)


def parse_report_descriptor(desc: bytes) -> List[Collection]:
    cols: List[Collection] = []
    cur: Optional[Collection] = None
    depth = 0
    g = {"page": 0, "size": 0, "count": 0, "rid": 0}
    stack: list = []
    usages: List[int] = []
    i = 0
    while i < len(desc):
        b = desc[i]
        if b == 0xFE:                     # long item - skip
            i += 3 + (desc[i + 1] if i + 1 < len(desc) else 0)
            continue
        size = b & 3
        size = 4 if size == 3 else size
        typ, tag = (b >> 2) & 3, b >> 4
        val = int.from_bytes(desc[i + 1:i + 1 + size], "little")
        i += 1 + size
        if typ == 1:                                       # global
            if tag == 0:
                g["page"] = val
            elif tag == 7:
                g["size"] = val
            elif tag == 8:
                g["rid"] = val
            elif tag == 9:
                g["count"] = val
            elif tag == 10:
                stack.append(dict(g))
            elif tag == 11 and stack:
                g = stack.pop()
        elif typ == 2:                                     # local
            if tag == 0:
                usages.append(val)
        else:                                              # main (typ == 0)
            if tag == 0xA:                                 # Collection
                if depth == 0:
                    if usages:
                        u = usages[0]
                        page, usage = (u >> 16, u & 0xFFFF) if u > 0xFFFF else (g["page"], u)
                    else:
                        page, usage = g["page"], 0
                    cur = Collection(page, usage)
                    cols.append(cur)
                depth += 1
            elif tag == 0xC:                               # End Collection
                depth = max(0, depth - 1)
                if depth == 0:
                    cur = None
            elif tag in (8, 9, 0xB) and cur is not None:   # Input / Output / Feature
                bucket = {8: cur.in_bits, 9: cur.out_bits, 0xB: cur.feat_bits}[tag]
                bucket[g["rid"]] = bucket.get(g["rid"], 0) + g["size"] * g["count"]
            if typ == 0:
                usages = []
    return cols


# --------------------------------------------------------------------------
# hidraw enumeration / transport
# --------------------------------------------------------------------------

@dataclass
class HidInfo:
    path: str
    vid: int
    pid: int
    name: str
    collections: List[Collection]

    def find_collection(self, page: int, usage: int) -> Optional[Collection]:
        for c in self.collections:
            if c.usage_page == page and c.usage == usage:
                return c
        return None


def enumerate_hidraw(sysfs: str = "/sys/class/hidraw", devdir: str = "/dev") -> List[HidInfo]:
    out = []
    for node in sorted(glob.glob(os.path.join(sysfs, "hidraw*")),
                       key=lambda p: int(re.sub(r"\D", "", os.path.basename(p)) or 0)):
        dev = os.path.join(node, "device")
        try:
            with open(os.path.join(dev, "uevent")) as fh:
                uevent = fh.read()
            with open(os.path.join(dev, "report_descriptor"), "rb") as fh:
                desc = fh.read()
        except OSError:
            continue
        m = re.search(r"HID_ID=([0-9A-Fa-f]+):([0-9A-Fa-f]+):([0-9A-Fa-f]+)", uevent)
        if not m:
            continue
        nm = re.search(r"HID_NAME=(.*)", uevent)
        out.append(HidInfo(os.path.join(devdir, os.path.basename(node)),
                           int(m.group(2), 16) & 0xFFFF, int(m.group(3), 16) & 0xFFFF,
                           nm.group(1).strip() if nm else "", parse_report_descriptor(desc)))
    return out


def find_interfaces(devs: Iterable[HidInfo], ids: Iterable[Tuple[int, int]],
                    usage: Tuple[int, int]) -> List[Tuple[HidInfo, Collection]]:
    ids = set(ids)
    res = []
    for d in devs:
        if (d.vid, d.pid) in ids:
            c = d.find_collection(*usage)
            if c:
                res.append((d, c))
    return res


class HidrawDevice:
    """Windows-hidapi-compatible packet I/O on top of hidraw.

    transact() takes the same 1024-byte buffer the Windows tool builds
    (byte 0 = report ID 0) and returns the reply payload *without* a report-ID byte,
    which is exactly what hid_read() hands back to the Windows tool.
    """

    def __init__(self, path: str, out_len: int):
        self.path = path
        self.out_len = out_len            # payload bytes of the output report (no report ID)
        try:
            self.fd = os.open(path, os.O_RDWR)
        except PermissionError as e:
            raise FlashError(f"cannot open {path}: permission denied - install "
                             f"99-ace60pro.rules (see README) or run as root") from e

    def close(self) -> None:
        if self.fd >= 0:
            os.close(self.fd)
            self.fd = -1

    def __enter__(self):
        return self

    def __exit__(self, *a):
        self.close()

    def _drain(self) -> None:
        while select.select([self.fd], [], [], 0)[0]:
            os.read(self.fd, 4096)

    def transact(self, pkt: bytes, timeout: float = 1.0) -> Optional[bytes]:
        wire = bytes(pkt[:1 + self.out_len])
        if len(wire) < 1 + self.out_len:
            wire += bytes(1 + self.out_len - len(wire))
        self._drain()
        try:
            n = os.write(self.fd, wire)
        except OSError:
            time.sleep(0.002)                 # the Windows tool retries once after Sleep(2)
            n = os.write(self.fd, wire)
        if n <= 0:
            return None
        if not select.select([self.fd], [], [], timeout)[0]:
            return None
        return os.read(self.fd, 4096)

    def send_only(self, pkt: bytes) -> None:
        wire = bytes(pkt[:1 + self.out_len])
        wire += bytes(max(0, 1 + self.out_len - len(wire)))
        os.write(self.fd, wire)


class DryRunDevice:
    """Records packets, answers 'success' to everything."""

    def __init__(self):
        self.packets: List[bytes] = []

    def transact(self, pkt: bytes, timeout: float = 1.0) -> Optional[bytes]:
        self.packets.append(bytes(pkt))
        return bytes(64)

    def send_only(self, pkt: bytes) -> None:
        self.packets.append(bytes(pkt))

    def close(self):
        pass


# --------------------------------------------------------------------------
# Protocol
# --------------------------------------------------------------------------

def _pkt(cmd: int, length: int, body: bytes = b"") -> bytearray:
    p = bytearray(PKT_LEN)
    p[1] = cmd
    p[2] = length
    p[3:3 + len(body)] = body
    return p


def pkt_enter_bootloader() -> bytes:
    p = _pkt(CMD_ENTER_BOOTLOADER, 6)
    p[5] = 0x01
    p[9] = 0x51
    return bytes(p)


def pkt_init(vid: int, pid: int) -> bytes:
    p = _pkt(CMD_INIT, 7, struct.pack("<HHB", vid, pid, 0))
    return bytes(p)


def pkt_chunk(cmd: int, offset: int, data: bytes) -> bytes:
    assert 0 < len(data) <= CHUNK
    p = _pkt(cmd, len(data), struct.pack("<I", offset) + data)
    return bytes(p)


def pkt_simple(cmd: int) -> bytes:
    return bytes(_pkt(cmd, 1))


def reply_ok(r: Optional[bytes]) -> bool:
    return r is not None and len(r) >= 2 and r[0] == 0 and r[1] == 0


Progress = Callable[[str, int, int], None]


def _need_ok(dev, pkt: bytes, what: str, retries: int = 0, timeout: float = 1.0) -> None:
    """Send pkt and require a 00 00 reply. Only offset-addressed chunk packets are
    retried (re-sending one is idempotent); init/finish are never repeated blindly."""
    last = None
    for _ in range(retries + 1):
        last = dev.transact(pkt, timeout)
        if reply_ok(last):
            return
        time.sleep(0.01)
    raise FlashError(f"{what}: device answered "
                     f"{'nothing' if last is None else last[:4].hex(' ')} (expected 00 00)")


def flash_image(dev, image: bytes, vid: int, pid: int, progress: Optional[Progress] = None) -> None:
    """Replays the exact sequence the Windows tool sends to the bootloader."""
    if not image:
        raise FlashError("empty image")
    if len(image) > MAX_IMAGE:
        raise FlashError(f"image is {len(image)} bytes; vendor tool limit is {MAX_IMAGE}")
    prog = progress or (lambda *_: None)

    prog("init", 0, 1)
    _need_ok(dev, pkt_init(vid, pid), "init (0x81)")
    prog("init", 1, 1)

    for phase, cmd in (("pass1", CMD_PASS1), ("pass2", CMD_PASS2)):
        for off in range(0, len(image), CHUNK):
            prog(phase, off, len(image))
            _need_ok(dev, pkt_chunk(cmd, off, image[off:off + CHUNK]),
                     f"{phase} chunk @0x{off:06x} (cmd 0x{cmd:02x})", retries=2)
        prog(phase, len(image), len(image))

    _need_ok(dev, pkt_simple(CMD_DONE), "finish (0x83)")
    # The device resets itself here; the Windows tool tolerates a missing reply.
    try:
        dev.transact(pkt_simple(CMD_RESET), 0.5)
    except OSError:
        pass
    prog("reset", 1, 1)


# --------------------------------------------------------------------------
# CLI
# --------------------------------------------------------------------------

def _bar(phase: str, done: int, total: int) -> None:
    if phase in ("init", "reset"):
        return
    w = 30
    fill = int(w * done / max(total, 1))
    sys.stderr.write(f"\r  {phase}  [{'#' * fill}{'.' * (w - fill)}] {100 * done // max(total, 1):3d}%")
    if done >= total:
        sys.stderr.write("\n")
    sys.stderr.flush()


def load_image(args) -> bytes:
    if args.firmware:
        with open(args.firmware, "rb") as f:
            img = f.read()
    elif args.from_exe:
        img = extract_pe_resource(args.from_exe, "BIN", args.resource_id)
    else:
        raise FlashError("give --firmware FILE.bin or --from-exe INSTALLER.exe")
    h = hashlib.sha256(img).hexdigest()
    note = ""
    if args.resource_id in KNOWN_IMAGES and args.from_exe:
        note = "  (matches analysed V109 build)" if h == KNOWN_IMAGES[args.resource_id] else "  (differs from analysed V109 build)"
    print(f"image: {len(img)} bytes, sha256 {h}{note}")
    m = re.search(rb"(\d\d:\d\d:\d\d)\x00+([A-Z][a-z]{2} +\d+ \d{4})", img)
    if m:
        print(f"       build stamp in image: {m.group(2).decode()} {m.group(1).decode()}")
    return img


def cmd_list(args) -> int:
    devs = enumerate_hidraw()
    if not devs:
        print("no hidraw devices found")
        return 1
    known = set(BOOTLOADERS) | set(APP_IDS)
    for d in devs:
        tag = "  <== known" if (d.vid, d.pid) in known else ""
        print(f"{d.path}  {d.vid:04x}:{d.pid:04x}  {d.name}{tag}")
        for c in d.collections:
            print(f"    collection usage_page=0x{c.usage_page:04x} usage=0x{c.usage:04x} "
                  f"in={c.in_len(0)} out={c.out_len(0)} bytes (report id 0)")
    return 0


def cmd_extract(args) -> int:
    img = extract_pe_resource(args.exe, "BIN", args.resource_id)
    out = args.output or f"ace60pro_res{args.resource_id}.bin"
    with open(out, "wb") as f:
        f.write(img)
    print(f"wrote {out}: {len(img)} bytes, sha256 {hashlib.sha256(img).hexdigest()}")
    return 0


def _pick(cands: List[Tuple[HidInfo, Collection]], what: str, forced: Optional[str]):
    if forced:
        for d, c in cands:
            if os.path.realpath(d.path) == os.path.realpath(forced):
                return d, c
        raise FlashError(f"{forced} is not a matching {what} interface")
    if len(cands) > 1:
        raise FlashError(f"several {what} interfaces found ({', '.join(d.path for d, _ in cands)}); "
                         f"pick one with --path")
    return cands[0] if cands else None


def _open(info: HidInfo, col: Collection, out_len_override: Optional[int]) -> HidrawDevice:
    n = out_len_override or col.out_len(0)
    if not n:
        raise FlashError(f"{info.path}: cannot determine output report size from the descriptor "
                         f"(report IDs in use?) - pass --out-len N")
    return HidrawDevice(info.path, n)


def cmd_flash(args) -> int:
    img = load_image(args)
    if len(img) > MAX_IMAGE:
        raise FlashError("image too large for this bootloader (vendor limit 0xC8000)")

    if args.dry_run:
        dev = DryRunDevice()
        vid, pid = args.vid or 0x19F5, args.pid or 0xFF0F
        if not args.no_enter_bootloader:
            dev.send_only(pkt_enter_bootloader())
        flash_image(dev, img, vid, pid, _bar)
        cnt = {}
        for p in dev.packets:
            cnt[p[1]] = cnt.get(p[1], 0) + 1
        print(f"dry run: {len(dev.packets)} packets; per command: " +
              ", ".join(f"0x{k:02x} x{v}" for k, v in sorted(cnt.items())))
        for i in (0, 1, 2, len(dev.packets) - 2, len(dev.packets) - 1):
            print(f"  #{i:<5d} {dev.packets[i][:24].hex(' ')} ...")
        if args.dump:
            with open(args.dump, "wb") as f:
                for p in dev.packets:
                    f.write(p)
            print(f"all packets (1024 B each) written to {args.dump}")
        return 0

    devs = enumerate_hidraw()
    boots = find_interfaces(devs, BOOTLOADERS, BOOT_USAGE)
    picked = _pick(boots, "bootloader", args.path)

    if not picked:
        apps = find_interfaces(devs, APP_IDS, APP_USAGE)
        app = _pick(apps, "keyboard (application-mode)", args.path)
        if args.no_enter_bootloader or not app:
            raise FlashError("no keyboard in bootloader mode found (19f5:ff0f / 41e4:2104). "
                             + ("Put it into bootloader mode manually and retry."
                                if args.no_enter_bootloader else
                                "No application-mode keyboard found either - run `list`."))
        info, col = app
        print(f"keyboard found: {info.path} {info.vid:04x}:{info.pid:04x} {info.name}")
        _confirm(args, info)
        with _open(info, col, args.out_len) as d:
            print("sending 'reboot to bootloader' command ...")
            d.send_only(pkt_enter_bootloader())
        time.sleep(2.0)                               # vendor tool: Sleep(2000)
        for attempt in range(5):                      # vendor tool: 5 x 1 s
            picked = _pick(find_interfaces(enumerate_hidraw(), BOOTLOADERS, BOOT_USAGE), "bootloader", None)
            if picked:
                break
            time.sleep(1.0)
        if not picked:
            raise FlashError("keyboard did not re-enumerate as a bootloader within ~7 s")
    else:
        _confirm(args, picked[0])

    info, col = picked
    vid, pid = info.vid, info.pid
    print(f"bootloader: {info.path} {vid:04x}:{pid:04x} (mode {BOOTLOADERS[(vid, pid)]})")
    with _open(info, col, args.out_len) as d:
        flash_image(d, img, vid, pid, _bar)
    print("done - the keyboard should now reboot into the new firmware.")
    return 0


def _confirm(args, info: HidInfo) -> None:
    if args.yes:
        return
    print("\nThis will overwrite the keyboard firmware. Do not unplug it while flashing.")
    if input(f"Type YES to flash {info.vid:04x}:{info.pid:04x} via {info.path}: ").strip() != "YES":
        raise FlashError("aborted")


def main(argv: Optional[Sequence[str]] = None) -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    sub = ap.add_subparsers(dest="cmd", required=True)

    sub.add_parser("list", help="show hidraw devices and their HID collections").set_defaults(fn=cmd_list)

    e = sub.add_parser("extract", help="pull the firmware image out of the vendor .exe")
    e.add_argument("exe")
    e.add_argument("-o", "--output")
    e.add_argument("--resource-id", type=int, default=DEFAULT_RESOURCE_ID)
    e.set_defaults(fn=cmd_extract)

    f = sub.add_parser("flash", help="flash firmware")
    src = f.add_argument_group("firmware source")
    src.add_argument("--firmware", help="raw .bin image")
    src.add_argument("--from-exe", help="vendor installer to extract the image from")
    src.add_argument("--resource-id", type=int, default=DEFAULT_RESOURCE_ID)
    f.add_argument("--dry-run", action="store_true", help="build all packets, touch no hardware")
    f.add_argument("--dump", help="with --dry-run: write all packets to this file")
    f.add_argument("--path", help="force a specific /dev/hidrawN")
    f.add_argument("--out-len", type=int, help="override output-report payload size (bytes)")
    f.add_argument("--vid", type=lambda x: int(x, 16), help="(dry-run only) bootloader VID, hex")
    f.add_argument("--pid", type=lambda x: int(x, 16), help="(dry-run only) bootloader PID, hex")
    f.add_argument("--no-enter-bootloader", action="store_true",
                   help="do not send the reboot command; keyboard must already be in bootloader mode")
    f.add_argument("-y", "--yes", action="store_true", help="skip confirmation")
    f.set_defaults(fn=cmd_flash)

    args = ap.parse_args(argv)
    try:
        return args.fn(args)
    except FlashError as e:
        print(f"error: {e}", file=sys.stderr)
        return 2
    except KeyboardInterrupt:
        print("\ninterrupted", file=sys.stderr)
        return 130


if __name__ == "__main__":
    sys.exit(main())
