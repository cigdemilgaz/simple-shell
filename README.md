# simple-shell

A lightweight POSIX-style command-line shell written in C (`myshell.c`).

## Features

- **Command Execution:** Resolves executables via `PATH` or direct/relative paths using `fork()` and `execv()`.
- **I/O Redirection:** Supports standard input (`<`), standard output (`>`, `>>`), and standard error (`2>`) redirection.
- **Background Jobs & Job Control:**
  - Run commands in the background with `&`.
  - Bring a background process to the foreground with `fg %<pid>`.
  - Prevents `exit` while background processes are still running.
- **Aliases:**
  - Define an alias: `alias "command" name`
  - List all aliases: `alias -l`
  - Remove an alias: `unalias name`
- **Signal Handling:**
  - The shell ignores `SIGINT` (`^C`), `SIGTSTP` (`^Z`), and `SIGTTOU` while restoring default signal behavior for child processes.
  - Pressing `^Z` on a foreground process terminates its process group and returns control to the shell.
  - Pressing `^D` (EOF) exits the shell.
- **Input Handling:** Supports double-quoted arguments (`"..."`) and normalizes curly quotes (`“` / `”`) to standard ASCII quotes.

## Repository Structure

```text
.
├── myshell.c     # Shell implementation
├── Makefile      # Build and clean targets
├── .gitignore    # Ignored build artifacts
└── README.md     # Project documentation
```

## Build & Run

Using `make`:

```bash
make
./myshell
```

Or compile directly with `gcc`:

```bash
gcc -Wall -Wextra -o myshell myshell.c
./myshell
```

To remove the compiled binary:

```bash
make clean
```

## Usage Examples

```text
myshell: ls -la
myshell: echo "hello world" > out.txt
myshell: cat < out.txt >> log.txt
myshell: sleep 10 &
myshell: fg %12345
myshell: alias "ls -la" ll
myshell: alias -l
myshell: unalias ll
myshell: exit
```