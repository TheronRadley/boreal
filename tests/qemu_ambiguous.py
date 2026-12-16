#!/usr/bin/env python3
"""Exercise ambiguous snapshot handling on a disposable synthetic IDE disk."""
import os
import socket
import struct
import subprocess
import tempfile
import time
from pathlib import Path

SECTOR = 512
RECORD = 4 + 32 + 1024
SNAPSHOT_SIZE = 32 * RECORD
DATA_SECTORS = (SNAPSHOT_SIZE + SECTOR - 1) // SECTOR


def wait_for(predicate, timeout=20):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        result = predicate()
        if result:
            return result
        time.sleep(0.15)
    raise AssertionError("timed out waiting for QEMU")


def snapshot(content):
    data = bytearray(SNAPSHOT_SIZE)
    data[0:2] = b"\x01\x01"  # Root directory.
    data[RECORD] = 1  # File in root.
    data[RECORD + 4:RECORD + 9] = b"note\0"
    start = RECORD + 4 + 32
    data[start:start + len(content)] = content
    return data


def checksum(data):
    value = 2166136261
    for byte in data:
        value = ((value ^ byte) * 16777619) & 0xffffffff
    return value


def disk_image():
    image = bytearray(140 * SECTOR)
    image[0:8] = b"BOREALD1"
    struct.pack_into("<I", image, 8, 1)
    for slot, text in enumerate((b"first", b"second")):
        data = snapshot(text)
        header = (1 + slot * (1 + DATA_SECTORS)) * SECTOR
        image[header:header + 8] = b"BORSNAP1"
        struct.pack_into("<III", image, header + 8, 7, SNAPSHOT_SIZE, checksum(data))
        image[header + SECTOR:header + SECTOR + len(data)] = data
    return bytes(image)


with tempfile.TemporaryDirectory(prefix="boreal-ambiguous-") as tmp:
    root = Path(tmp)
    disk, screen_file, sock = root / "disk.img", root / "vga.bin", root / "monitor.sock"
    original = disk_image()
    disk.write_bytes(original)
    log_dir = Path("build/qemu-logs")
    log_dir.mkdir(parents=True, exist_ok=True)
    with (log_dir / "qemu-ambiguous.log").open("wb") as log:
        process = subprocess.Popen([
            "qemu-system-i386", "-machine", "pc", "-m", "64M", "-boot", "d",
            "-cdrom", "boreal.iso", "-display", "none",
            "-monitor", f"unix:{sock},server=on,wait=off",
            "-drive", f"file={disk},format=raw,if=ide,index=0",
        ], stdout=log, stderr=subprocess.STDOUT)
        stage = "startup"
        screen = None
        try:
            wait_for(sock.exists)
            monitor = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            monitor.settimeout(5)
            monitor.connect(str(sock))
            pending = [b""]

            def response():
                while b"(qemu) " not in pending[0]:
                    chunk = monitor.recv(4096)
                    if not chunk:
                        raise RuntimeError("QEMU monitor disconnected")
                    pending[0] += chunk
                result, pending[0] = pending[0].split(b"(qemu) ", 1)
                return result

            response()

            def command(text):
                monitor.sendall((text + "\n").encode())
                return response()

            def screen():
                command(f'pmemsave 0xb8000 4000 "{screen_file}"')
                data = screen_file.read_bytes()
                return "\n".join(data[y * 160:y * 160 + 160:2].decode("ascii", "replace")
                                 for y in range(25))

            def contains(text):
                return text in screen()

            def contains_line(text):
                return text in [row.rstrip() for row in screen().splitlines()]

            def key(name):
                command(f"sendkey {name} 30")
                time.sleep(0.06)

            def line(text):
                mapping = {" ": "spc", "/": "slash", ".": "dot", "-": "minus"}
                for char in text:
                    key(mapping.get(char, char))
                key("ret")

            wait_for(lambda: contains("boreal@tty1:/$ "))
            stage = "ambiguous verify and safe refusal"
            line("disk verify")
            wait_for(lambda: contains("Slot 0: valid, generation 7"))
            wait_for(lambda: contains("Slot 1: valid, generation 7"))
            wait_for(lambda: contains("Newest slot unknown: ambiguous generations."))
            line("disk compare")
            wait_for(lambda: contains("Ambiguous snapshot generations"))
            line("clear"); line("disk save")
            wait_for(lambda: contains("Ambiguous snapshot generations"))
            line("write guard keep")
            line("clear"); line("disk load discard")
            wait_for(lambda: contains("Ambiguous snapshot generations"))
            line("cat guard")
            wait_for(lambda: contains_line("keep"))
            stage = "preview and exact recovery"
            line("storage")
            wait_for(lambda: contains("Snapshot order ambiguous"))
            key("p"); wait_for(lambda: contains("Preview which slot?")); key("0")
            wait_for(lambda: contains("SNAPSHOT BROWSER")); wait_for(lambda: contains("first"))
            key("esc"); wait_for(lambda: contains("STORAGE MANAGER"))
            key("esc")
            line("disk load 0 discard")
            wait_for(lambda: contains("Disk snapshot loaded; RAM filesystem replaced."))
            line("cat note"); wait_for(lambda: contains_line("first"))
            line("storage"); wait_for(lambda: contains("Snapshot order ambiguous"))
            key("l"); wait_for(lambda: contains("Load available?")); key("y")
            wait_for(lambda: contains("Ambiguous generations; preview or load exact slot."))
            key("1"); wait_for(lambda: contains("Load slot 1?")); key("y")
            wait_for(lambda: contains("Snapshot loaded; RAM files replaced.")); key("esc")
            line("cat note"); wait_for(lambda: contains_line("second"))
            assert disk.read_bytes() == original, "read-only handling modified the disk"
            print("QEMU ambiguous snapshot handling: PASS")
        except Exception as exc:
            try:
                detail = screen() if screen else "screen unavailable"
            except Exception:
                detail = "screen unavailable"
            print(f"QEMU ambiguous snapshot test failed at {stage}: {exc}\n{detail}", flush=True)
            raise
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
