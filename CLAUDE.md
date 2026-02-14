# CLAUDE.md

This file provides guidance to Claude Code (claude.ai/code) when working with code in this repository.

## Project Overview

KoMir is a compiler for the Russian-language educational algorithmic language КуМир (KuMir), built in C11 using the LLVM C API. It compiles `.km` source files through a standard pipeline: lexer → parser → AST → semantic analysis → LLVM IR code generation → executable.

## Build Commands

```bash
make              # Build the komirc compiler
make clean        # Remove build artifacts
make test         # Run all tests (compiles each tests/*.km to LLVM IR)
make run          # Build and execute examples/hello.km
make emit-ir      # Generate LLVM IR for examples/hello.km
make help         # Show all targets
```

**Requirements:** C11 compiler (GCC/Clang), LLVM 15+ dev files (`llvm-18-dev` on Ubuntu/Debian), GNU Make.

### Compiler Usage

```bash
./komirc program.km                    # Compile to executable (a.out)
./komirc program.km -o output          # Compile with named output
./komirc program.km --emit-ir          # Emit LLVM IR (.ll)
./komirc program.km --emit-asm         # Emit assembly (.s)
./komirc program.km --emit-bc          # Emit bitcode (.bc)
./komirc program.km --emit-obj         # Emit object file (.o)
./komirc program.km -O2               # Optimization level (O0-O3)
./komirc program.km --dump-ast         # Debug: print AST
./komirc program.km --dump-tokens      # Debug: print token stream
```

## Architecture

The compiler is ~4,200 lines of C across 7 source files with a clean pipeline:

```
Source (.km) → Lexer → Parser → AST → Semantic Analysis → LLVM Codegen → Executable
```

| Stage | Files | Role |
|-------|-------|------|
| Lexer | `src/lexer.c`, `include/lexer.h` | UTF-8 tokenization with Russian keyword recognition (32 keywords) |
| Parser | `src/parser.c`, `include/parser.h` | Recursive descent with precedence climbing for expressions |
| AST | `src/ast.c`, `include/ast.h` | 22 node types using discriminated unions; dynamic node lists |
| Semantic | `src/semantic.c`, `include/semantic.h` | Type checking, scope resolution via linked-list symbol tables |
| Codegen | `src/codegen.c`, `include/codegen.h` | LLVM IR generation via C API; handles optimization and output formats |
| Runtime | `src/runtime.c` | I/O functions and math wrappers linked into final executables |
| Driver | `src/main.c` | CLI parsing and pipeline orchestration; invokes system `cc` for linking |

**Internal dependency graph:**
- `main.c` imports all headers
- `parser` depends on `lexer` and `ast`
- `semantic` and `codegen` depend on `ast`
- `codegen` uses LLVM C API headers directly

## KuMir Language Quick Reference

The source language uses Russian keywords. Key mappings:

- Types: `цел` (int/i64), `вещ` (float/f64), `лог` (bool), `сим` (char), `лит` (string)
- Functions: `алг [type] Name(params) нач ... кон`
- Control flow: `если/то/иначе/все` (if/then/else/end), `нц пока/кц` (while), `нц для/от/до/шаг/кц` (for)
- I/O: `ввод` (input), `вывод` (output)
- Operators: `и`/`или`/`не` (and/or/not), `да`/`нет` (true/false), `div`/`mod`, `**` (power)
- Parameter modes: `арг` (by value), `рез` (output), `аргрез` (by reference)
- Return: `знач := value`
- Comments: `| comment`

The formal grammar is in `docs/grammar.ebnf`.

## Key Patterns

- **Error handling:** Parser uses panic mode with synchronization; semantic analyzer and codegen track error counts
- **Memory:** Manual malloc/free throughout; `ast_free()` recursively frees the tree
- **Scope:** Nested symbol tables with parent pointers (linked list chains) in both semantic and codegen phases
- **UTF-8:** Manual codepoint decoding in the lexer for multi-byte Cyrillic support
- **LLVM integration:** Uses the LLVM C API exclusively (not C++); type mapping: цел→i64, вещ→double, лог→i1, сим→i8
- **Linking:** Final executables are produced by invoking system `cc` with the compiled object, `runtime.c`, and `-lm`

## Tests

Tests live in `tests/` as `.km` programs. `make test` compiles each to LLVM IR — a test passes if compilation succeeds. Coverage: hello output, arithmetic, floats, for/while loops, if statements, function calls.
