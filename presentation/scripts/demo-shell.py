#!/usr/bin/env python3
"""Drive an interactive scratch-os shell demo for `asciinema rec -c`.

Example:
    asciinema rec --cols 80 --rows 16 \
        -c "python3 presentation/scripts/demo-shell.py" \
        presentation/public/demos/shell-help.cast
"""

from __future__ import annotations

import argparse
import fcntl
import os
from pathlib import Path
import pty
import select
import shutil
import signal
import struct
import subprocess
import sys
import termios
import time

REPO_ROOT = Path(__file__).resolve().parents[2]
SHELL_PROMPT = b"scratch> "
DEFAULT_COMMANDS = [
    "help",
    "foo",
    "ls",
    "run missing",
    "run test",
]


def configure_child_pty(fd: int) -> None:
    size = shutil.get_terminal_size((80, 16))
    winsize = struct.pack("HHHH", size.lines, size.columns, 0, 0)
    fcntl.ioctl(fd, termios.TIOCSWINSZ, winsize)

    attrs = termios.tcgetattr(fd)
    # Let the outer terminal (or asciinema PTY) handle NL->CRLF translation once.
    attrs[1] &= ~termios.ONLCR
    # Let the scratch-os shell itself echo typed characters.
    attrs[3] &= ~termios.ECHO
    termios.tcsetattr(fd, termios.TCSANOW, attrs)


def write_stdout(data: bytes) -> None:
    sys.stdout.buffer.write(data)
    sys.stdout.buffer.flush()


def type_local(text: str, char_delay: float) -> None:
    for ch in text:
        write_stdout(ch.encode("utf-8"))
        time.sleep(char_delay)


def drain_pty(master_fd: int, buf: bytearray, timeout: float) -> bool:
    """Forward available PTY output to stdout. Returns False on EOF."""
    ready, _, _ = select.select([master_fd], [], [], timeout)
    if not ready:
        return True
    try:
        chunk = os.read(master_fd, 4096)
    except OSError:
        return False
    if not chunk:
        return False
    buf.extend(chunk)
    write_stdout(chunk)
    return True


def wait_for_marker(
    master_fd: int,
    buf: bytearray,
    marker: bytes,
    start_pos: int,
    timeout: float,
) -> int:
    deadline = time.monotonic() + timeout
    while True:
        idx = buf.find(marker, start_pos)
        if idx != -1:
            return idx + len(marker)
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            raise TimeoutError(f"Timed out waiting for {marker!r}")
        if not drain_pty(master_fd, buf, min(0.05, remaining)):
            raise RuntimeError(f"Process exited before {marker!r} appeared")


def drain_for(master_fd: int, buf: bytearray, duration: float) -> None:
    deadline = time.monotonic() + duration
    while True:
        remaining = deadline - time.monotonic()
        if remaining <= 0:
            return
        if not drain_pty(master_fd, buf, min(0.05, remaining)):
            return


def send_typed_command(
    master_fd: int,
    buf: bytearray,
    command: str,
    char_delay: float,
) -> None:
    for ch in command:
        os.write(master_fd, ch.encode("utf-8"))
        drain_for(master_fd, buf, char_delay)
    os.write(master_fd, b"\r")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument(
        "--char-delay",
        type=float,
        default=0.08,
        help="Delay in seconds between typed characters (default: 0.08)",
    )
    parser.add_argument(
        "--pause",
        type=float,
        default=0.0,
        help="Optional pause in seconds before typing each command (default: 0)",
    )
    parser.add_argument(
        "--end-pause",
        type=float,
        default=0.0,
        help="Optional pause in seconds at the end before exiting (default: 0)",
    )
    parser.add_argument(
        "--timeout",
        type=float,
        default=10.0,
        help="Timeout in seconds waiting for each shell prompt (default: 10)",
    )
    parser.add_argument(
        "--no-prebuild",
        action="store_true",
        help="Skip silent `make image` prebuild before starting the demo",
    )
    parser.add_argument(
        "commands",
        nargs="*",
        default=DEFAULT_COMMANDS,
        help="Shell commands to run after `make run` (default: help, foo, ls, run missing, run test)",
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()

    if not args.no_prebuild:
        result = subprocess.run(
            ["make", "image"],
            cwd=REPO_ROOT,
            stdout=subprocess.DEVNULL,
            stderr=subprocess.PIPE,
            text=True,
        )
        if result.returncode != 0:
            sys.stderr.write(result.stderr)
            sys.exit(result.returncode)

    write_stdout(b"\x1b[1;32m$\x1b[0m ")
    type_local("make run", args.char_delay)
    write_stdout(b"\n")

    master_fd, slave_fd = pty.openpty()
    configure_child_pty(slave_fd)

    proc = subprocess.Popen(
        ["make", "run"],
        cwd=REPO_ROOT,
        stdin=slave_fd,
        stdout=slave_fd,
        stderr=slave_fd,
        start_new_session=True,
        close_fds=True,
    )
    os.close(slave_fd)

    buf = bytearray()
    try:
        cursor = wait_for_marker(master_fd, buf, SHELL_PROMPT, 0, args.timeout)

        for command in args.commands:
            if args.pause > 0:
                drain_for(master_fd, buf, args.pause)
            send_typed_command(master_fd, buf, command, args.char_delay)
            cursor = wait_for_marker(
                master_fd, buf, SHELL_PROMPT, cursor, args.timeout
            )

        if args.end_pause > 0:
            drain_for(master_fd, buf, args.end_pause)
    finally:
        try:
            os.killpg(proc.pid, signal.SIGTERM)
        except ProcessLookupError:
            pass
        try:
            proc.wait(timeout=3)
        except subprocess.TimeoutExpired:
            try:
                os.killpg(proc.pid, signal.SIGKILL)
            except ProcessLookupError:
                pass
            proc.wait()
        os.close(master_fd)


if __name__ == "__main__":
    main()
