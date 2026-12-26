#!/usr/bin/env python3
"""Package clean distributable release artifacts (no Nintendo IP)."""

from pathlib import Path
import zipfile

ROOT = Path(__file__).resolve().parents[1]
DIST = ROOT / "dist"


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
        zf.write(ROOT / "README.md", "README.md")
        zf.write(ROOT / "assets" / "README.md", "assets/README.md")
    return out_path


def main() -> None:
    apw = build_apworld()
    print(f"Created {apw.relative_to(ROOT)} ({apw.stat().st_size} bytes)")
    for bdir, name in [
        (ROOT / "build", "nintendogs-decrypted-vanilla-win64.zip"),
        (ROOT / "build-ap", "nintendogs-decrypted-ap-win64.zip"),
    ]:
        z = build_client_zip(bdir, name)
        if z:
            print(f"Created {z.relative_to(ROOT)} ({z.stat().st_size} bytes)")


if __name__ == "__main__":
    main()
