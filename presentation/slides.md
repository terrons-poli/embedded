---
theme: seriph
title: Loader in scratch-os
layout: intro
class: text-left
hideInToc: true
fonts:
  sans: Inter
  mono: JetBrains Mono
---

# Loader in `scratch-os`

Francesco Abitabile, Riccardo Rizzo, Alessio Accardo\
Giovanni Grieco, Giuseppe Brucia, Antonio Lentini

<style>
h1 {
  margin: 0;
}

h1 + p {
  margin-top: 1.5rem;
}
</style>

---
hideInToc: true
---

# Table of contents

<Toc />

---
layout: section
---

# Overview

---
hideInToc: true
class: file-inventory
---

# Changed files

| File | Git diff | What changed |
| --- | ---: | --- |
| `src/parser.{c,h}` (new) | <span class="diff-added">+109</span> / <span class="diff-removed">−0</span> | Parse shell commands and arguments |
| `src/shell.c` (new) | <span class="diff-added">+58</span> / <span class="diff-removed">−0</span> | Handle interactive input and dispatch commands |
| `programs/runtime/start.s` (new) | <span class="diff-added">+15</span> / <span class="diff-removed">−0</span> | Add the external program entry point |
| `scripts/programs.ld` (new) | <span class="diff-added">+52</span> / <span class="diff-removed">−0</span> | Lay out external program sections in memory |
| `Makefile` | <span class="diff-added">+109</span> / <span class="diff-removed">−21</span> | Build and pack external programs and run tests |
| `kernel/loader.{c,h}` (new) | <span class="diff-added">+567</span> / <span class="diff-removed">−0</span> | Validate IMG1 and load, relocate, and start ELF programs |
| `kernel/mpu.{c,h}` | <span class="diff-added">+46</span> / <span class="diff-removed">−12</span> | Make loaded code read-only and data non-executable |
| `kernel/task.{c,h}` | <span class="diff-added">+21</span> / <span class="diff-removed">−10</span> | Track loaded code size and reclaim finished program slots |
| `lib/syscalls.h` | <span class="diff-added">+4</span> / <span class="diff-removed">−1</span> | Document the loader syscall’s name rules and return codes |

This table highlights the most important files for the loading features. The project also changed other files. Line counts include code, comments, and blank lines.

<style>
table {
  width: 100%;
  font-size: 0.875rem;
  line-height: 1.25;
}

th,
td {
  padding: 0.4rem 0.5rem;
}

th:nth-child(n+2),
td:nth-child(n+2) {
  padding-left: 1.5rem;
}

td:nth-child(2) {
  white-space: nowrap;
}

.diff-added {
  color: #36a269;
}

.diff-removed {
  color: #e34f4f;
}
</style>

---
layout: section
---

# Organization

---
hideInToc: true
class: organization-screenshot
---

# Organizing tasks with Issues

We tracked tasks and fixes as GitHub issues. The closed list shows the work we completed.

<img src="/organization/closed-issues.png" alt="Closed GitHub issues in the scratch-os project" />

---
hideInToc: true
class: organization-screenshot
---

# Inside an issue

Issue #52 described which ELF headers and segments the loader needed to validate.

<img src="/organization/issue-52.png" alt="GitHub issue 52 describing ELF validation before loading" />

---
hideInToc: true
class: organization-screenshot
---

# Adding changes through pull requests

We opened pull requests from task branches and merged completed changes into `main`.

<img src="/organization/pull-requests.png" alt="Merged GitHub pull requests in the scratch-os project" />

---
hideInToc: true
class: organization-screenshot
---

# Inside a pull request

PR #56 summarized how we made loaded code executable and read-only, and data writable and non-executable.

<img src="/organization/pull-request-56.png" alt="Merged pull request 56 showing the memory protection changes" />

---
hideInToc: true
class: organization-screenshot
---

# Pull request checks

The Checks tab shows the automated build, formatting, and test results for PR #56.

<img src="/organization/pull-request-56-checks.png" alt="Checks tab for pull request 56 showing the automated check results" />

---
hideInToc: true
class: organization-screenshot
---

# AI-assisted code review

The review of PR #26 flagged three issues. The team fixed two build issues and followed up on MPU alignment separately.

<img src="/organization/pull-request-26-review.png" alt="Correctness review on pull request 26 showing the MPU alignment problem and two build issues" />

---
layout: section
---

# Loading flow

---
hideInToc: true
class: full-flow-slide
---

# The full flow

<div class="full-flow-columns">

<div>

Running an external program in `scratch-os` goes through three main stages:

- **Shell interaction** — read commands at the `scratch>` prompt and ask the kernel to launch a program.
- **Loading program** — validate the image and ELF binary, copy sections into RAM, apply relocations, and configure the MPU.
- **Running program** — start the isolated user task and wait for it to finish before returning to the shell.

</div>

<FlowDiagram
  label="Loading flow"
  direction="vertical"
  :steps="['Shell interaction', 'Loading program', 'Running program']"
/>

</div>

---
layout: center
hideInToc: true
class: macro-phase-slide
---

<FlowDiagram
  label="Loading flow"
  direction="vertical"
  :steps="['Shell interaction', 'Loading program', 'Running program']"
  active-step="Shell interaction"
/>

---
hideInToc: true
class: shell-demo-slide
---

# Shell interaction

<AsciinemaPlayer
  src="/demos/shell-help.cast"
  fit="both"
  :cols="70"
  :rows="15"
  :speed="0.6"
  :auto-play="true"
  :pause-on-markers="true"
  :sync-with-clicks="true"
  :overlay-on-extra-click="true"
  :overlay-markers="['help', 'ls', 'run test']"
  poster="npt:0:08"
>
  <template #overlay="{ marker }">
    <div
      v-if="marker === 'help'"
      class="term-bracket-group"
      style="--col: 27.5; --row: 7; --rows: 3"
    >
      <span class="term-bracket-right" aria-hidden="true" />
      <span class="term-bracket-label">available commands</span>
    </div>
    <div
      v-else-if="marker === 'ls'"
      class="term-callout"
      style="--col: 6; --row: 13"
    >
      <svg class="term-callout-arrow" viewBox="0 0 24 14" aria-hidden="true">
        <path
          d="M23 7 H3 M9 2 L2.5 7 L9 12"
          fill="none"
          stroke="currentColor"
          stroke-width="2.2"
          stroke-linecap="square"
          stroke-linejoin="miter"
        />
      </svg>
      <span class="term-bracket-label">available programs</span>
    </div>
    <template v-else-if="marker === 'run test'">
      <div class="term-callout" style="--col: 41.5; --to: 44.5; --row: 11">
        <span class="term-callout-leader" aria-hidden="true">
          <svg class="term-callout-head" viewBox="0 0 10 14">
            <path d="M8 2 L2 7 L8 12" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="square" stroke-linejoin="miter" />
          </svg>
          <span class="term-callout-shaft" />
        </span>
        <span class="term-bracket-label">kernel output</span>
      </div>
      <div class="term-callout term-callout--program" style="--col: 28.5; --to: 44.5; --row: 12">
        <span class="term-callout-leader" aria-hidden="true">
          <svg class="term-callout-head" viewBox="0 0 10 14">
            <path d="M8 2 L2 7 L8 12" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="square" stroke-linejoin="miter" />
          </svg>
          <span class="term-callout-shaft" />
        </span>
        <span class="term-bracket-label">program output</span>
      </div>
      <div class="term-callout" style="--col: 20.5; --to: 44.5; --row: 13">
        <span class="term-callout-leader" aria-hidden="true">
          <svg class="term-callout-head" viewBox="0 0 10 14">
            <path d="M8 2 L2 7 L8 12" fill="none" stroke="currentColor" stroke-width="2.2" stroke-linecap="square" stroke-linejoin="miter" />
          </svg>
          <span class="term-callout-shaft" />
        </span>
        <span class="term-bracket-label">kernel output</span>
      </div>
    </template>
  </template>
</AsciinemaPlayer>

---
layout: center
hideInToc: true
class: macro-phase-slide
---

<FlowDiagram
  label="Loading flow"
  direction="vertical"
  :steps="['Shell interaction', 'Loading program', 'Running program']"
  active-step="Loading program"
/>

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="1" />

<div class="subflow-columns">

<div class="img1-notes">
  <p>The validation runs just once.</p>
  <ul>
    <li v-click style="--c: #60a5fa">Magic &amp; version</li>
    <li v-click style="--c: #34d399">Image size</li>
    <li v-click style="--c: #a78bfa">Count</li>
    <li v-click style="--c: #f472b6">Directory offset</li>
    <li v-click style="--c: #fbbf24">Entry name</li>
    <li v-click style="--c: #fb923c">Entry offset</li>
    <li v-click style="--c: #22d3ee">Entry size</li>
  </ul>
</div>

<Img1Hexdump />

</div>

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="2" />

- Search the IMG1 directory by name
- Get the ELF offset in the IMG1 image
- Start the validation

---
hideInToc: true
class: readelf-slide
---

# ELF header

```text {all|3-6,11|9-10|12|16|13,17-18|14,19-20}
arm-none-eabi-readelf -h build/test-kit/small/programs/globals_bss_const.elf
ELF Header:
  Magic:   7f 45 4c 46 01 01 01 00 00 00 00 00 00 00 00 00
  Class:                             ELF32
  Data:                              2's complement, little endian
  Version:                           1 (current)
  OS/ABI:                            UNIX - System V
  ABI Version:                       0
  Type:                              EXEC (Executable file)
  Machine:                           ARM
  Version:                           0x1
  Entry point address:               0x1
  Start of program headers:          52 (bytes into file)
  Start of section headers:          38288 (bytes into file)
  Flags:                             0x5000200, Version5 EABI, soft-float ABI
  Size of this header:               52 (bytes)
  Size of program headers:           32 (bytes)
  Number of program headers:         2
  Size of section headers:           40 (bytes)
  Number of section headers:         21
  Section header string table index: 20
```

---
hideInToc: true
class: readelf-slide
---

# Program headers

```text {all|9,14|10,15|8-10|8,10|8-10}{at:1}
arm-none-eabi-readelf -l build/test-kit/small/programs/globals_bss_const.elf

Elf file type is EXEC (Executable file)
Entry point 0x1
There are 2 program headers, starting at offset 52

Program Headers:
  Type           Offset   VirtAddr   PhysAddr   FileSiz MemSiz  Flg Align
  LOAD           0x001000 0x00000000 0x00000000 0x00480 0x00480 R E 0x1000
  LOAD           0x001600 0x00000600 0x00000600 0x00004 0x00008 RW  0x1000

 Section to Segment mapping:
  Segment Sections...
   00     .text
   01     .data .bss
```

<ul>
  <li v-click="1">Segment <code>00</code> maps <code>.text</code></li>
  <li v-click="2">Segment <code>01</code> maps <code>.data</code> and <code>.bss</code></li>
  <li v-click="3">Different flags: <code>R E</code> (code) vs <code>RW</code> (data)</li>
  <li v-click="4">Second segment has <code>FileSiz</code> (<code>0x4</code>) &lt; <code>MemSiz</code> (<code>0x8</code>) for <code>.bss</code></li>
  <li v-click="5">Second segment starts at <code>0x600</code> (512 B aligned after <code>0x480</code>) for MPU alignment</li>
</ul>

---
hideInToc: true
class: readelf-slide readelf-slide--compact
---

# Section headers

```text {all|7,9-10|7|9-10|8,12,15,17,19,22|7-8}
arm-none-eabi-readelf -S build/test-kit/small/programs/globals_bss_const.elf
There are 21 section headers, starting at offset 0x9590:

Section Headers:
  [Nr] Name              Type            Addr     Off    Size   ES Flg Lk Inf Al
  [ 0]                   NULL            00000000 000000 000000 00      0   0  0
  [ 1] .text             PROGBITS        00000000 001000 000480 00  AX  0   0  4
  [ 2] .rel.text         REL             00000000 007a50 0000b0 08   I 18   1  4
  [ 3] .data             PROGBITS        00000600 001600 000004 00  WA  0   0  4
  [ 4] .bss              NOBITS          00000604 001604 000004 00  WA  0   0  4
  [ 5] .debug_info       PROGBITS        00000000 001604 000763 00      0   0  1
  [ 6] .rel.debug_info   REL             00000000 007b00 0004b8 08   I 18   5  4
  [ 7] .debug_abbrev     PROGBITS        00000000 001d67 000429 00      0   0  1
  [ 8] .debug_aranges    PROGBITS        00000000 002190 0000a0 00      0   0  8
  [ 9] .rel.debug_a[...] REL             00000000 007fb8 000050 08   I 18   8  4
  [10] .debug_macro      PROGBITS        00000000 002230 000f85 00      0   0  1
  [11] .rel.debug_macro  REL             00000000 008008 0013c0 08   I 18  10  4
  [12] .debug_line       PROGBITS        00000000 0031b5 00052e 00      0   0  1
  [13] .rel.debug_line   REL             00000000 0093c8 000068 08   I 18  12  4
  [14] .debug_str        PROGBITS        00000000 0036e3 003b66 01  MS  0   0  1
  [15] .debug_frame      PROGBITS        00000000 00724c 0001dc 00      0   0  4
  [16] .rel.debug_frame  REL             00000000 009430 0000b0 08   I 18  15  4
  [17] .debug_line_str   PROGBITS        00000000 007428 000055 01  MS  0   0  1
  [18] .symtab           SYMTAB          00000000 007480 000400 10     19  37  4
  [19] .strtab           STRTAB          00000000 007880 0001cf 00      0   0  1
  [20] .shstrtab         STRTAB          00000000 0094e0 0000ae 00      0   0  1
Key to Flags:
  W (write), A (alloc), X (execute), M (merge), S (strings), I (info),
  L (link order), O (extra OS processing required), G (group), T (TLS),
  C (compressed), x (unknown), o (OS specific), E (exclude),
  D (mbind), y (purecode), p (processor specific)
```

---
hideInToc: true
class: readelf-slide readelf-slide--compact
---

# .rel.text

```text {all|7,8,9,17,25}
arm-none-eabi-readelf -rW build/test-kit/small/programs/globals_bss_const.elf | sed -n "/^Relocation section '[.]rel[.]text'/,/^$/p"
Relocation section '.rel.text' at offset 0x7a50 contains 22 entries:
 Offset     Info    Type                Sym. Value  Symbol's Name
00000000  0000370a R_ARM_THM_CALL         0000000d   main
00000004  00003d0a R_ARM_THM_CALL         00000059   sys_exit
00000032  0000270a R_ARM_THM_CALL         0000011d   printf
00000040  00000202 R_ARM_ABS32            00000600   .data
00000044  00000302 R_ARM_ABS32            00000604   .bss
00000048  00000102 R_ARM_ABS32            00000000   .text
0000005a  00003d1e R_ARM_THM_JUMP24       00000059   sys_exit
00000082  00003d0a R_ARM_THM_CALL         00000059   sys_exit
00000086  00003b1e R_ARM_THM_JUMP24       00000083   task_exit
0000009c  0000330a R_ARM_THM_CALL         0000004d   sys_write
0000010a  00002f0a R_ARM_THM_CALL         0000008d   write_all
0000013c  0000300a R_ARM_THM_CALL         000002c5   vformat
0000014a  00002f0a R_ARM_THM_CALL         0000008d   write_all
00000160  00001c02 R_ARM_ABS32            000000cb   printf_out
0000016c  0000390a R_ARM_THM_CALL         00000055   sys_uptime
00000176  0000390a R_ARM_THM_CALL         00000055   sys_uptime
00000198  0000350a R_ARM_THM_CALL         0000006f   task_tick_count
000001a0  0000350a R_ARM_THM_CALL         0000006f   task_tick_count
0000038e  00003a0a R_ARM_THM_CALL         00000257   utoa_dec
000003b2  00003a0a R_ARM_THM_CALL         00000257   utoa_dec
000003d6  0000260a R_ARM_THM_CALL         00000275   utoa_hex
0000042c  00000102 R_ARM_ABS32            00000000   .text
```

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="3" />

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="4" />

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="5" />

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="6" />

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="7" />

---
layout: center
hideInToc: true
class: macro-phase-slide
---

<FlowDiagram
  label="Loading flow"
  direction="vertical"
  :steps="['Shell interaction', 'Loading program', 'Running program']"
  active-step="Running program"
/>

---
layout: section
---

# Live demo
