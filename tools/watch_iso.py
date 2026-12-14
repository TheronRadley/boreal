#!/usr/bin/env python3
"""Rebuild the root ISO after source changes while this process is running."""
import hashlib
import os
from pathlib import Path
import subprocess
import time

ROOT = Path(__file__).resolve().parent.parent
os.chdir(ROOT)


def inputs():
    files = [ROOT / "Makefile"]
    for directory in ("kernel", "include", "boot", "examples"):
        files.extend(p for p in (ROOT / directory).rglob("*") if p.is_file())
    return sorted(files)


def fingerprint():
    digest = hashlib.sha256()
    for path in inputs():
        try:
            digest.update(str(path.relative_to(ROOT)).encode())
            digest.update(b"\0")
            digest.update(path.read_bytes())
            digest.update(b"\0")
        except FileNotFoundError:
            # An editor may replace a file between enumeration and reading it.
            return None
    return digest.digest()


def main():
    previous = None
    previously_missing = False
    print("Watching Boreal inputs; press Ctrl-C to stop.", flush=True)
    try:
        while True:
            current = fingerprint()
            missing = not (ROOT / "boreal.iso").exists()
            if current is not None and (current != previous or (missing and not previously_missing)):
                print("Rebuilding boreal.iso...", flush=True)
                result = subprocess.run(["make", "iso"], check=False)
                if result.returncode:
                    print("Build failed; the previous ISO was not replaced. Fix an input to retry.", flush=True)
                previous = current
            previously_missing = not (ROOT / "boreal.iso").exists()
            time.sleep(1)
    except KeyboardInterrupt:
        print("\nStopped watching.", flush=True)


if __name__ == "__main__":
    main()
