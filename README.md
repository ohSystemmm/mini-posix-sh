# mini-posix-sh (`msh`)

A simple POSIX-style shell written in C++17 using standard POSIX process, pipe, file descriptor, glob, and job-control APIs.

## Features

- **Interactive & non-interactive execution**
  - Interactive REPL with `cwd$ ` prompt (shortening `$HOME` to `~`) and `>` continuation prompt for trailing `\`
  - `-c "<command>"` single-command execution
  - Script file execution (`msh script.sh`) and piped `stdin`
- **Lexing, Quoting & Expansion**
  - Single quotes (`'...'`), double quotes (`"..."`), and backslash escapes (`\`)
  - `#` comments
  - Variable expansion (`$VAR`, `${VAR}`, `$?`, `$$`) and `~` / `~/...` expansion
  - Unquoted whitespace field splitting and POSIX `glob()` wildcard expansion (`*`, `?`, `[...]`)
- **Pipelines, Redirections & Connectors**
  - Multi-stage pipelines (`cmd1 | cmd2 | cmd3`)
  - Input/output/fd redirections (`<`, `>`, `>>`, `2>`, `2>>`, `2>&1`, `[fd]<`, `[fd]>`)
  - Command lists with `;`, `&&`, and `||` (left-associative short-circuiting)
  - Background execution (`&`)
- **Builtins & Job Control**
  - `cd [dir | -]`, `pwd`, `echo [-n]`, `export`, `unset`, `type`, `jobs`, `fg`, `bg`, `exit`, `help`, `true`, `false`, `:`
  - Process groups (`setpgid`), terminal foreground handoff (`tcsetpgrp`), and signal handling (`SIGINT`, `SIGTSTP`, `SIGTTIN`, `SIGTTOU`)

## Building

Requires a POSIX environment (Linux, macOS, WSL, BSD) and a C++17 compiler.

### Using Make

```sh
make
./build/debug/msh
```

Release build:

```sh
make release
./build/release/msh
```

### Using CMake

```sh
cmake -B build
cmake --build build
./build/msh
```

## Running Tests

```sh
make test
```