"""Pack compiled programs into the IMG1 image that QEMU loads into flash.

This example adds test.elf under the name `demo`. Inside QEMU, the shell
command `run demo` looks up that name.

    python3 tools/mkimage.py image build/fs.img demo=build/programs/test.elf

The image starts with a 20-byte header, followed by one 24-byte directory
entry per program, then the program files in input order. The kernel uses
the directory to find each file by name and reads it directly from flash.
See ASSIGNMENT.md section 6.1 for the format read by kernel/loader.c.
"""

import argparse
import os
import tempfile
from pathlib import Path

IMG1_HEADER_SIZE = 20
IMG1_DIRECTORY_SIZE = 24
IMG1_MIN_PROGRAM_SIZE = 40
ELF32_HEADER_SIZE = 52
VERSION = 1


def _encode_int(n: int) -> bytes:
    # IMG1 stores integers in four bytes, with the least significant byte first.
    return n.to_bytes(4, "little")


def _check_program_count(count: int) -> None:
    if not 1 <= count <= 32:
        raise ValueError("IMG1 requires between 1 and 32 programs")


def _check_program_name(name: str) -> None:
    # Leave room for a zero byte to mark the end of the 16-byte name field.
    if not 1 <= len(name) <= 15 or any(
        # All characters must be ASCII and must be alphanumeric or the allowed '_-'
        not (char.isascii() and (char.isalnum() or char in "_-"))
        for char in name
    ):
        raise ValueError(f"invalid IMG1 name: {name!r}")


def _check_duplicate_name(name: str, names: set[str]) -> None:
    if name in names:
        raise ValueError(f"duplicate IMG1 name: {name!r}")


def _check_program_size(
    name: str, content: bytes, minimum_size: int = ELF32_HEADER_SIZE
) -> None:
    if len(content) < minimum_size:
        raise ValueError(f"program {name!r} must contain at least {minimum_size} bytes")


def _check_image_size(image_size: int) -> None:
    # The image must fit in its 2 MiB region of flash.
    if image_size > 0x00200000:
        raise ValueError("IMG1 image exceeds 2 MiB")


def _validate_inputs(
    programs_tuples: list[tuple[str, bytes]], minimum_program_size: int
):
    """Check that the programs fit the IMG1 format and size limit."""
    _check_program_count(len(programs_tuples))

    names = set()
    image_size = IMG1_HEADER_SIZE + len(programs_tuples) * IMG1_DIRECTORY_SIZE
    for name, content in programs_tuples:
        _check_program_name(name)
        _check_duplicate_name(name, names)
        names.add(name)
        _check_program_size(name, content, minimum_program_size)
        # Count the same padding as the packer so the limit applies to all
        # bytes that will be written.
        image_size += (-image_size) % 4 + len(content)
        _check_image_size(image_size)


def validate_inputs(programs_tuples: list[tuple[str, bytes]]):
    """Validate CLI inputs, requiring room for a complete ELF32 header.

    The kernel checks the ELF contents when it loads the program.
    Invalid inputs raise ValueError.
    """
    _validate_inputs(programs_tuples, ELF32_HEADER_SIZE)


def pack_into_img(programs_tuples: list[tuple[str, bytes]]) -> bytes:
    """Build an IMG1 image from (name, file_bytes) pairs in input order."""
    # The packer accepts any file bytes that meet IMG1's 40-byte minimum.
    _validate_inputs(programs_tuples, IMG1_MIN_PROGRAM_SIZE)

    img = bytearray()

    img += b"IMG1"  # Magic bytes that identify the file format.
    img += _encode_int(VERSION)
    img += bytes(4)  # Reserve space for the final image size.
    img += _encode_int(len(programs_tuples))  # Number of directory entries.
    img += _encode_int(IMG1_HEADER_SIZE)  # Directory starts after the header.

    # Build the directory and file data separately so all entries come first.
    directories = bytearray()
    contents = bytearray()
    base_offset = IMG1_HEADER_SIZE + len(programs_tuples) * IMG1_DIRECTORY_SIZE
    for i, (name, content) in enumerate(programs_tuples):
        directory = bytearray()

        # Fill the rest of the fixed-width name field with zero bytes.
        directory += name.encode("ascii").ljust(16, b"\0")

        # The kernel expects each file's offset from the start of the image
        # to be a multiple of four. If the next free byte is 121, add three
        # zero bytes so the next file starts at 124.
        current_offset = base_offset + len(contents)
        # Ex. 13 bytes of content need 3 bytes of padding. -13 % 4 = 3
        padding_size = (-current_offset) % 4
        contents += bytes(padding_size)
        offset = current_offset + padding_size
        directory += _encode_int(offset)

        # Store the exact file length, excluding the alignment padding.
        directory += _encode_int(len(content))

        directories += directory
        contents += content

    img += directories
    img += contents

    # Fill in the size field. The image ends at the last byte of the last file.
    img[8:12] = _encode_int(len(img))

    return bytes(img)


def check_img_size(img: bytes):
    """Check the byte length of an already-built image."""
    if len(img) > 2**21:
        raise Exception(
            f"IMG1 image must not exceed 2 MiB, actual size = {len(img)} bytes"
        )


def parse_program(spec: str):
    if "=" not in spec:
        raise ValueError(f"expected NAME=FILE, got {spec!r}")
    # Split at the first '=' so the file path can also contain '='.
    name, filename = spec.split("=", 1)
    if not name:
        raise ValueError(f"expected NAME=FILE, got '={filename}'")
    if not filename:
        raise ValueError(f"expected NAME=FILE, got '{name}='")
    return name, Path(filename).read_bytes()


def _build_parser() -> argparse.ArgumentParser:
    parser = argparse.ArgumentParser(prog="mkimage.py")
    commands = parser.add_subparsers(dest="command", required=True)

    image_parser = commands.add_parser(
        "image", help="pack programs into an IMG1 (provide them as NAME=ELF)"
    )
    image_parser.add_argument("output", type=Path)
    # REMAINDER keeps NAME=FILE tokens whose name starts with "-" (allowed by
    # IMG1) from being parsed as options.
    image_parser.add_argument("program", nargs=argparse.REMAINDER)

    return parser


def parse_args(argv: list[str] | None = None) -> tuple[Path, list[tuple[str, bytes]]]:
    """Parse the `image` command and return the output path and program tuples.

    Bad arguments, unreadable files and invalid IMG1 inputs exit through
    argparse with `mkimage.py: error: <reason>` and status 2.
    """
    parser = _build_parser()
    args = parser.parse_args(argv)
    if not args.program:
        parser.error("the following arguments are required: program")

    try:
        programs = [parse_program(item) for item in args.program]
        validate_inputs(programs)
    except Exception as e:
        parser.error(str(e))

    return args.output, programs


def _write_atomically(output: Path, data: bytes):
    """Replace `output` with `data` only once the new file is complete.

    Writing beside `output` keeps both paths on the same filesystem so
    os.replace can replace the destination in one step. If writing fails,
    the temporary file is removed and any previous image stays in place.
    """
    fd, tmp_name = tempfile.mkstemp(dir=output.parent, prefix=f".{output.name}.")
    try:
        with os.fdopen(fd, "wb") as tmp:
            tmp.write(data)
            # mkstemp creates the file as 0600; use the usual mode for outputs.
            os.fchmod(tmp.fileno(), 0o644)
        os.replace(tmp_name, output)
    except BaseException:
        os.unlink(tmp_name)
        raise


def main(argv: list[str] | None = None):
    output, programs = parse_args(argv)

    try:
        # Finish validation and packing before touching the output path.
        img = pack_into_img(programs)
        output.parent.mkdir(parents=True, exist_ok=True)
        _write_atomically(output, img)
    except (ValueError, OSError) as e:
        _build_parser().error(str(e))

    print(f"IMG1: {output} ({len(img)} bytes, {len(programs)} programs)")


if __name__ == "__main__":
    main()
