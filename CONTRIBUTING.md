# Contributing

Thanks for helping improve Boreal. Read the [code of conduct](CODE_OF_CONDUCT.md)
and [security policy](SECURITY.md) before participating. Contributions are
submitted under the project's [Apache 2.0 license](LICENSE); only submit work
you have the right to contribute.

## Setup

Use the packages and three-command quickstart in the [README](README.md#quickstart),
or open the repository in the provided devcontainer. Windows users can use
VirtualBox with CI or release ISOs; WSL is not required. Kernel code is
freestanding C and NASM: use only `<stdint.h>` and `<stddef.h>` from C standard
headers, with no libc. Keep the VGA text-mode, boxed, keyboard-driven style.

## Branches and pull requests

Create a descriptive feature or fix branch (for example `feature/storage-view`
or `fix/ata-timeout`) and submit a focused PR to `main`. Explain the problem,
changes, limitations, and tests; include VGA screenshots for interface work if
available. Link related issues, retain data-safety warnings, and do not commit
build outputs, ISO files, private disks, or secrets. The repository's session
or hosting tooling may impose a different branch name; follow that when present.

## Local gate

After installing dependencies, run these exact commands before requesting review:

```sh
make -j"$(nproc)" iso
make test
make run
python3 tests/qemu_smoke.py
python3 tests/qemu_smoke.py --disk
python3 tests/qemu_ambiguous.py
make test-sanitize
```

`make run` is interactive: boot, check the change, then close QEMU. The smoke
scripts use temporary virtual disks and do not require a host disk. For broader
coverage run `make test-coverage` (requires gcovr). `make fuzz-smoke` runs
bounded filesystem, disk and ELF parser fuzzing (requires Clang and compiler-rt);
the generated corpora and any crash cases are local under `build/fuzz/`.
`make format` and `make lint` currently cover only `tests/fuzz/*.c`; the existing
kernel and other tests are not yet formatted or lint-gated. They require
clang-format and cppcheck. The QEMU scripts save emulator
logs under `build/qemu-logs/`; CI uploads those logs on failure. An ISO built
before a failed build can be stale. Never test destructive disk commands on a
host physical disk or a disk with data you need.

For source-level debugging, see [Build, test, and debug](README.md#build-test-and-debug).
