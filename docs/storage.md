# Storage and persistence


Files live in RAM by default. To keep them, attach a **new, empty, dedicated
virtual disk** as the **primary master** on a legacy IDE controller. The CD/ISO
must use another IDE position. AHCI, SATA, NVMe, USB disks, and real hardware
are not supported. A 16 MiB virtual disk is sufficient; Boreal currently uses
only the first 137 sectors. In VirtualBox, add an IDE controller in the VM's
Storage settings, attach the new virtual disk at IDE primary master, and place
the ISO at IDE secondary master. Leave EFI disabled.

**Never attach a host physical disk or any disk containing data you need.**
`disk format erase` overwrites sector 0 and snapshot headers on the primary
IDE master, destroying its partition/boot metadata and Boreal snapshots.
There is no undo and no protection from choosing the wrong disk. Formatting
invalidates the snapshot headers; it is not secure erasure of the old payloads.

```text
disk status             # inspect disk and RAM change status; never writes
disk verify             # read-only validation of both snapshot slots
disk compare            # compare RAM files with newest valid snapshot
disk acknowledge risk   # after a failed write: allow a future save (see below)
disk load 0             # explicitly load valid slot 0 into RAM
disk format erase       # DESTRUCTIVE: initialize the dedicated virtual disk
mkdir notes
write notes/hello hello
disk save               # explicitly save the entire RAM filesystem
```

After a restart the filesystem begins empty; run `disk load` to replace the RAM
filesystem with the latest available valid saved snapshot. The shell reports
the slot and generation actually loaded and warns if a read error or fallback
means the newest snapshot was not confirmed. The storage manager reports the
same information for **L**. During selection, candidates are revalidated and
must retain their generation and payload checksum before import. If the
preferred candidate changes or cannot be read, an already validated alternate
may be used with a warning. If no candidate passes revalidation, RAM remains
unchanged even when `discard` was specified. Checksums detect accidental
corruption; they are not cryptographic protection against malicious changes.
Boreal tracks RAM filesystem
changes and refuses `disk load` when they are unsaved. Use `disk save` first,
or explicitly run `disk load discard` to replace and lose those changes.
`disk status` and the dashboard show the change flag. The flag is conservative:
undoing a change does not clear it, and formatting marks RAM unsaved even if
formatting fails. It clears only after a successful save or load (and starts
clear at boot). A clear flag does **not** prove a disk backup exists, especially
just after boot. `reboot` and `halt` also refuse while RAM changes are unsaved;
use `disk save` first or explicitly run `reboot discard` / `halt discard` to
lose them. A VM reset, power loss, or host shutdown bypasses these protections.
Unformatted disks are never written by `disk save`.

### After a failed write

If a save or format begins writing and then fails, the device may have changed
some or all of the disk even when it reported an error. In particular, a failed
final save write or flush can leave a valid **new** snapshot. An immediate retry
could then replace the other snapshot. Boreal marks RAM unsaved and blocks
further saves in this session, including after a successful verify or load.
`disk status` and the storage manager show the warning. Failures before any
write attempt do not set this guard.

1. Run `disk verify` or open `storage` and press **R**. Inspect both slots,
   including their generations; **P** previews one slot without loading it.
   Recover any important data elsewhere before accepting further risk. Verification
   can read successfully even when the device is unreliable; it is not repair.
2. To intentionally allow future saves, run `disk acknowledge risk` or press
   **A**, review the displayed slots and confirm **Y** in the storage manager.
   A fresh verification must succeed with no read error or ambiguous order.
   Acknowledgement writes nothing, does not change RAM or its unsaved flag, and
   does not itself save. A later save may replace a slot and lose its contents.
3. If the disk is unformatted or cannot be verified, acknowledgement cannot
   unblock saving. `disk format erase` is an explicit destructive alternative:
   it can destroy all snapshots and disk metadata. A format that passes all
   write, flush and readback checks clears the guard; one that starts writing
   and then fails sets or retains it.

The guard exists **only in RAM for this boot session**. A restart, reset, power
loss or device replacement loses it; inspect the disk again before saving.
`reboot` and `halt` refuse while the warning is pending unless explicitly given
`discard`, but a VM reset or host shutdown bypasses this. Neither acknowledgement
nor successful formatting guarantees durability, and device errors or changes
may occur after verification.

For a path-by-path view before loading anything, open `storage`, press **P**
and choose a validated slot, then press **D** in the snapshot browser. This
read-only overview compares the entire saved tree to RAM. See the [shell and
VGA guide](shell.md) for the labels and controls. It is not a backup.

The disk format has two checksummed snapshot slots so an interrupted save can
leave the previous valid snapshot available. On save, Boreal reads back the
invalidated slot header, byte-checks the flushed payload before committing it,
and validates the published snapshot again before clearing the unsaved flag.
A failed verification reports an I/O error and leaves RAM marked unsaved; the
disk may still contain a valid new snapshot if the failure occurred after the
commit. The session guard described above prevents silent immediate retries.
Read-back depends on the device reporting data and flushes honestly and
does not guarantee survival of power loss or hardware failure. `disk verify` reads and validates
both slots without loading, changing RAM files, or writing to disk. It reports
valid generations, invalid or empty slots, and read errors; if a slot cannot be
read, the newest slot cannot be determined. This check is not a backup and does
not repair data or guarantee future disk reliability. If both slots validate
but have equal generations or generations exactly 2^31 apart, their order is
ambiguous. `disk verify` reports this; `disk compare`, `disk save`, and automatic
`disk load` refuse to choose a slot and do not change RAM or disk. Inspect each
slot with **P** in the storage manager, recover individual files, or deliberately
use `disk load 0` / `disk load 1` (subject to the usual unsaved-RAM guard).
Selecting or loading a slot does not resolve the ambiguity or enable saving.
Preserve anything important elsewhere before considering destructive reformatting
of the dedicated disk. Normal wraparound is supported, but sequence arithmetic
assumes the actual generation age gap is less than 2^31; arbitrary corruption
or a device that lies can defeat that assumption. `disk compare` validates
both slots, then compares the newest valid snapshot's directory tree, names and
file contents with RAM. It does not write, load, or change the RAM change flag;
node allocation order and the current directory do not affect the comparison.
The command fails if either slot cannot be read, if there is no valid snapshot,
or if the selected snapshot becomes invalid or its generation changes during the check. A match is not a backup
or a guarantee of future reliability. The dashboard also provides this read-only
action. To recover a specific version, inspect `disk verify` and run `disk load 0` or `disk load 1`; these
validate that exact slot and never fall back to the other one. If RAM has
unsaved changes, save first or explicitly use `disk load 0 discard` (or
`disk load 1 discard`). Loading never writes to disk. After loading an older
slot, a normal `disk load` or restart followed by `disk load` still selects
the newest valid slot; explicitly `disk save` the recovered contents if you
want them to become the newest snapshot. Only two slots are retained and later
saves overwrite the older slot. Snapshot recovery is
experimental and best-effort, not a guarantee against power loss or faulty
storage. Back up anything important outside Boreal.

### Device behavior and durability limits

This experimental implementation expects a dedicated, sufficiently large
legacy primary IDE master with LBA28, 512-byte logical sectors, working PIO
reads/writes and ATA cache-flush commands. QEMU's legacy IDE virtual disk is
exercised by CI; the documented VirtualBox configuration is a target setup,
not a claim that every VirtualBox version, controller or storage backend has
been verified. Do not attach a host physical disk or valuable disk image.

For formatting, Boreal writes, flushes and reads back an invalid disk signature,
then invalidates and reads back both snapshot headers before publishing the new
signature. It flushes and verifies that signature and checks the headers again.
A mismatch or read error returns an I/O error and retains the session write
warning; the operation may nevertheless have destroyed data. These checks catch
some lost or corrupted writes only when subsequent reads expose them. They
cannot detect a device that returns stale or misleading data consistently.

The snapshot protocol relies on the virtual device honoring command ordering,
flush completion and consistent read-after-write behavior. Even a successful
flush and readback do **not** establish persistence through a host crash, power
failure, hypervisor cache failure, disk replacement or malicious device behavior.
The two slots and checksums are best-effort recovery aids, not a transaction or
backup guarantee. The in-session write warning does not survive restart.

The IDE driver polls with a five-second PIT-based timeout per operation, plus
a finite fallback if timer interrupts stop. When an ATA polling failure is
available, disk errors show the operation, timeout or status failure, and the
last status byte to aid diagnosis. A timeout does not prove which layer failed,
and these checks do not make experimental persistence reliable.

`fsinfo` and the dashboard's RAM node count report in-memory usage, not free
space on the virtual disk. The file manager shows each selected file's length.

The filesystem is bounded to 32 nodes including root, 31 characters per name,
and 1023 bytes per file. Its on-disk format is Boreal-specific, not FAT or ext,
and is not directly readable by Windows.
