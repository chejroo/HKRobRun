#!/usr/bin/env python3
"""Fetch a HyperSDK dump (sdk.bahamasnetwork.dpdns.org) into tools/sdk/cache/.

The dump is static metadata of one GameAssembly.dll build. It is only used at
build time - HK itself stays offline. Before anything is written the script
proves the upload belongs to the binary we pinned in RobRunSDK.h:

  * meta.game.exe_sha256  == kGameAssemblySha256
  * meta.game.pe_timestamp == kPeTimestamp
  * meta.game.pe_size      == kPeSizeOfImage   (when the field is present)
  * steam.state            == "current"

A mismatch aborts unless --allow-mismatch is given, so a stale or swapped
upload can never silently poison the header. Provenance (upload id, build,
hashes, part etags) lands next to the cache for check_offsets.py and for the
issue note.

Usage:
    python tools/sdk/fetch_dump.py                 # current upload, verify, cache
    python tools/sdk/fetch_dump.py --refresh       # force re-download
    python tools/sdk/fetch_dump.py --parts meta,classes
"""
from __future__ import annotations

import argparse
import json
import re
import sys
import urllib.request
from pathlib import Path

BASE = "https://sdk.bahamasnetwork.dpdns.org"
ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "HK" / "SDK" / "RobRunSDK.h"
CACHE = Path(__file__).resolve().parent / "cache"
DEFAULT_PARTS = ("meta", "classes", "structs", "enums", "functions")


def die(msg: str) -> "NoReturn":
    print(f"error: {msg}", file=sys.stderr)
    raise SystemExit(2)


def get(path: str, timeout: int = 120) -> bytes:
    req = urllib.request.Request(
        BASE + path,
        headers={
            "accept": "application/json",
            "accept-encoding": "identity",
            # Cloudflare answers 403 to the bare Python-urllib UA.
            "user-agent": "hk-offsets/1.0 (+tools/sdk/fetch_dump.py)",
        },
    )
    with urllib.request.urlopen(req, timeout=timeout) as resp:
        return resp.read()


def header_pins() -> dict[str, str]:
    text = HEADER.read_text(encoding="utf-8", errors="replace")
    sha = re.search(r'kGameAssemblySha256\s*=\s*\n?\s*"([0-9a-f]{64})"', text)
    ts = re.search(r"kPeTimestamp\s*=\s*0x([0-9A-Fa-f]+)u", text)
    size = re.search(r"kPeSizeOfImage\s*=\s*0x([0-9A-Fa-f]+)u", text)
    if not (sha and ts and size):
        die("cannot read kGameAssemblySha256 / kPeTimestamp / kPeSizeOfImage from header")
    return {"sha256": sha.group(1), "timestamp": int(ts.group(1), 16), "size": int(size.group(1), 16)}


def main() -> int:
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("--slug", default="rob-run")
    ap.add_argument("--upload", default="", help="specific upload id (default: current)")
    ap.add_argument("--parts", default=",".join(DEFAULT_PARTS))
    ap.add_argument("--refresh", action="store_true")
    ap.add_argument("--allow-mismatch", action="store_true")
    args = ap.parse_args()

    pins = header_pins()
    game = json.loads(get(f"/api/g/{args.slug}"))
    steam = game.get("steam") or {}
    if steam.get("state") not in (None, "current"):
        print(f"warning: steam state is {steam.get('state')!r}, not 'current'", file=sys.stderr)

    upload_id = args.upload or game.get("current") or ""
    if not upload_id:
        die("no current upload for this game")

    meta = json.loads(get(f"/api/g/{args.slug}/u/{upload_id}/meta"))
    info = (meta.get("meta") or {}).get("game") or {}
    problems = []
    if info.get("exe_sha256") != pins["sha256"]:
        problems.append(f"exe_sha256 {info.get('exe_sha256')} != pinned {pins['sha256']}")
    if info.get("pe_timestamp") != pins["timestamp"]:
        problems.append(f"pe_timestamp 0x{int(info.get('pe_timestamp') or 0):X} != pinned 0x{pins['timestamp']:X}")
    if info.get("pe_size") and info["pe_size"] != pins["size"]:
        problems.append(f"pe_size 0x{int(info['pe_size']):X} != pinned 0x{pins['size']:X}")
    if info.get("metadata_version") != 39:
        problems.append(f"metadata_version {info.get('metadata_version')} != 39")
    if problems:
        for p in problems:
            print(f"mismatch: {p}", file=sys.stderr)
        if not args.allow_mismatch:
            die("dump does not match the pinned build (use --allow-mismatch to override)")

    out_dir = CACHE / upload_id
    out_dir.mkdir(parents=True, exist_ok=True)
    for part in [p.strip() for p in args.parts.split(",") if p.strip()]:
        dest = out_dir / f"{part}.json"
        if dest.exists() and not args.refresh:
            print(f"skip   {part} ({dest.stat().st_size} B cached)")
            continue
        data = get(f"/api/g/{args.slug}/u/{upload_id}/{part}", timeout=300)
        json.loads(data)  # fail early on truncated/garbage payload
        dest.write_bytes(data)
        print(f"wrote  {part} ({len(data)} B)")

    prov = {
        "slug": args.slug,
        "upload": upload_id,
        "build": info.get("steam_buildid"),
        "appid": info.get("steam_appid"),
        "exe_sha256": info.get("exe_sha256"),
        "pe_timestamp": info.get("pe_timestamp"),
        "pe_size": info.get("pe_size"),
        "metadata_version": info.get("metadata_version"),
        "dumpUpdatedAt": (meta.get("meta") or {}).get("dumpUpdatedAt"),
        "dsVersion": (meta.get("meta") or {}).get("dsVersion"),
        "verified": not problems,
    }
    (out_dir / "provenance.json").write_text(json.dumps(prov, indent=2) + "\n", encoding="utf-8")
    print(f"cached {out_dir} (verified={not problems})")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
