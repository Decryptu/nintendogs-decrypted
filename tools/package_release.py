#!/usr/bin/env python3
"""Package clean distributable release artifacts (no Nintendo IP)."""

from __future__ import annotations

import argparse
import platform
import sys
from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"


def default_platform_tag() -> str:
    if sys.platform == "win32":
        return "win64"
    if sys.platform == "darwin":
        arch = platform.machine().lower()
        return "macos-arm64" if arch in ("arm64", "aarch64") else "macos-x64"
    return "linux-x64"


def build_apworld() -> Path:
    DIST.mkdir(parents=True, exist_ok=True)
    out_path = DIST / "nintendogs.apworld"
    src_dir = ROOT / "apworld" / "nintendogs"
    with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for p in sorted(src_dir.rglob("*")):
            if p.is_file() and "__pycache__" not in p.parts and p.suffix != ".pyc":
                arcname = Path("nintendogs") / p.relative_to(src_dir)
                zf.write(p, arcname)
    return out_path


def build_client_zip(build_dir: Path, zip_name: str) -> Path | None:
    exe = build_dir / "platform" / "app" / "nintendogs_native.exe"
    if not exe.exists():
        exe = build_dir / "platform" / "app" / "nintendogs_native"
    if not exe.exists():
        return None
    DIST.mkdir(parents=True, exist_ok=True)
    out_path = DIST / zip_name
    with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as zf:
        zf.write(exe, exe.name)
        rl_manifest = ROOT / "recomplauncher.json"
        if rl_manifest.exists():
            zf.write(rl_manifest, "recomplauncher.json")
        zf.write(ROOT / "README.md", "README.md")
        zf.write(ROOT / "assets" / "README.md", "assets/README.md")
    return out_path


def build_poptracker_zip() -> Path | None:
    src_dir = ROOT / "tracker"
    if not src_dir.exists():
        return None
    DIST.mkdir(parents=True, exist_ok=True)
    out_path = DIST / "nintendogs-poptracker.zip"
    with zipfile.ZipFile(out_path, "w", zipfile.ZIP_DEFLATED) as zf:
        for p in sorted(src_dir.rglob("*")):
            if p.is_file():
                zf.write(p, p.relative_to(src_dir))
    return out_path


def main() -> None:
    parser = argparse.ArgumentParser(description="Package clean release artifacts.")
    parser.add_argument(
        "--platform",
        default=default_platform_tag(),
        help="Target platform suffix (e.g. win64, linux-x64, macos-arm64)",
    )
    parser.add_argument(
        "--no-apworld",
        action="store_true",
        help="Skip building nintendogs.apworld (useful on non-primary CI matrix jobs)",
    )
    args = parser.parse_args()

    if not args.no_apworld:
        apw = build_apworld()
        print(f"Created {apw.relative_to(ROOT)} ({apw.stat().st_size} bytes)")
        pt = build_poptracker_zip()
        if pt:
            print(f"Created {pt.relative_to(ROOT)} ({pt.stat().st_size} bytes)")
    for bdir, name in [
        (ROOT / "build", f"nintendogs-decrypted-vanilla-{args.platform}.zip"),
        (ROOT / "build-ap", f"nintendogs-decrypted-ap-{args.platform}.zip"),
    ]:
        z = build_client_zip(bdir, name)
        if z:
            print(f"Created {z.relative_to(ROOT)} ({z.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
