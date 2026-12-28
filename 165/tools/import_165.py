#!/usr/bin/env python3
"""Extract the pinned 20F66 OS/SystemOS APFS containers from an iPadOS 16.5 IPSW.

Linux host version; uses 7z for the UDIF OS image. Does not touch a device.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import plistlib
import shutil
import struct
import subprocess
import sys
import tempfile
import zipfile
from pathlib import Path


def sha256(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        while chunk := f.read(8 * 1024 * 1024):
            h.update(chunk)
    return h.hexdigest()


def validate_apfs(path: Path, expected: dict) -> None:
    if path.stat().st_size != expected["bytes"]:
        raise SystemExit(f"size mismatch: {path}")
    with path.open("rb") as f:
        head = f.read(48)
    if head[32:36] != b"NXSB":
        raise SystemExit(f"not a raw APFS container: {path}")
    block_size, blocks = struct.unpack_from("<IQ", head, 36)
    if block_size != 4096 or block_size * blocks != expected["bytes"]:
        raise SystemExit(f"APFS geometry mismatch: {path}")
    actual = sha256(path)
    if actual != expected["sha256"]:
        raise SystemExit(f"sha256 mismatch: {path}")


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__)
    ap.add_argument("--ipsw", type=Path, required=True)
    ap.add_argument("--config", type=Path, default=Path(__file__).resolve().parents[1] / "configs/20F66.json")
    ap.add_argument("--output", type=Path, default=Path("build/165-inputs"))
    args = ap.parse_args()

    cfg = json.loads(args.config.read_text(encoding="utf-8"))
    if args.ipsw.stat().st_size != cfg["total_bytes"]:
        raise SystemExit("IPSW size mismatch")
    args.output.mkdir(parents=True, exist_ok=True)
    expected = {x["filename"]: x for x in cfg["files"]}
    targets = {name: args.output / name for name in expected}
    if any(p.exists() for p in targets.values()):
        raise SystemExit("output already exists; remove it first")

    with zipfile.ZipFile(args.ipsw) as z:
        raw_manifest = z.read("BuildManifest.plist")
        if hashlib.sha256(raw_manifest).hexdigest() != cfg["buildmanifest_sha256"]:
            raise SystemExit("BuildManifest sha256 mismatch")
        manifest = plistlib.loads(raw_manifest)
        if manifest.get("ProductVersion") != cfg["version"] or manifest.get("ProductBuildVersion") != cfg["build"]:
            raise SystemExit("IPSW is not iPadOS 16.5 20F66")
        matches = [x for x in manifest["BuildIdentities"]
                   if x["Info"]["DeviceClass"] == cfg["device_class"]
                   and x["Info"]["RestoreBehavior"] == "Erase"]
        if len(matches) != 1:
            raise SystemExit("missing unique Erase identity")
        ident = matches[0]["Manifest"]
        paths = {k: ident[k]["Info"]["Path"] for k in ("OS", "Cryptex1,SystemOS")}
        if "DeviceTree" in ident:
            paths["DeviceTree"] = ident["DeviceTree"]["Info"]["Path"]

        with tempfile.TemporaryDirectory(prefix="165-import-", dir=args.output) as td:
            tmp = Path(td)
            os_dmg = tmp / "OS.dmg"
            sys_raw = tmp / "SystemOS.apfs"
            for key, dest in (("OS", os_dmg), ("Cryptex1,SystemOS", sys_raw)):
                print(f"extracting {key}...", flush=True)
                with z.open(paths[key]) as src, dest.open("wb") as out:
                    while chunk := src.read(8 * 1024 * 1024):
                        out.write(chunk)
            if "DeviceTree" in paths:
                dt = args.output / "DeviceTree.bin"
                print("extracting DeviceTree...", flush=True)
                with z.open(paths["DeviceTree"]) as src, dt.open("wb") as out:
                    while chunk := src.read(8 * 1024 * 1024):
                        out.write(chunk)
            print("unpacking OS APFS from UDIF...", flush=True)
            os_raw = tmp / "OS.apfs"
            with os_raw.open("wb") as out, (tmp / "7z.log").open("wb") as err:
                p = subprocess.run(["7z", "e", "-tdmg", "-so", str(os_dmg), "3.apfs"],
                                   stdout=out, stderr=err)
            if p.returncode:
                raise SystemExit("7z failed; see " + str(tmp / "7z.log"))
            os_raw.replace(targets["20F66-OS.apfs"])
            sys_raw.replace(targets["20F66-SystemOS.apfs"])

    validate_apfs(targets["20F66-OS.apfs"], expected["20F66-OS.apfs"])
    validate_apfs(targets["20F66-SystemOS.apfs"], expected["20F66-SystemOS.apfs"])
    receipt = {
        "status": "extracted",
        "ipsw": str(args.ipsw),
        "output": str(args.output),
        "files": [
            {"filename": name, "bytes": expected[name]["bytes"], "sha256": expected[name]["sha256"]}
            for name in targets
        ],
        "device_writes_performed": False,
        "device_tree": str(args.output / "DeviceTree.bin") if (args.output / "DeviceTree.bin").exists() else None,
    }
    (args.output / "import-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    print(json.dumps(receipt, indent=2))
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
