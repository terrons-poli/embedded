#!/usr/bin/env python3
"""Insert asciinema marker events after each command output + following prompt.

Supports both asciicast v2 (absolute timestamps) and v3 (relative delta times).
Idempotent: existing marker events are replaced on re-run.
"""

from __future__ import annotations

import argparse
import json
from pathlib import Path
import re

ANSI_ESCAPE_RE = re.compile(r"\x1b\[[0-9;?]*[ -/]*[@-~]")
MARKER_EPSILON = 0.005


def extract_command_label(segment: str, index: int) -> str:
    clean = ANSI_ESCAPE_RE.sub("", segment)
    first_line = clean.splitlines()[0] if clean.splitlines() else ""
    label = first_line.strip()
    return label or f"step-{index}"


def load_cast(path: Path) -> tuple[dict, list[list]]:
    lines = [line for line in path.read_text(encoding="utf-8").splitlines() if line.strip()]
    if not lines:
        raise ValueError(f"Empty cast file: {path}")
    header = json.loads(lines[0])
    events = [json.loads(line) for line in lines[1:]]
    return header, events


def strip_existing_markers(events: list[list], version: int) -> list[list]:
    if version == 2:
        return [ev for ev in events if ev[1] != "m"]

    # In v3, preserve elapsed timing by carrying removed marker deltas forward.
    cleaned: list[list] = []
    carry_dt = 0.0
    for ev in events:
        if ev[1] == "m":
            carry_dt += float(ev[0])
            continue
        if carry_dt:
            ev = [round(float(ev[0]) + carry_dt, 6), ev[1], ev[2]]
            carry_dt = 0.0
        cleaned.append(ev)
    return cleaned


def add_prompt_markers(
    header: dict,
    events: list[list],
    prompt: str,
) -> tuple[list[list], list[str]]:
    version = header.get("version")
    if version not in (2, 3):
        raise ValueError(f"Unsupported asciicast version: {version!r}")

    base_events = strip_existing_markers(events, version)

    # Identify the event index completing each prompt after the initial one.
    acc = ""
    cursor = 0
    prompt_count = 0
    prev_prompt_end = 0
    marker_after: dict[int, list[str]] = {}

    for idx, ev in enumerate(base_events):
        if ev[1] != "o":
            continue
        acc += ev[2]
        while True:
            pos = acc.find(prompt, cursor)
            if pos == -1:
                break
            prompt_end = pos + len(prompt)
            prompt_count += 1
            if prompt_count > 1:
                segment = acc[prev_prompt_end:pos]
                label = extract_command_label(segment, prompt_count - 1)
                marker_after.setdefault(idx, []).append(label)
            prev_prompt_end = prompt_end
            cursor = prompt_end

    labels: list[str] = []
    out: list[list] = []

    if version == 2:
        time_shift = 0.0
        for idx, ev in enumerate(base_events):
            t = round(float(ev[0]) + time_shift, 6)
            out.append([t, ev[1], ev[2]])
            if idx in marker_after:
                next_t = (
                    round(float(base_events[idx + 1][0]) + time_shift, 6)
                    if idx + 1 < len(base_events)
                    else None
                )
                for label in marker_after[idx]:
                    t = round(t + MARKER_EPSILON, 6)
                    out.append([t, "m", label])
                    labels.append(label)
                if next_t is not None and next_t <= t:
                    time_shift = round(time_shift + (t + MARKER_EPSILON - next_t), 6)
    else:
        pending_deduct = 0.0
        min_next_dt = 0.0
        for idx, ev in enumerate(base_events):
            dt = float(ev[0])
            if pending_deduct > 0.0:
                max_deduct = max(0.0, dt - min_next_dt)
                used = min(max_deduct, pending_deduct)
                dt = round(dt - used, 6)
                pending_deduct = round(pending_deduct - used, 6)
            if dt < min_next_dt:
                dt = min_next_dt
            min_next_dt = 0.0
            out.append([dt, ev[1], ev[2]])

            if idx in marker_after:
                for label in marker_after[idx]:
                    out.append([MARKER_EPSILON, "m", label])
                    labels.append(label)
                    pending_deduct = round(pending_deduct + MARKER_EPSILON, 6)
                # Ensure the next command's first output event lands strictly after the marker.
                min_next_dt = MARKER_EPSILON

    return out, labels


def write_cast(path: Path, header: dict, events: list[list]) -> None:
    with path.open("w", encoding="utf-8") as fh:
        fh.write(json.dumps(header, separators=(",", ":")) + "\n")
        for ev in events:
            fh.write(json.dumps(ev) + "\n")


def parse_args() -> argparse.Namespace:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("cast_file", type=Path, help="Path to the .cast file to update")
    parser.add_argument(
        "--prompt",
        default="scratch> ",
        help="Shell prompt string to match (default: 'scratch> ')",
    )
    return parser.parse_args()


def main() -> None:
    args = parse_args()
    header, events = load_cast(args.cast_file)
    updated, labels = add_prompt_markers(header, events, args.prompt)
    write_cast(args.cast_file, header, updated)
    print(f"Added {len(labels)} marker(s) to {args.cast_file}: {', '.join(labels)}")


if __name__ == "__main__":
    main()
