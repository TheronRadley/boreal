#!/usr/bin/env python3
"""Boot the GRUB ISO and exercise the real VGA/PS2/IRQ path in QEMU."""
import os
import socket
import subprocess
import tempfile
import time
from pathlib import Path


def wait_for(predicate, timeout=20):
    deadline = time.monotonic() + timeout
    while time.monotonic() < deadline:
        value = predicate()
        if value:
            return value
        time.sleep(0.15)
    raise AssertionError("timed out waiting for QEMU")


with tempfile.TemporaryDirectory(prefix="boreal-test-") as tmp:
    sock_path = os.path.join(tmp, "monitor.sock")
    screen_path = os.path.join(tmp, "vga.bin")
    process = subprocess.Popen([
        "qemu-system-i386", "-machine", "pc", "-m", "64M", "-boot", "d",
        "-cdrom", "boreal.iso", "-display", "none",
        "-monitor", f"unix:{sock_path},server=on,wait=off",
    ], stdout=subprocess.DEVNULL, stderr=subprocess.PIPE)
    stage = "starting QEMU"
    try:
        wait_for(lambda: os.path.exists(sock_path))
        monitor = socket.socket(socket.AF_UNIX, socket.SOCK_STREAM)
        monitor.settimeout(5)
        monitor.connect(sock_path)
        pending = b""

        def response():
            while b"(qemu) " not in buffer[0]:
                chunk = monitor.recv(4096)
                if not chunk:
                    raise RuntimeError("QEMU monitor disconnected")
                buffer[0] += chunk
            result, buffer[0] = buffer[0].split(b"(qemu) ", 1)
            return result

        buffer = [pending]
        response()

        def command(text):
            monitor.sendall((text + "\n").encode())
            return response()

        def screen():
            command(f'pmemsave 0xb8000 4000 "{screen_path}"')
            data = Path(screen_path).read_bytes()
            return "\n".join(data[row * 160:row * 160 + 160:2].decode("ascii", "replace")
                             for row in range(25))

        def contains(text):
            current = screen()
            return current if text in current else None

        def contains_line(text):
            current = screen()
            return current if text in [line.rstrip() for line in current.splitlines()] else None

        def key(name):
            command(f"sendkey {name} 30")
            time.sleep(0.06)

        def type_line(text):
            names = {" ": "spc", ".": "dot", "/": "slash", "-": "minus"}
            for char in text:
                key(names.get(char, char))
            key("ret")

        stage = "initial boot"
        wait_for(lambda: contains("boreal> "))
        stage = "memory self-test"
        type_line("selftest")
        wait_for(lambda: contains("Memory self-test passed."))
        stage = "filesystem"
        type_line("mkdir docs")
        type_line("cd docs")
        type_line("pwd")
        wait_for(lambda: contains("/docs"))
        type_line("write note hello")
        type_line("cat note")
        wait_for(lambda: contains_line("hello"))
        stage = "editor"
        type_line("edit note")
        wait_for(lambda: contains("Enter replacement text"))
        type_line("updated")
        type_line(".")
        wait_for(lambda: contains("Saved in memory"))
        type_line("cat note")
        wait_for(lambda: contains_line("updated"))
        stage = "history and completion"
        type_line("clear")
        key("u"); key("p"); key("t"); key("tab"); key("ret")
        wait_for(lambda: contains("boreal> uptime"))
        wait_for(lambda: contains(" seconds"))
        key("up"); key("ret")
        wait_for(lambda: screen().count("boreal> uptime") >= 2)
        stage = "memory command"
        type_line("mem")
        wait_for(lambda: contains("Free / managed physical memory"))
        stage = "reset and volatility"
        command("system_reset")
        wait_for(lambda: contains("RAM filesystem: changes are lost on reboot."))
        type_line("cat /docs/note")
        wait_for(lambda: contains("File not found."))
        print("QEMU GRUB boot, memory, shell, editor, history and volatile filesystem: PASS")
    except Exception as exc:
        try:
            detail = screen().replace("%", "%25").replace("\n", "%0A").replace("\r", "%0D")
        except Exception:
            detail = "screen unavailable"
        print(f"::error title=QEMU {stage}::{exc}%0A{detail}", flush=True)
        raise
    finally:
        process.terminate()
        try:
            process.wait(timeout=5)
        except subprocess.TimeoutExpired:
            process.kill()
            process.wait()
