# Shell

## Overview

The shell is the interactive command-line task of our Scratch OS. It reads user input over the console, parses supported commands, and invokes kernel system calls to inspect the Flash program image (`IMG1`) and execute user programs in isolated RAM slots. It runs as a dedicated unprivileged task configured with its own memory protection boundaries and stack provided by the linker script.

## How it works

The shell starts when the kernel registers it via `task_project_configure()`, which passes the entry point (`shell_main`) and linker-defined memory boundaries (`_shell_stack_top`, `_shell_part_start`, `_shell_part_end`, `_shell_data_start`, `_shell_data_end`, `_shell_data_load`) to `task_configure_shell()`.

Once scheduled, `shell_main()` runs an infinite loop that prints the `scratch> ` prompt (with a space, without a newline) and initializes a 32-byte line buffer. An inner loop polls `sys_read()` character by character. When no input is available (`-1`), the shell calls `task_yield()` to cooperatively yield the CPU to other tasks. Printable characters are appended to the buffer and echoed back only while space remains (`length < sizeof(buffer) - 1`), silently ignoring excess characters to prevent buffer overflows. When a newline (`\r` or `\n`) is received, the buffer is NUL-terminated and passed along with its explicit `length` to `execute_command()`.

Inside `execute_command()` in parser.c file, the command string is matched using a local `my_strncmp()` helper and handled as follows:

* **`help`**: prints the list of available commands (`help`, `ls`, `run <name>`).
* **`ls`**: calls `sys_image_count()` (SVC 11) to retrieve the number of programs in the Flash image. If `count < 0`, it prints `error: no valid image`. Otherwise, it iterates through the entries, calling `sys_image_name()` (SVC 12) with a 16-byte buffer (15 characters plus NUL) and printing each valid name.
* **`run <name>`**: verifies that `cmd_length > 4`, that the prefix is `"run "`, and that no embedded NUL byte appears within `cmd_length`. If valid, it passes `cmd + 4` to `sys_program_run()` (SVC 13). Specific negative return values are reported (`-2` as `error: program not found`, `-3` as `error: no free slot`, any other negative value as `error: program cannot be loaded`). On success, it calls `sys_program_wait(task_id)` (SVC 14) to block the shell without printing a new prompt until the program finishes or is terminated by the kernel after a fault.
* **Unknown or malformed input**: prints `error: unknown command`.

After `execute_command()` returns, the outer loop in `shell_main()` prints `scratch> ` again for the next command.

## Code details

### [Behavior or decision shown in the snippet]

<!--
Link to the source file using a path relative to this document. Introduce the
snippet by saying where it runs and what part of the flow it implements. Set the
code fence language to match the source.
-->

```text
<Paste a short excerpt from the source file.>
```

<!--
Explain what the relevant lines do and why they matter. Spell out any assumptions
the code relies on. Repeat this subsection for other excerpts as needed.
-->
