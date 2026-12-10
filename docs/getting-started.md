# Getting started with Scratch-OS

Run the host commands in this guide from the repository root, where `Makefile`
and `ASSIGNMENT.md` are. This project implements the big version of the
assignment. It packs ARM ELF files into an IMG1 image, loads them into RAM in
QEMU, and uses the memory protection unit (MPU) to enforce W^X.

## Install the tools

You need Make, Python 3, ARM bare-metal GCC with binutils, and `qemu-system-arm`.
On Ubuntu, install them with these commands.

```sh
sudo apt-get update
sudo apt-get install make python3 gcc-arm-none-eabi binutils-arm-none-eabi qemu-system-arm
```

Install `gdb-multiarch` if you want to follow the debugger example below. The
packer and test runner use Python's standard library.

## Build and run a program

```sh
make image
make run
```

`make image` builds `build/scratch-os.axf` and packs the separately linked
programs into `build/fs.img`. `make run` builds or updates both files as needed,
then starts the Cortex-M3 board `mps2-an385` and places the image at flash
address `0x00200000`.

At the `scratch>` prompt, enter each command on its own line. The shell reads
at most 31 characters per line and keeps spaces as typed.

```text
help
ls
run test
run test
run missing
run
```

With the checked-in programs, `ls` lists `test`. The first run prints this
transcript after the command.

```text
loader: test slot=0 base=0x20002000 id=4
hello from a loaded program
program test exited
scratch>
```

The second run gets ID `8` in the same slot. A new ID keeps an old wait request
from matching a new program. `run missing` prints `error: program not found`,
and `run` on its own prints `error: unknown command`. Press `Ctrl+C` to quit QEMU.

Use `make` to build only the kernel, `make programs` to build only the program
ELFs, and `make clean` to remove generated files under `build/`.

## Pack and inspect an image

```sh
make programs
python3 tools/mkimage.py image build/demo.img demo=build/programs/test.elf
od -An -tx1 -N20 build/demo.img
```

The first four bytes are `49 4d 47 31`, which spell `IMG1`. The packer uses
`demo` as the directory name and stores the ELF bytes unchanged. The kernel
reads the directory in flash and checks the ELF when you run it.

Boot the custom image directly, then type `ls` and `run demo`.

```sh
make
qemu-system-arm -machine mps2-an385 -monitor null -nographic -serial stdio \
  -kernel build/scratch-os.axf \
  -device loader,file=build/demo.img,addr=0x00200000,force-raw=on
```

Back in your host terminal, try a name the packer must reject. This command
prints `mkimage.py: error: invalid IMG1 name` followed by the name and exits
with status `2`.

```sh
python3 tools/mkimage.py image build/rejected.img 'bad/name=build/programs/test.elf'
```

An image can hold 1 to 32 uniquely named programs and must fit in 2 MiB. Names
have 1 to 15 ASCII letters, digits, underscores, or hyphens. To build your own
program, add a C file such as `programs/hello.c` with a `main` function, then run
`make run` and enter `run hello`. The build discovers the file and links it at
address zero with its own startup code, syscall stubs, and `printf`.
[IMG1 format and packer](mkimage.md) · [Program build](../programs/README.md)

## Run the assignment tests

```sh
python3 -m unittest discover -s tools -v
make test-list
make test
```

The first command tests the packer on the host. `make test-list` validates the
suite configuration. `make test` also builds the test ELFs and
`build/test-kit/big/fs.img`, then runs all 14 published tests. Each test starts
a fresh QEMU instance and checks the UART output against the expected transcript.
A fully passing run ends with `SUMMARY suite=big passed=14 failed=0 total=14`.

Once the test image exists, rerun selected cases by repeating `--test`.

```sh
python3 test-kit/run_tests.py --suite big \
  --kernel build/scratch-os.axf --image build/test-kit/big/fs.img \
  --test nonzero_slot_relocation --test unsupported_reloc \
  --test kernel_store --test wx_write_code --test wx_exec_data
```

[Published tests and expected results](../ASSIGNMENT.md#7-published-tests) · [Runner options](../test-kit/README.md#list-and-run-tests)

## Give the live demo

Build the kernel and test image, then start QEMU with that image so you can
type the test commands yourself.

```sh
make build/scratch-os.axf build/test-kit/big/fs.img
qemu-system-arm -machine mps2-an385 -monitor null -nographic -serial stdio \
  -kernel build/scratch-os.axf \
  -device loader,file=build/test-kit/big/fs.img,addr=0x00200000,force-raw=on
```

At `scratch>`, enter the commands in the order shown. Task IDs keep increasing
as you reuse a slot in this QEMU session.

| Scratch-OS commands | What to look for |
| --- | --- |
| `ls`, then `run print_plain` | The loader starts the program in slot 0 at `0x20002000`. It prints a message, exits, and returns you to the prompt. |
| `run nonzero_slot` | The parent holds slot 0. Its child `thumb_ptr` loads in slot 1 at `0x20003000`, prints `thumb_function_pointer: thumb=1 result=42`, and exits. The parent prints `nonzero_slot: child status=0`. |
| `run global_state` | `global=37 bss=0 table=16 sum=53` shows that initialized data and constants arrived intact and BSS started at zero. |
| `run normal_return`, then `run explicit_exit` | Returning from `main` and calling `sys_exit()` both produce an exit line and bring back the prompt. |
| `run bad_magic`, `run bad_header`, `run too_large`, `run bad_reloc`, then `run truncated_elf` | Each prints `error: program cannot be loaded`. |
| `run bad_rel_type`, then `run print_plain` | The ELF loader reports `loader: unsupported relocation type 3` before refusing the file. The valid program still loads in slot 0. The suite calls this test `unsupported_reloc`. |
| `run kernel_store`, then `run print_plain` | The out-of-slot write causes a recoverable `MemManage` fault. The shell comes back and the next program reuses slot 0. |
| `run wx_write_code`, then `run print_plain` | Writing into code causes `MemManage` with `CFSR=0x82` and an address inside slot 0. The next program reuses the slot. |
| `run wx_exec_data`, then `run print_plain` | Executing data causes `MemManage` with `CFSR=0x1`. The next program reuses the slot. |

`ls` uses system calls 11 and 12 to read the directory. `run` starts the
program with system call 13 and waits for it with system call 14. The loader
checks the ELF before copying its loadable segments, zeros BSS, and adds the
slot base to absolute addresses. [Directory calls](svc11-12.md) · [Loader checks](svc13-loader.md#validate-before-changing-ram)

There are four 4 KiB slots. Each has 3072 bytes for code and data, including
BSS and alignment padding, plus a 1024-byte stack. When a loaded task runs,
the MPU maps the whole slot as read and write with execution disabled. A
higher-priority region gives the code read and execute access. The supplied
task code frees the slot and wakes the waiting shell on exit or a recoverable
fault. [Memory layout](../ASSIGNMENT.md#64-memory-map-and-slots) · [Task life cycle](../ASSIGNMENT.md#67-given-code-you-must-use)

To check rejection of a whole IMG1 image, quit the demo with `Ctrl+C` and boot
a separate file with bad magic.

```sh
printf 'BAD!' > build/invalid.img
qemu-system-arm -machine mps2-an385 -monitor null -nographic -serial stdio \
  -kernel build/scratch-os.axf \
  -device loader,file=build/invalid.img,addr=0x00200000,force-raw=on
```

`ls` prints `error: no valid image` and `run print_plain` prints
`error: program cannot be loaded`. `help` still prints the command list.

## Inspect and debug an ELF

```sh
make programs
arm-none-eabi-readelf -h -l -S -r build/programs/test.elf
arm-none-eabi-objdump -d build/programs/test.elf
arm-none-eabi-nm -n build/programs/test.elf
arm-none-eabi-size build/programs/test.elf
```

In `readelf`, look for an ARM executable with entry point `0x1`. The low bit
marks Thumb mode and `_start` is at offset zero. The `LOAD` rows show the
memory ranges the kernel copies or zeroes. Those ranges include alignment
that the sum printed by `size` can miss. The relocation table includes
`R_ARM_ABS32` entries that need the slot base added to them. Use
`build/output.map` to look up kernel symbols after building the kernel.

To pause at the first instruction of `test`, start `make debug` in one
terminal. It holds QEMU at reset and starts a GDB server on TCP port `1234`.
In a second terminal, start an ARM-capable debugger.

```sh
gdb-multiarch build/scratch-os.axf
```

At the GDB prompt, enter these commands.

```gdb
target remote :1234
add-symbol-file build/programs/test.elf -o 0x20002000
hbreak *0x20002000
continue
```

In the QEMU terminal, type `run test` at `scratch>`. GDB stops at `0x20002000`,
the address of the program's first instruction. Use `x/6i $pc` to show the
next six instructions, then `continue` to let the program finish. For another
loaded program, use the RAM base printed on its `loader:` line as the symbol
offset. [Assignment debugging FAQ](../ASSIGNMENT.md#how-do-i-inspect-and-debug-a-loaded-program)
