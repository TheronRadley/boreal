#!/usr/bin/env python3
"""Exercise actual x86 page tables in a disposable, test-only QEMU ISO."""
import os
import socket
import subprocess
import sys
import tempfile
import time
from pathlib import Path


def wait_for(predicate, timeout=30):
    end = time.monotonic() + timeout
    while time.monotonic() < end:
        if predicate():
            return
        time.sleep(0.1)
    raise AssertionError("timed out waiting for framebuffer mapping test")


if len(sys.argv) != 2:
    raise SystemExit("usage: qemu_framebuffer_paging.py TEST.iso")
with tempfile.TemporaryDirectory(prefix="boreal-fb-paging-") as tmp:
    monitor_path = os.path.join(tmp, "monitor.sock")
    screen_path = os.path.join(tmp, "screen.bin")
    physical_path = os.path.join(tmp, "physical.bin")
    log_dir = Path("build/qemu-logs")
    log_dir.mkdir(parents=True, exist_ok=True)
    with (log_dir / "qemu-framebuffer-paging.log").open("wb") as log:
        process = subprocess.Popen([
            "qemu-system-i386", "-machine", "pc", "-m", "320M", "-boot", "d",
            "-cdrom", sys.argv[1], "-display", "none", "-no-reboot",
            "-monitor", f"unix:{monitor_path},server=on,wait=off",
        ], stdout=log, stderr=subprocess.STDOUT)
        try:
            wait_for(lambda: os.path.exists(monitor_path) or process.poll() is not None)
            if process.poll() is not None:
                raise AssertionError("QEMU exited before opening monitor")
            monitor = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
            monitor.settimeout(5)
            monitor.connect(monitor_path)
            def response():
                nonlocal_buffer = bytearray()
                while b"(qemu) " not in nonlocal_buffer:
                    data = monitor.recv(4096)
                    if not data:
                        raise RuntimeError("QEMU monitor disconnected")
                    nonlocal_buffer.extend(data)
                return bytes(nonlocal_buffer)

            response()

            def command(text):
                monitor.sendall((text + "\n").encode())
                return response()

            def boot_complete():
                if process.poll() is not None:
                    raise AssertionError("QEMU stopped before reaching the shell")
                command(f'pmemsave 0xb8000 4000 "{screen_path}"')
                data = Path(screen_path).read_bytes()
                text = "\n".join(data[y * 160:y * 160 + 160:2].decode("ascii", "replace") for y in range(25))
                if "Framebuffer mapping self-test FAILED." in text:
                    raise AssertionError(text)
                return "Framebuffer mapping self-test passed." in text and "boreal@tty1:/$ " in text

            wait_for(boot_complete)
            command(f'pmemsave 0x10000000 4 "{physical_path}"')
            assert Path(physical_path).read_bytes() == (0x34b0ea2).to_bytes(4, "little")
            monitor.close()
            print("QEMU framebuffer paging and address-space sharing test passed")
        finally:
            process.terminate()
            try:
                process.wait(timeout=5)
            except subprocess.TimeoutExpired:
                process.kill()
                process.wait()
