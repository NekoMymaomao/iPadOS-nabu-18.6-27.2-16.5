#!/usr/bin/env python3
"""Build a single 16.5 system APFS image from 16.5 OS/SystemOS + bootstrap.

This is the S0 fusion builder on the 27.2 base:
  - 16.5 OS APFS
  - 16.5 SystemOS APFS (placed at /System/Cryptexes/OS)
  - 16.5 bootstrap-install.apfs containers (Boot/NabuInit/AppCryptex) overlaid
  - single output APFS (System volume)

It does not modify a device and does not use the 16.5 installer.
"""
from __future__ import annotations

import argparse
import json
import shutil
import struct
import subprocess
import tempfile
from pathlib import Path
import subprocess


def apfs_containers(path: Path):
    """Return (start, size) for each APFS container in a concatenated image."""
    data = path.read_bytes()
    out = []
    end = 0
    pos = 0
    while True:
        off = data.find(b"NXSB", pos)
        if off < 0:
            break
        pos = off + 4
        start = off - 0x20
        if start < 0 or start < end:
            continue
        if start + 0x30 > len(data):
            continue
        block_size, blocks = struct.unpack_from("<IQ", data, start + 0x24)
        if block_size < 4096 or block_size & (block_size - 1) or blocks == 0:
            continue
        size = block_size * blocks
        if start + size > len(data):
            continue
        out.append((start, size))
        end = start + size
    return out


def extract_apfs(image: Path, out: Path) -> None:
    out.mkdir(parents=True, exist_ok=True)
    log = out.parent / (out.name + ".7z.log")
    with log.open("wb") as err:
        p = subprocess.run(["7z", "x", "-y", "-snl", str(image), "-o" + str(out)],
                           stdout=subprocess.DEVNULL, stderr=err)
    if p.returncode:
        raise SystemExit(f"7z failed for {image}; log: {log}")


def decompress_tree(tree: Path, work: Path) -> None:
    """7z leaves decmpfs-compressed files as *:com.apple.decmpfs; decompress them."""
    root = Path(__file__).resolve().parents[2]
    unzbm = work / "unzbm"
    if not unzbm.exists():
        src = root / "kernel/deps/build/lzbitmap"
        cc = shutil.which("cc") or shutil.which("gcc")
        if not cc:
            raise SystemExit("cc/gcc is required to build unzbm")
        subprocess.run([cc, "-O2", "-w", "-o", str(unzbm), str(src / "unzbm.c"), str(src / "libzbitmap.c")], check=True)
    files = [p for p in tree.rglob("*") if p.is_file() and p.name.endswith(":com.apple.decmpfs")]
    for p in files:
        subprocess.run([str(unzbm), str(p)], check=True)
    left = [p for p in tree.rglob("*") if ":com.apple." in p.name]
    if left:
        raise SystemExit(f"{len(left)} compressed files remain in {tree}")


def merge_tree(src: Path, dst: Path) -> None:
    for item in src.iterdir():
        target = dst / item.name
        if item.is_dir() and not item.is_symlink():
            target.mkdir(parents=True, exist_ok=True)
            merge_tree(item, target)
        else:
            if target.exists() or target.is_symlink():
                if target.is_dir() and not target.is_symlink():
                    shutil.rmtree(target)
                else:
                    target.unlink()
            target.parent.mkdir(parents=True, exist_ok=True)
            if item.is_symlink():
                target.symlink_to(item.readlink())
            else:
                shutil.copy2(item, target, follow_symlinks=False)


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--os", type=Path, required=True)
    ap.add_argument("--systemos", type=Path, required=True)
    ap.add_argument("--bootstrap", type=Path, required=True)
    ap.add_argument("--output", type=Path, required=True)
    ap.add_argument("--work", type=Path, default=Path("build/165-work"))
    ap.add_argument("--plan", action="store_true")
    args = ap.parse_args()

    print("[mkimage16] S0 single-system builder")
    print(f"  OS:        {args.os}")
    print(f"  SystemOS:  {args.systemos}")
    print(f"  bootstrap: {args.bootstrap}")
    print(f"  output:    {args.output}")
    if args.plan:
        return 0

    for f in (args.os, args.systemos, args.bootstrap):
        if not f.is_file():
            raise SystemExit(f"missing input: {f}")
    args.work.mkdir(parents=True, exist_ok=True)
    root = args.work / "system-tree"
    if root.exists():
        shutil.rmtree(root)
    root.mkdir(parents=True)

    # 1. 16.5 OS root
    os_tree = args.work / "os-tree"
    if os_tree.exists():
        shutil.rmtree(os_tree)
    print("extracting 16.5 OS...", flush=True)
    extract_apfs(args.os, os_tree)
    decompress_tree(os_tree, args.work)
    merge_tree(os_tree, root)

    # 2. 16.5 SystemOS cryptex
    sys_tree = args.work / "systemos-tree"
    if sys_tree.exists():
        shutil.rmtree(sys_tree)
    print("extracting 16.5 SystemOS...", flush=True)
    extract_apfs(args.systemos, sys_tree)
    decompress_tree(sys_tree, args.work)
    cryptex = root / "System" / "Cryptexes" / "OS"
    cryptex.mkdir(parents=True, exist_ok=True)
    merge_tree(sys_tree, cryptex)

    # 3. 16.5 bootstrap overlay containers
    containers = apfs_containers(args.bootstrap)
    if not containers:
        raise SystemExit("no APFS containers found in bootstrap")
    for index, (start, size) in enumerate(containers):
        slice_path = args.work / f"bootstrap-{index}.apfs"
        data = args.bootstrap.read_bytes()[start:start + size]
        slice_path.write_bytes(data)
        tree = args.work / f"bootstrap-{index}-tree"
        if tree.exists():
            shutil.rmtree(tree)
        print(f"extracting bootstrap container {index}...", flush=True)
        extract_apfs(slice_path, tree)
        decompress_tree(tree, args.work)
        if index == len(containers) - 1:
            # AppCryptex
            app = root / "System" / "Cryptexes" / "App"
            app.mkdir(parents=True, exist_ok=True)
            merge_tree(tree, app)
        else:
            merge_tree(tree, root)

    # 4. single APFS System image
    mkapfs = Path(__file__).resolve().parents[2] / "tools" / "apfs" / "mkapfs.py"
    args.output.parent.mkdir(parents=True, exist_ok=True)
    print("building single APFS image...", flush=True)
    subprocess.run(["python3", str(mkapfs), "-z", "-o", str(args.output), "System=" + str(root)], check=True)
    report = {
        "status": "built",
        "os": str(args.os),
        "systemos": str(args.systemos),
        "bootstrap": str(args.bootstrap),
        "output": str(args.output),
        "output_bytes": args.output.stat().st_size,
        "bootstrap_containers": containers,
        "single_system_image": True,
        "device_writes_performed": False,
    }
    (args.output.parent / "system16-build-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(report, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
