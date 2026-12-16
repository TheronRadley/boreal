#!/usr/bin/env python3
"""Boot the GRUB ISO and exercise the real VGA/PS2/IRQ path in QEMU."""
import os
import re
import socket
import subprocess
import sys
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
    use_disk = "--disk" in sys.argv[1:]
    disk_path = os.path.join(tmp, "disk.img")
    if use_disk:
        with open(disk_path, "wb") as disk:
            disk.write(b"foreign data")
            disk.truncate(2 * 1024 * 1024)
    log_dir = Path("build/qemu-logs")
    log_dir.mkdir(parents=True, exist_ok=True)
    qemu_log = (log_dir / ("qemu-disk.log" if use_disk else "qemu-no-disk.log")).open("wb")
    process = subprocess.Popen([
        "qemu-system-i386", "-machine", "pc", "-m", "64M", "-boot", "d",
        "-cdrom", "boreal.iso", "-display", "none",
        "-monitor", f"unix:{sock_path},server=on,wait=off",
    ] + (["-drive", f"file={disk_path},format=raw,if=ide,index=0"] if use_disk else []), stdout=qemu_log, stderr=subprocess.STDOUT)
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

        def screen_data():
            command(f'pmemsave 0xb8000 4000 "{screen_path}"')
            return Path(screen_path).read_bytes()

        def screen():
            data = screen_data()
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

        def select_snapshot_entry(name):
            # Follow the highlighted row rather than relying on allocation order.
            for _ in range(32):
                data = screen_data()
                for row in range(5, 20):
                    if data[(row * 80 + 2) * 2 + 1] >> 4 == 1:
                        label = data[(row * 80 + 9) * 2:(row * 80 + 35) * 2:2].decode("ascii", "replace").strip()
                        if label == name:
                            return
                key("down")
            raise AssertionError(f"snapshot entry not found: {name}")

        stage = "initial boot"
        wait_for(lambda: contains("boreal@tty1:/$ "))
        stage = "RAM filesystem usage"
        type_line("fsinfo")
        wait_for(lambda: contains("RAM nodes: 1 / 32 (root included)"))
        wait_for(lambda: contains("Files: 0  Directories: 1  Text bytes: 0"))
        type_line("fsinfo extra")
        wait_for(lambda: contains("Usage: fsinfo"))
        stage = "terminal dashboard"
        type_line("echo keepmarker")
        wait_for(lambda: contains_line("keepmarker"))
        # The help reference is navigable, informative and read-only.
        type_line("help")
        wait_for(lambda: contains("COMMAND REFERENCE"))
        wait_for(lambda: contains("CATEGORIES"))
        wait_for(lambda: contains("SYNTAX"))
        key("right")
        wait_for(lambda: contains("ls [directory]"))
        for _ in range(7):
            key("down")
        wait_for(lambda: contains("cp <source> <destination>"))
        wait_for(lambda: contains("cp note backup"))
        key("right")
        for _ in range(7):
            key("down")
        wait_for(lambda: contains("DESTROYS disk and snapshot data!"))
        key("ret")  # Help must never execute the selected command.
        wait_for(lambda: contains("COMMAND REFERENCE"))
        key("esc")
        wait_for(lambda: contains_line("keepmarker"))
        type_line("dashboard")
        wait_for(lambda: contains("SYSTEM DASHBOARD"))
        wait_for(lambda: contains("Command: help"))
        key("ret")
        wait_for(lambda: contains("COMMAND REFERENCE"))
        key("esc")
        wait_for(lambda: contains_line("keepmarker"))
        type_line("dashboard")
        wait_for(lambda: contains("SYSTEM DASHBOARD"))
        wait_for(lambda: contains("SYSTEM & SETTINGS"))
        wait_for(lambda: contains("RAM nodes"))
        wait_for(lambda: contains("Filesystem usage"))
        # CP437 border and highlighted selection should be present in VGA memory.
        cells = screen_data()
        assert cells[(2 * 80) * 2] == 0xC9, "dashboard border missing"
        assert cells[(5 * 80 + 2) * 2 + 1] == 0x1F, "selection color missing"
        key("down"); key("ret")
        wait_for(lambda: contains("Boreal: a 32-bit x86 hobby operating system."))
        wait_for(lambda: contains_line("keepmarker"))
        # Keep a known terminal line visible while testing screen restoration.
        type_line("clear"); type_line("echo keepmarker")
        # The monitor is an actual read-only dashboard, including a scrollable log.
        type_line("dashboard")
        wait_for(lambda: contains("SYSTEM DASHBOARD"))
        key("down"); key("down"); key("ret")
        wait_for(lambda: contains("SYSTEM MONITOR"))
        wait_for(lambda: contains("PHYSICAL MEMORY"))
        wait_for(lambda: contains("KERNEL LOG"))
        wait_for(lambda: contains("Boreal kernel started"))
        key("down"); key("r")
        wait_for(lambda: contains("Boreal kernel started"))
        key("esc")
        wait_for(lambda: contains_line("keepmarker"))
        type_line("sysmon")
        wait_for(lambda: contains("SYSTEM MONITOR"))
        key("esc"); wait_for(lambda: contains_line("keepmarker"))
        type_line("dashboard")
        wait_for(lambda: contains("SYSTEM DASHBOARD"))
        key("right"); key("ret")
        wait_for(lambda: contains("Glacier"))
        key("left"); key("right"); key("esc")
        wait_for(lambda: contains_line("keepmarker"))
        type_line("echo glacier")
        wait_for(lambda: contains_line("glacier"))
        data = screen_data()
        matching_rows = [r for r in range(25) if data[r*160:r*160+160:2].decode("ascii", "replace").rstrip() == "glacier"]
        assert matching_rows and data[matching_rows[0] * 160 + 1] == 0x0B, "theme not applied"
        type_line("color 7 0")
        stage = "VGA file manager"
        type_line("mkdir vault")
        type_line("touch vault/note")
        type_line("mkdir vault/empty")
        type_line("edit vault/note")
        wait_for(lambda: contains("Enter replacement text"))
        type_line("topmarker")
        for _ in range(18):
            type_line("a")
        type_line("lastmarker")
        type_line(".")
        wait_for(lambda: contains("Saved in memory"))
        type_line("clear")
        type_line("echo browsermarker")
        type_line("dashboard")
        wait_for(lambda: contains("SYSTEM DASHBOARD"))
        for _ in range(4):
            key("down")
        key("ret")
        wait_for(lambda: contains("FILE BROWSER"))
        wait_for(lambda: contains("vault"))
        assert screen_data()[(2 * 80) * 2] == 0xC9, "browser border missing"
        # Nonempty directories cannot be deleted even after confirmation.
        key("d"); wait_for(lambda: contains("Delete selected entry from RAM?")); key("y")
        wait_for(lambda: contains("Cannot delete current or nonempty directory."))
        key("ret")
        wait_for(lambda: contains("/vault"))
        wait_for(lambda: contains("topmarker"))
        key("ret")
        wait_for(lambda: contains("FILE VIEWER  /  READ ONLY"))
        assert "lastmarker" not in screen(), "viewer should initially show the start"
        for _ in range(3):
            key("down")
        wait_for(lambda: contains("lastmarker"))
        key("up")
        wait_for(lambda: not contains("lastmarker"))
        key("esc")
        wait_for(lambda: contains("FILE BROWSER"))
        # Edit an existing file and verify a later discarded edit is ignored.
        key("e"); wait_for(lambda: contains("TEXT EDITOR"))
        key("x"); key("ctrl-s"); wait_for(lambda: contains("Saved in RAM")); key("ctrl-q")
        wait_for(lambda: contains("FILE BROWSER")); wait_for(lambda: contains("xtopmarker"))
        key("e"); wait_for(lambda: contains("TEXT EDITOR")); key("y"); key("ctrl-q")
        wait_for(lambda: contains("Discard unsaved changes?")); key("y")
        wait_for(lambda: contains("FILE BROWSER")); wait_for(lambda: contains("xtopmarker"))
        assert "yxtopmarker" not in screen(), "discarded editor changes persisted"
        wait_for(lambda: contains("Bytes: 58"))
        # Copy a file into an empty directory, reject collisions, and ensure
        # deletion invalidates the single-use clipboard.
        key("c"); wait_for(lambda: contains("Copy selected."))
        key("down"); key("ret"); wait_for(lambda: contains("/vault/empty"))
        key("p"); wait_for(lambda: contains("Copied in RAM; use disk save."))
        wait_for(lambda: contains("xtopmarker"))
        key("c"); wait_for(lambda: contains("Copy selected."))
        key("p"); wait_for(lambda: contains("Destination exists; no changes made."))
        key("d"); wait_for(lambda: contains("Delete selected entry from RAM?")); key("y")
        wait_for(lambda: contains("Deleted in RAM; use disk save."))
        key("p"); wait_for(lambda: contains("Clipboard empty; select C copy or X move."))
        key("backspace"); wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/vault")
        # Move a file into the child and back without changing shell cwd.
        key("x"); wait_for(lambda: contains("Move selected."))
        key("down"); key("ret"); wait_for(lambda: contains("/vault/empty"))
        key("p"); wait_for(lambda: contains("Moved in RAM; use disk save."))
        key("x"); wait_for(lambda: contains("Move selected."))
        key("backspace"); wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/vault")
        key("p"); wait_for(lambda: contains("Moved in RAM; use disk save."))
        wait_for(lambda: contains("xtopmarker"))
        # Reject invalid and existing names without changing the filesystem.
        key("n"); wait_for(lambda: contains("New file:")); key("ret")
        wait_for(lambda: contains("Invalid name")); key("slash")
        wait_for(lambda: contains("No slash in a name")); key("esc")
        wait_for(lambda: contains("Cancelled."))
        key("n"); wait_for(lambda: contains("New file:")); type_line("note")
        wait_for(lambda: contains("Name already exists; no changes made."))
        key("n"); wait_for(lambda: contains("New file:")); type_line("ghost")
        wait_for(lambda: contains("TEXT EDITOR")); key("ctrl-q")
        wait_for(lambda: contains("No file created."))
        # Create, rename, cancel deletion, and delete a new file.
        key("n"); wait_for(lambda: contains("New file:")); type_line("draft")
        wait_for(lambda: contains("TEXT EDITOR"))
        for char in "fresh": key(char)
        key("ctrl-s"); wait_for(lambda: contains("Saved in RAM")); key("ctrl-q")
        wait_for(lambda: contains("File saved in RAM; use disk save."))
        wait_for(lambda: contains("fresh"))
        key("r"); wait_for(lambda: contains("Rename to:")); type_line("note")
        wait_for(lambda: contains("Cannot rename; destination may already exist."))
        key("r"); wait_for(lambda: contains("Rename to:")); type_line("draft two")
        wait_for(lambda: contains("Renamed in RAM; use disk save."))
        wait_for(lambda: contains("draft two"))
        key("d"); wait_for(lambda: contains("Delete selected entry from RAM?")); key("n")
        wait_for(lambda: contains("Delete cancelled.")); wait_for(lambda: contains("draft two"))
        # Create and delete a directory, then delete the renamed file.
        key("m"); wait_for(lambda: contains("New directory:")); type_line("staging")
        wait_for(lambda: contains("Directory created in RAM; use disk save."))
        key("d"); wait_for(lambda: contains("Delete selected entry from RAM?")); key("y")
        wait_for(lambda: contains("Deleted in RAM; use disk save."))
        key("d"); wait_for(lambda: contains("Delete selected entry from RAM?")); key("y")
        wait_for(lambda: contains("Deleted in RAM; use disk save."))
        wait_for(lambda: not contains("draft two"))
        key("up")
        key("down"); key("ret")
        wait_for(lambda: contains("(empty directory)"))
        key("backspace")
        wait_for(lambda: contains("topmarker"))
        key("esc")
        wait_for(lambda: contains_line("browsermarker"))
        # Browser navigation must not alter the shell cwd or the file's data.
        type_line("pwd")
        wait_for(lambda: contains_line("/"))
        type_line("cd vault")
        type_line("files")
        wait_for(lambda: contains("FILE BROWSER"))
        wait_for(lambda: "/vault" in screen().splitlines()[3])
        key("backspace")
        wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/")
        key("esc")
        type_line("pwd")
        wait_for(lambda: contains_line("/vault"))
        type_line("cat note")
        wait_for(lambda: contains_line("lastmarker"))
        type_line("cat ghost")
        wait_for(lambda: contains("File not found."))
        type_line("cat draft two")
        wait_for(lambda: screen().count("File not found.") >= 2)
        type_line("cd /")
        type_line("rm vault/note")
        type_line("rm vault/empty")
        type_line("rm vault")
        stage = "memory self-test"
        type_line("selftest")
        wait_for(lambda: contains("Memory self-test passed."))
        stage = "user mode and system calls"
        type_line("clear")
        type_line("mem")
        baseline = re.search(r"Free / managed physical memory: (\d+)", wait_for(lambda: contains("Free / managed physical memory"))).group(1)
        type_line("run hello")
        wait_for(lambda: contains_line("Hello from ring 3!"))
        wait_for(lambda: contains("User program exited with status 0"))
        type_line("run badptr")
        wait_for(lambda: contains_line("Invalid pointer rejected."))
        type_line("run segments")
        wait_for(lambda: contains_line("Null segment handled."))
        type_line("run boundary")
        wait_for(lambda: contains_line("Boundary checks passed."))
        type_line("write note hello")
        type_line("clear")
        type_line("run file")
        wait_for(lambda: contains_line("hello"))
        wait_for(lambda: contains("User program exited with status 0"))
        type_line("clear")
        type_line("run fault")
        wait_for(lambda: contains("User fault 0x0000000E error 0x00000005"))
        type_line("clear")
        type_line("run wcode")
        wait_for(lambda: contains("User fault 0x0000000E error 0x00000007"))
        type_line("run io")
        wait_for(lambda: contains("User fault 0x0000000D"))
        type_line("run spin")
        wait_for(lambda: contains("User program timed out."))
        if not use_disk:
            stage = "preemptive multitasking"
            type_line("clear")
            type_line("parallel hello hello")
            wait_for(lambda: screen().count("Hello from ring 3!") >= 2)
            wait_for(lambda: screen().count("User program exited with status 0") >= 2)
            type_line("clear")
            type_line("parallel fault hello")
            wait_for(lambda: contains("User fault 0x0000000E error 0x00000005"))
            wait_for(lambda: contains_line("Hello from ring 3!"))
            type_line("clear")
            type_line("parallel fpu hello")
            wait_for(lambda: contains("User fault 0x00000007"))
            wait_for(lambda: contains_line("Hello from ring 3!"))
            type_line("clear")
            type_line("parallel spin segmentswait")
            wait_for(lambda: contains("Preempted segments and registers preserved."))
            current = screen()
            assert "User program timed out." not in current, "second task did not preempt the spinner"
            wait_for(lambda: contains("User program timed out."))
            type_line("clear")
            type_line("parallel hello invalid")
            wait_for(lambda: contains("Usage: parallel <builtin-or-ELF> <builtin-or-ELF>"))
        type_line("write prog 31c031dbcd80")
        type_line("clear")
        type_line("runhex prog")
        wait_for(lambda: contains("User program exited with status 0"))
        type_line("write bad b")
        type_line("runhex bad")
        wait_for(lambda: contains("Executable must contain complete hex bytes."))
        type_line("runelf prog")
        wait_for(lambda: contains("Unsupported or invalid ELF32 executable."))
        if not use_disk:
            stage = "ELF loader"
            type_line("example")
            wait_for(lambda: contains("Created hello.elf in RAM"))
            type_line("example")
            wait_for(lambda: contains("hello.elf already exists; not overwritten."))
            type_line("clear")
            type_line("runelf hello.elf")
            wait_for(lambda: contains_line("Elf test!"))
            wait_for(lambda: contains("User program exited with status 0"))
            type_line("clear")
            type_line("parallel spin hello.elf")
            wait_for(lambda: contains_line("Elf test!"))
            assert "User program timed out." not in screen(), "ELF did not preempt the spinner"
            wait_for(lambda: contains("User program timed out."))
        type_line("clear")
        type_line("mem")
        after = re.search(r"Free / managed physical memory: (\d+)", wait_for(lambda: contains("Free / managed physical memory"))).group(1)
        assert after == baseline, f"user programs leaked frames: {baseline} -> {after}"
        stage = "disk detection"
        original_disk = Path(disk_path).read_bytes() if use_disk else None
        type_line("disk status")
        if use_disk:
            wait_for(lambda: contains("Disk is not formatted for Boreal"))
            type_line("disk save")
            wait_for(lambda: screen().count("Disk is not formatted for Boreal") >= 2)
            type_line("disk verify")
            wait_for(lambda: screen().count("Disk is not formatted for Boreal") >= 3)
            type_line("disk compare")
            wait_for(lambda: screen().count("Disk is not formatted for Boreal") >= 4)
            assert Path(disk_path).read_bytes() == original_disk, "unformatted disk was modified"
        else:
            wait_for(lambda: contains("No supported primary IDE disk"))
            type_line("disk verify")
            wait_for(lambda: screen().count("No supported primary IDE disk") >= 2)
            type_line("disk load")
            wait_for(lambda: contains("Unsaved RAM changes:"))
            type_line("disk load discard")
            wait_for(lambda: screen().count("No supported primary IDE disk") >= 3)
            type_line("disk compare")
            wait_for(lambda: screen().count("No supported primary IDE disk") >= 4)
        stage = "storage dashboard without a formatted disk"
        type_line("dashboard")
        wait_for(lambda: contains("Storage manager"))
        key("up"); key("ret")  # Wrap from the first action to Storage manager.
        wait_for(lambda: contains("STORAGE MANAGER"))
        if use_disk:
            wait_for(lambda: contains("Disk is not formatted for Boreal."))
        else:
            wait_for(lambda: contains("No supported primary IDE disk."))
        key("c")
        wait_for(lambda: contains("Not checked"))
        key("p"); wait_for(lambda: contains("Preview which slot?")); key("0")
        if use_disk:
            wait_for(lambda: "Disk is not formatted" in screen().splitlines()[23])
        else:
            wait_for(lambda: "No supported primary IDE disk" in screen().splitlines()[23])
        key("s"); wait_for(lambda: contains("Save RAM to disk?")); key("n")
        wait_for(lambda: contains("Save cancelled; nothing was written."))
        key("esc")
        if use_disk:
            assert Path(disk_path).read_bytes() == original_disk, "storage dashboard modified unformatted disk"
        stage = "filesystem"
        type_line("mkdir docs")
        type_line("cd docs")
        type_line("pwd")
        wait_for(lambda: contains("/docs"))
        type_line("write note hello")
        type_line("cat note")
        wait_for(lambda: contains_line("hello"))
        stage = "copy and move"
        type_line("mkdir work")
        type_line("cp note work/copied")
        type_line("mv work archive")
        type_line("clear")
        type_line("cat archive/copied")
        wait_for(lambda: contains_line("hello"))
        type_line("cp note archive/copied")
        wait_for(lambda: contains("Cannot copy/move:"))
        type_line("mv archive archive/child")
        wait_for(lambda: screen().count("Cannot copy/move:") >= 2)
        type_line("cp note")
        wait_for(lambda: contains("Usage: cp <source> <destination>"))
        type_line("mv archive target extra")
        wait_for(lambda: contains("Usage: mv <source> <destination>"))
        type_line("cat archive/copied")
        wait_for(lambda: screen().count("hello") >= 2)
        stage = "browser-created file"
        type_line("files")
        wait_for(lambda: contains("FILE BROWSER"))
        key("n"); wait_for(lambda: contains("New file:")); type_line("guinote")
        wait_for(lambda: contains("TEXT EDITOR"))
        for char in "guicontent": key(char)
        key("ctrl-s"); wait_for(lambda: contains("Saved in RAM")); key("ctrl-q")
        wait_for(lambda: contains("File saved in RAM; use disk save."))
        key("c"); wait_for(lambda: contains("Copy selected."))
        key("up"); key("ret"); wait_for(lambda: contains("/docs/archive"))
        key("p"); wait_for(lambda: contains("Copied in RAM; use disk save."))
        key("esc")
        type_line("cat guinote"); wait_for(lambda: contains_line("guicontent"))
        type_line("cat archive/guinote")
        wait_for(lambda: screen().count("guicontent") >= 2)
        stage = "editor"
        type_line("edit note")
        wait_for(lambda: contains("Enter replacement text"))
        type_line("updated")
        type_line(".")
        wait_for(lambda: contains("Saved in memory"))
        type_line("cat note")
        wait_for(lambda: contains_line("updated"))
        stage = "VGA text editor"
        type_line("clear")
        type_line("echo editormarker")
        type_line("vedit note")
        wait_for(lambda: contains("TEXT EDITOR"))
        assert screen_data()[(2 * 80) * 2] == 0xC9, "editor border missing"
        wait_for(lambda: contains("updated"))
        for _ in range(7):
            key("right")
        key("x")
        wait_for(lambda: contains("MODIFIED"))
        key("ctrl-s")
        wait_for(lambda: contains("Saved in RAM"))
        key("ctrl-q")
        wait_for(lambda: contains_line("editormarker"))
        type_line("cat note")
        wait_for(lambda: contains_line("updatedx"))
        # A cancelled new document must never create a file.
        type_line("vedit scratch")
        wait_for(lambda: contains("TEXT EDITOR"))
        key("a"); key("ctrl-q")
        wait_for(lambda: contains("Discard unsaved changes?"))
        key("n")
        wait_for(lambda: contains("Editing resumed."))
        key("ctrl-q"); key("y")
        type_line("cat scratch")
        wait_for(lambda: contains("File not found."))
        # Insert, navigate between lines, delete and create a new file.
        type_line("vedit screen")
        wait_for(lambda: contains("TEXT EDITOR"))
        key("a"); key("b"); key("ret"); key("c"); key("d")
        key("up"); key("left"); key("x"); key("delete")
        key("ctrl-s")
        wait_for(lambda: contains("Saved in RAM"))
        key("ctrl-q")
        type_line("cat screen")
        wait_for(lambda: contains_line("ax"))
        wait_for(lambda: contains_line("cd"))
        type_line("rm screen")
        # Save errors leave the working copy open and discard still asks.
        type_line("vedit /missing/file")
        wait_for(lambda: contains("TEXT EDITOR"))
        key("a"); key("ctrl-s")
        wait_for(lambda: contains("Save failed:"))
        key("ctrl-q")
        wait_for(lambda: contains("Discard unsaved changes?"))
        key("y")
        stage = "history and completion"
        type_line("clear")
        key("u"); key("p"); key("t"); key("tab"); key("ret")
        wait_for(lambda: contains("boreal@tty1:/docs$ uptime"))
        wait_for(lambda: contains(" seconds"))
        key("up"); key("ret")
        wait_for(lambda: screen().count("boreal@tty1:/docs$ uptime") >= 2)
        stage = "unsaved shutdown protection"
        type_line("reboot unexpected")
        wait_for(lambda: contains("Usage: reboot [discard]"))
        type_line("halt unexpected")
        wait_for(lambda: contains("Usage: halt [discard]"))
        type_line("reboot")
        wait_for(lambda: contains("Use disk save or reboot discard."))
        type_line("halt")
        wait_for(lambda: contains("Use disk save or halt discard."))
        type_line("cat note")
        wait_for(lambda: contains_line("updatedx"))
        stage = "memory command"
        type_line("mem")
        wait_for(lambda: contains("Free / managed physical memory"))
        if use_disk:
            stage = "format and save"
            type_line("disk format erase")
            wait_for(lambda: contains("Disk formatted; previous contents destroyed."))
            type_line("disk acknowledge risk")
            wait_for(lambda: contains("No write risk is pending in this session."))
            type_line("disk verify")
            wait_for(lambda: contains("Slot 0: invalid or empty"))
            wait_for(lambda: contains("Slot 1: invalid or empty"))
            wait_for(lambda: contains("No valid snapshot found."))
            type_line("disk compare")
            wait_for(lambda: contains("No valid saved snapshot found."))
            type_line("disk load 1 discard")
            wait_for(lambda: contains("Selected slot invalid or empty."))
            type_line("disk save")
            wait_for(lambda: contains("RAM filesystem saved to disk."))
            type_line("write revision second")
            type_line("disk save")
            wait_for(lambda: screen().count("RAM filesystem saved to disk.") >= 2)
            type_line("clear")
            type_line("disk verify")
            wait_for(lambda: contains("Slot 0: valid, generation 1"))
            wait_for(lambda: contains("Slot 1: valid, generation 2"))
            wait_for(lambda: contains("Newest valid slot: 1"))
            disk_after_save = Path(disk_path).read_bytes()
            type_line("disk compare")
            wait_for(lambda: contains("RAM files match the newest snapshot."))
            assert Path(disk_path).read_bytes() == disk_after_save, "compare modified disk"
            type_line("dashboard")
            wait_for(lambda: contains("Verify snapshots"))
            for _ in range(7):
                key("down")
            key("ret")
            wait_for(lambda: screen().count("Newest valid slot: 1") >= 2)
            assert Path(disk_path).read_bytes() == disk_after_save, "dashboard verify modified disk"
            type_line("dashboard")
            wait_for(lambda: contains("SYSTEM DASHBOARD"))
            for _ in range(12):
                key("down")
            wait_for(lambda: contains("Compare snapshot"))
            key("ret")
            wait_for(lambda: screen().count("RAM files match the newest snapshot.") >= 2)
            assert Path(disk_path).read_bytes() == disk_after_save, "dashboard compare modified disk"
            type_line("clear")
            type_line("disk status")
            wait_for(lambda: contains("RAM filesystem: no changes since boot or last save/load."))
            type_line("write note ramchange")
            type_line("storage")
            wait_for(lambda: contains("STORAGE MANAGER"))
            key("p"); wait_for(lambda: contains("Preview which slot?")); key("0")
            wait_for(lambda: contains("SNAPSHOT BROWSER"))
            wait_for(lambda: contains("READ ONLY"))
            key("d"); wait_for(lambda: contains("SNAPSHOT CHANGES"))
            wait_for(lambda: contains("/docs/note")); wait_for(lambda: contains("/docs/revision"))
            wait_for(lambda: contains("EDIT")); wait_for(lambda: contains("RAM only:"))
            key("c"); wait_for(lambda: contains("FILE COMPARISON"))
            wait_for(lambda: contains("updatedx")); wait_for(lambda: contains("ramchange"))
            key("esc"); wait_for(lambda: contains("SNAPSHOT CHANGES"))
            key("esc"); wait_for(lambda: contains("SNAPSHOT BROWSER"))
            assert Path(disk_path).read_bytes() == disk_after_save, "change overview modified disk"
            select_snapshot_entry("docs"); key("ret")
            wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/docs")
            select_snapshot_entry("note")
            wait_for(lambda: contains("updatedx"))
            assert "ramchange" not in screen(), "preview showed live RAM instead of snapshot"
            key("c"); wait_for(lambda: contains("FILE COMPARISON"))
            wait_for(lambda: contains("/docs/note"))
            wait_for(lambda: contains("updatedx")); wait_for(lambda: contains("ramchange"))
            wait_for(lambda: contains("First difference byte: 0"))
            assert Path(disk_path).read_bytes() == disk_after_save, "file comparison modified disk"
            key("esc"); wait_for(lambda: contains("SNAPSHOT BROWSER"))
            key("ret"); wait_for(lambda: contains("SNAPSHOT FILE"))
            wait_for(lambda: contains("updatedx")); key("esc")
            wait_for(lambda: contains("SNAPSHOT BROWSER"))
            # Existing RAM file must not be overwritten, even with dirty RAM.
            key("r"); wait_for(lambda: contains("RESTORE FILE TO RAM")); key("ret")
            wait_for(lambda: contains("Name already exists in RAM"))
            for _ in range(4): key("backspace")
            type_line("savednote"); wait_for(lambda: contains("Y Restore to RAM")); key("n")
            wait_for(lambda: contains("Restore cancelled; RAM files unchanged."))
            key("r"); wait_for(lambda: contains("RESTORE FILE TO RAM"))
            for _ in range(4): key("backspace")
            type_line("savednote"); wait_for(lambda: contains("Y Restore to RAM")); key("y")
            wait_for(lambda: contains("Restored to RAM; use disk save to persist."))
            key("esc")
            wait_for(lambda: contains("Restored file to RAM; use disk save to persist."))
            key("p"); wait_for(lambda: contains("Preview which slot?")); key("1")
            wait_for(lambda: contains("SNAPSHOT BROWSER"))
            select_snapshot_entry("docs"); key("ret")
            wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/docs")
            wait_for(lambda: contains("revision"))
            key("esc"); wait_for(lambda: contains("STORAGE MANAGER"))
            assert Path(disk_path).read_bytes() == disk_after_save, "snapshot preview modified disk"
            key("l"); wait_for(lambda: contains("Unsaved RAM: save before loading"))
            key("0"); wait_for(lambda: contains("Unsaved RAM: save before loading"))
            assert Path(disk_path).read_bytes() == disk_after_save, "refused load modified disk"
            key("esc")
            type_line("disk compare")
            wait_for(lambda: contains("RAM files differ from the newest snapshot."))
            type_line("disk verify")
            wait_for(lambda: contains("Newest valid slot: 1"))
            assert Path(disk_path).read_bytes() == disk_after_save, "verify modified disk"
            type_line("disk load")
            wait_for(lambda: contains("Unsaved RAM changes:"))
            type_line("cat note")
            wait_for(lambda: contains_line("ramchange"))
            type_line("clear")
            type_line("cat savednote")
            wait_for(lambda: contains_line("updatedx"))
            type_line("dashboard")
            wait_for(lambda: contains("SYSTEM DASHBOARD"))
            wait_for(lambda: contains("Unsaved changes"))
            key("esc")
            type_line("clear")
            type_line("disk load 0")
            wait_for(lambda: contains("Unsaved RAM changes:"))
            type_line("disk load 0 discard")
            wait_for(lambda: contains("Disk snapshot loaded; RAM filesystem replaced."))
            type_line("clear")
            type_line("disk compare")
            wait_for(lambda: contains("RAM files differ from the newest snapshot."))
            type_line("cat /docs/revision")
            wait_for(lambda: contains("File not found."))
            type_line("cat /docs/note")
            wait_for(lambda: contains_line("updatedx"))
            type_line("disk load 1")
            wait_for(lambda: contains("Disk snapshot loaded; RAM filesystem replaced."))
            type_line("cat /docs/revision")
            wait_for(lambda: contains_line("second"))
            type_line("cat /docs/archive/copied")
            wait_for(lambda: contains_line("hello"))
            assert Path(disk_path).read_bytes() == disk_after_save, "slot recovery modified disk"
            type_line("write /docs/note another")
            type_line("clear")
            type_line("disk load discard")
            wait_for(lambda: contains("Disk snapshot loaded; RAM filesystem replaced."))
            type_line("cat /docs/note")
            wait_for(lambda: contains_line("updatedx"))
            type_line("disk status")
            wait_for(lambda: contains("RAM filesystem: no changes since boot or last save/load."))
            stage = "storage dashboard save and load"
            type_line("storage")
            wait_for(lambda: contains("STORAGE MANAGER"))
            wait_for(lambda: contains("VALID  Gen 2"))
            key("c"); wait_for(lambda: contains("RAM matches the newest snapshot."))
            key("s"); wait_for(lambda: contains("Save RAM to disk?")); key("n")
            wait_for(lambda: contains("Save cancelled; nothing was written."))
            assert Path(disk_path).read_bytes() == disk_after_save, "cancelled save modified disk"
            key("l"); wait_for(lambda: contains("Load available?")); key("y")
            wait_for(lambda: contains("Loaded slot 1 gen 2: RAM files replaced."))
            assert Path(disk_path).read_bytes() == disk_after_save, "latest load modified disk"
            key("1"); wait_for(lambda: contains("Load slot 1?")); key("y")
            wait_for(lambda: contains("Snapshot loaded; RAM files replaced."))
            # Recover a single file into /, save it, then verify it after reset.
            key("p"); wait_for(lambda: contains("Preview which slot?")); key("1")
            wait_for(lambda: contains("SNAPSHOT BROWSER"))
            key("d"); wait_for(lambda: contains("No differences found."))
            key("esc"); wait_for(lambda: contains("SNAPSHOT BROWSER"))
            select_snapshot_entry("docs"); key("ret")
            wait_for(lambda: screen().splitlines()[3][3:35].strip() == "/docs")
            select_snapshot_entry("note"); key("c")
            wait_for(lambda: contains("FILE COMPARISON"))
            wait_for(lambda: contains("Contents identical"))
            assert Path(disk_path).read_bytes() == disk_after_save, "file comparison modified disk"
            key("esc"); wait_for(lambda: contains("SNAPSHOT BROWSER")); key("r")
            wait_for(lambda: contains("RESTORE FILE TO RAM"))
            for _ in range(4): key("backspace")
            type_line("recovered"); wait_for(lambda: contains("Y Restore to RAM")); key("y")
            wait_for(lambda: contains("Restored to RAM; use disk save to persist."))
            key("esc"); wait_for(lambda: contains("Restored file to RAM; use disk save to persist."))
            key("s"); wait_for(lambda: contains("Save RAM to disk?")); key("y")
            wait_for(lambda: contains("Saved RAM to disk."))
            assert Path(disk_path).read_bytes() != disk_after_save, "confirmed save did not update disk"
            key("esc")
            type_line("cat /docs/revision")
            wait_for(lambda: contains_line("second"))
            # Exercise repeated format/write/flush/read cycles on this disposable
            # QEMU disk. A previous run hit an intermittent format I/O error.
            stage = "repeated disk format and save"
            for _ in range(3):
                type_line("clear")
                type_line("disk format erase")
                wait_for(lambda: contains("Disk formatted; previous contents destroyed."))
                type_line("disk save")
                wait_for(lambda: contains("RAM filesystem saved to disk."))
                type_line("disk compare")
                wait_for(lambda: contains("RAM files match the newest snapshot."))
        stage = "reset and volatility"
        command("system_reset")
        wait_for(lambda: contains("RAM files are lost unless saved with disk save."))
        type_line("cat /docs/note")
        wait_for(lambda: contains("File not found."))
        if use_disk:
            stage = "restore after reset"
            type_line("disk load")
            wait_for(lambda: contains("Disk snapshot loaded; RAM filesystem replaced."))
            wait_for(lambda: contains("Loaded slot "))
            type_line("cat /recovered")
            wait_for(lambda: contains_line("updatedx"))
            type_line("cat /docs/note")
            wait_for(lambda: contains_line("updatedx"))
            type_line("cat /docs/revision")
            wait_for(lambda: contains_line("second"))
            type_line("cat /docs/archive/copied")
            wait_for(lambda: contains_line("hello"))
            type_line("cat /docs/guinote")
            wait_for(lambda: contains_line("guicontent"))
            type_line("cat /docs/archive/guinote")
            wait_for(lambda: screen().count("guicontent") >= 2)
        stage = "explicit shutdown and restart"
        type_line("write /volatile temp")
        type_line("clear")
        type_line("halt discard")
        wait_for(lambda: contains("System halted."))
        command("system_reset")
        wait_for(lambda: contains("RAM files are lost unless saved with disk save."))
        type_line("cat /volatile")
        wait_for(lambda: contains("File not found."))
        type_line("write /volatile temp")
        type_line("clear")
        type_line("reboot discard")
        wait_for(lambda: contains("RAM files are lost unless saved with disk save."))
        type_line("cat /volatile")
        wait_for(lambda: contains("File not found."))
        type_line("clear")
        type_line("reboot")
        wait_for(lambda: contains("RAM files are lost unless saved with disk save."))
        print("QEMU GRUB boot, paging, shell and " + ("persistent disk" if use_disk else "no-disk mode") + ": PASS")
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
        qemu_log.close()
