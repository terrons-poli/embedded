# Shell

## Overview

The shell is the interactive command-line task of our Scratch OS. It reads user
input over the console, parses supported commands, and invokes kernel
supervisor calls (SVC) to inspect the `IMG1` Flash program image (the binary
directory of bundled user programs built by `mkimage.py`) and execute user
programs in isolated RAM slots. It runs as a dedicated task
configured with its own memory protection boundaries and stack provided by the
linker script, and relies on `kernel/task.h`, `lib/syscalls.h`, and
`lib/printf.h`. [Shell](../src/shell.c) [Parser](../src/parser.c)
[Parser header](../src/parser.h) [Host tool](../tools/mkimage.py)

## How it works

The shell starts when the kernel registers it externally by calling
`task_project_configure()`, which is defined in `shell.c` and passes the entry
point (`shell_main`) together with the linker-defined memory boundaries
(`_shell_stack_top`, `_shell_part_start`, `_shell_part_end`,
`_shell_data_start`, `_shell_data_end`, `_shell_data_load`) to
`task_configure_shell()`.

Once scheduled, `shell_main()` runs an infinite loop that prints the
`scratch> ` prompt (with a trailing space and no newline) and initializes a
32-byte line buffer. An inner loop polls `sys_read()` character by
character. When no input is available (`-1`), the shell calls
`task_yield()` to cooperatively yield the CPU to other tasks. Any
other byte is appended to the buffer and echoed back only while space remains
(`length < sizeof(buffer) - 1`), silently ignoring excess bytes to prevent
buffer overflows. When `\r` or `\n` is received, the shell prints a
newline, NUL-terminates the buffer, and passes it with its explicit `length`
to `execute_command()`.

`execute_command()` performs exact, case- and whitespace-sensitive matching
against the commands below. Any input that does not match—including an empty
line (pressing Enter alone), `"HELP"`, or `"help "`—prints
`error: unknown command`.

| Command | Action |
| --- | --- |
| `help` | Prints `help - show commands`, `ls - list programs`, and `run <name> - run a program`. |
| `ls` | Calls `sys_image_count()` (SVC 11), then `sys_image_name()` (SVC 12) for each index using a 16-byte buffer (15 characters plus NUL). Prints `error: no valid image` if `count < 0`, prints nothing if `count == 0`, and skips any entry whose `sys_image_name()` call returns a non-zero value. |
| `run <name>` | Requires a prefix of `"run "`, at least one byte after the space, and no embedded NUL byte. Calls `sys_program_run()` (SVC 13) with `cmd + 4` (so extra leading spaces such as `"run  foo"` pass `" foo"` to the kernel). On success (`task_id >= 0`), blocks via `sys_program_wait(task_id)` (SVC 14) until the task ends. |

For `run <name>`, negative return values from SVC 13 print an error and return
immediately so the prompt reappears: `-2` prints `error: program not found`,
`-3` prints `error: no free slot`, and any other negative value prints
`error: program cannot be loaded`. While a launched program runs,
SVC 14 holds the shell back without printing `scratch> `; when the program
finishes (or is terminated by the kernel after a recovered fault),
`execute_command()` returns and the outer loop prints the prompt again.
[Kernel loader](svc13-loader.md)

## Code details

### The read–yield–dispatch loop in `shell.c`

This excerpt from `shell_main()` sits inside the outer loop where `buffer[32]`
and `length = 0` have just been initialized. [Input loop](../src/shell.c#L18)

```c
    printf( "scratch> " );

    /* Inner loop: polling to build the input string character by character */
    for ( ;; )
    {
      int c = sys_read();

      /* If no key is pressed, the kernel buffer is empty (returns -1) */
      if ( c == -1 )
      {
        task_yield();
        continue;
      }

      if ( c == '\r' || c == '\n' )
      {
        printf( "\n" );
        buffer[length] = '\0';
        break;
      }
      else if ( length < sizeof( buffer ) - 1 )
      {
        buffer[length] = (char) c;
        length++;
        printf( "%c", (char) c );
      }
    }
    execute_command( buffer, length );
```

Using `task_yield()` instead of a blocking console read keeps the input path
free of interrupt-driven wait queues, at the cost of keeping the shell runnable
on the scheduler while idle at the prompt.

Because the loop only special-cases `-1`, `\r`, and `\n`, it neither edits
previous characters on backspace nor strips `'\0'` bytes. Forwarding
`length` explicitly lets the parser inspect the exact byte count received
rather than trusting `strlen()`. On a 35-byte line, the last four
bytes are neither written nor echoed, so the user sees the 31-byte cap directly
on the terminal without an extra error message. Treating `\r` and `\n`
independently also means a `\r\n` sequence closes the command on `\r` and
leaves `\n` for the next iteration, where it is executed as a zero-byte line
and prints `error: unknown command`.

### Parsing, launching, and waiting in `parser.c`

This branch handles `run <name>` inside `execute_command()`, relying on the
`parser.h` contract that `cmd` holds `cmd_length` input bytes followed by a
NUL terminator. [Command `run`](../src/parser.c#L57)

```c
  else if ( cmd_length > 4 && my_strncmp( cmd, "run ", 4 ) == 0 )
  {
    unsigned int i;
    for ( i = 0; i < cmd_length; i++ )
      if ( cmd[i] == '\0' )
        break;

    if ( i != cmd_length )
    {
      printf( "error: unknown command\n" );
    }
    else
    {
      /* The program name starts immediately after "run " (index 4) */
      const char *program_name = cmd + 4;

      /* Ask the kernel (SVC 13) to load and start the requested program */
      int task_id = sys_program_run( program_name );

      /* Handle specific kernel error codes */
      if ( task_id == -2 )
      {
        printf( "error: program not found\n" );
      }
      else if ( task_id == -3 )
      {
        printf( "error: no free slot\n" );
      }
      else if ( task_id < 0 )
      {
        /* Catch-all for any other negative value */
        printf( "error: program cannot be loaded\n" );
      }
      else
      {
        /* Ask the kernel (SVC 14) to block the shell until the task ends */
        sys_program_wait( task_id );
      }
    }
  }
```

Because `my_strncmp()` stops at the first `'\0'`, it already rejects embedded
NUL bytes inside fixed prefixes such as `"help"`, `"ls"`, or `"run "`, but it
never looks past index 3. The explicit scan closes that gap: for
`"run \0demo"` (`cmd_length` 9), the loop stops at index 4 (`i != cmd_length`)
so SVC 13 never receives a truncated empty name.

Slicing with `cmd + 4` avoids allocating or copying a second buffer, assuming
the caller kept the trailing terminator promised by `parser.h`.
Character rules, name-length checks, and ELF validation stay on the kernel
side behind SVC 13 instead of being duplicated in user space, which is also
why the catch-all negative branch collapses every failure other than `-2` and
`-3`. Finally, waiting switches model between the two sides of the
shell: keyboard input polls in user space, whereas execution delegates blocking
to the kernel through SVC 14 so the shell never polls task status.

### Buffer reuse in `ls` and linker-driven configuration

In the `ls` branch of `parser.c`, `name_buffer[16]` is allocated once outside
the loop and passed to `sys_image_name()` together with
`sizeof(name_buffer)`. Gating `printf()` on `result == 0` keeps that
reuse safe without zeroing the buffer each turn, avoiding uninitialized stack
bytes on index `0` or stale names on later failed lookups.

In `shell.c`, `task_project_configure()` avoids hardcoding addresses by
declaring the six linker-script symbols as `extern uint32_t name[];`, so each
symbol decays directly to its address without `&`. The `(uint32_t)`
casts on `_shell_part_start` and `_shell_part_end` match integer boundary
parameters while the remaining symbols stay pointers.