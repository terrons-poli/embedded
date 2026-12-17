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
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="1" />

---
hideInToc: true
class: subflow-slide
---

# Loading program

<LoadingProgramFlow :phase="2" />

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
layout: section
---

# Live demo
