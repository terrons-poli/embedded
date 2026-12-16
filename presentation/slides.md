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
layout: center
class: text-center
title: Loading flow
---

<h1 style="font-size: 4rem; line-height: 1.15; margin-bottom: 1.75rem">Loading flow</h1>

<FlowDiagram label="Loading flow" :steps="['Shell interaction', 'Loading program', 'Running program']" />

---
hideInToc: true
class: subflow-slide
---

# Shell interaction

<FlowDiagram label="Shell interaction phases" :steps="['Show commands', 'List programs', 'Run a program']" active-step="Show commands" />

<div class="subflow-columns" style="display: grid; grid-template-columns: minmax(0, 2fr) minmax(0, 3fr)">

<div>

Type `help` at the `scratch>` prompt to see the commands the shell accepts.

For each command we check length of the string submitted by the user of the shell.

Characters like Backspace and Canc have no special meaning.

</div>

```c
printf( "help - show commands\n" );
printf( "ls - list programs\n" );
printf( "run <name> - run a program\n" );
```

</div>

---
hideInToc: true
class: subflow-slide
---

# Shell interaction

<FlowDiagram label="Shell interaction phases" :steps="['Show commands', 'List programs', 'Run a program']" active-step="List programs" />

<div class="subflow-columns" style="display: grid; grid-template-columns: minmax(0, 2fr) minmax(0, 3fr)">

<div>

Type `ls` to see which programs you can run.

The shell asks the kernel how many programs are in the image, then requests each name and prints it. If the image is invalid, the shell reports an error.

</div>

```c
int count = sys_image_count();
char name_buffer[16];

// Assuming count is valid
for ( int i = 0; i < count; i++ )
{
  int result = sys_image_name(
    i, name_buffer, sizeof( name_buffer ) );

  if ( result == 0 )
    printf( "%s\n", name_buffer );
}
```

</div>

---
hideInToc: true
class: subflow-slide
---

# Shell interaction

<FlowDiagram label="Shell interaction phases" :steps="['Show commands', 'List programs', 'Run a program']" active-step="Run a program" />

<div class="subflow-columns" style="display: grid; grid-template-columns: minmax(0, 2fr) minmax(0, 3fr)">

<div>

Type `run test` to start the `test` program.

The shell passes the name after `run ` to the kernel. If the kernel starts the program, the shell waits for it to finish before showing the prompt again. Otherwise it prints an error.

</div>

```c
const char *program_name = cmd + 4;
int task_id = sys_program_run( program_name );

// ...checks on task_id...

if ( task_id >= 0 )
  sys_program_wait( task_id );
```

</div>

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
layout: section
---

# Live demo
