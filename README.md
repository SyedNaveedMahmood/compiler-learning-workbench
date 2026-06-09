# Compiler Learning Workbench

A self-contained compiler for a focused C-like teaching language, paired with
an interactive browser workbench that visualizes each compilation stage.

The compiler implements its own lexer, recursive-descent parser, typed AST,
scope-aware semantic analyzer, and code generator. Valid programs are lowered
to portable C and compiled locally with GCC into native executables or
assembly.

> This project implements a documented teaching-language subset. It is not a
> full ISO C compiler.

## Highlights

- Native C++17 compiler frontend with no Flex/Bison runtime dependency
- Location-aware lexer and recursive-descent parser
- Typed abstract syntax tree and nested lexical scopes
- Semantic diagnostics for declarations, calls, arrays, returns, and operators
- Portable C backend plus native executable and x86-64 assembly generation
- Machine-readable compiler inspection mode
- Interactive visualization of tokens, AST, symbols, diagnostics, codegen, and
  execution
- Regression coverage for valid programs and expected compiler failures

## Visual Workbench

The local web application turns the compiler into a guided learning tool:

1. **Source**: inspect source locations and program metrics
2. **Lexing**: explore the color-coded token stream
3. **Parsing**: expand and collapse the abstract syntax tree
4. **Semantics**: inspect scopes, symbols, inferred types, and diagnostics
5. **Code generation**: compare generated C with native assembly
6. **Execution**: view stdout, process status, and runtime

Launch it with:

```bash
make ui
```

Then open [http://127.0.0.1:8000](http://127.0.0.1:8000).

The workbench runs submitted programs locally. It should not be exposed to
untrusted networks.

## Requirements

- Linux or another Unix-like environment
- A C++17 compiler such as `g++`
- GCC for native backend compilation
- Python 3.10 or newer for the visual workbench
- Bash for the regression script

Flex and Bison are not required. The original assignment implementation is
preserved in `legacy/` for reference only.

## Build

```bash
make
```

This creates the `compiler` executable in the project root.

## Compiler Usage

Compile and run a program:

```bash
./compiler -o program examples/language_features.c
./program
```

Emit assembly:

```bash
./compiler -S -o program.s examples/language_features.c
```

Keep the generated C backend input:

```bash
./compiler --emit-c generated.c -o program examples/language_features.c
```

Perform semantic checking without code generation:

```bash
./compiler --check examples/language_features.c
```

Inspect compiler stages as JSON:

```bash
./compiler --inspect-json examples/language_features.c
```

Run `./compiler --help` for the complete CLI reference.

## Supported Language

- Scalar types: `char`, `int`, `float`, `double`, and `void`
- Global and local variables
- Fixed-size one-dimensional arrays
- Function declarations, definitions, calls, and recursion
- Nested block and parameter scopes
- `if`/`else`, `while`, `do`/`while`, and `for`
- `switch`, `case`, `default`, `break`, and `continue`
- Assignment, arithmetic, remainder, comparison, and logical operators
- Prefix and postfix `++` and `--`
- Return, empty, and expression statements
- Line and block comments
- `printf(expression);` and `println(expression);`

Semantic analysis checks:

- Duplicate and undeclared symbols
- Function declarations, definitions, argument counts, and argument types
- Array/scalar usage and integer array indices
- Modifiable lvalues
- Return-value compatibility
- Numeric operator requirements and conversion warnings
- Loop and switch context for `break` and `continue`
- Duplicate and nonconstant case labels
- Required `int main()` entry point

Unsupported ISO C features include pointers, structures, unions, strings,
multidimensional arrays, array parameters, casts, compound assignments,
preprocessor directives, and the ternary operator.

## Tests

Run the complete suite:

```bash
make test
```

The suite validates:

- Native output from representative programs
- Functions, recursion, globals, arrays, and nested scopes
- Integer and floating-point expressions
- All supported control-flow constructs
- Generated C and native assembly
- Compiler diagnostics for invalid source
- Source-overwrite protection
- Visual workbench analysis and execution APIs

## Project Structure

```text
.
├── src/compiler.cpp             # Compiler frontend, semantics, and driver
├── web/
│   ├── server.py                # Local analysis and execution server
│   └── static/                  # Browser workbench
├── examples/                    # Runnable source examples
├── tests/
│   ├── cases/                   # Valid and invalid compiler fixtures
│   ├── run_tests.sh             # End-to-end test runner
│   └── test_workbench.py        # Workbench API integration tests
├── legacy/                      # Original Flex/Bison implementation
├── Makefile
└── build.sh
```

## Convenience Script

Build and test:

```bash
./build.sh
```

Compile a source file:

```bash
./build.sh examples/language_features.c program
```

Launch the workbench:

```bash
./build.sh --ui
```

## Design Notes

The active compiler is intentionally self-contained. Its frontend produces a
typed AST, while the backend emits C with isolated user identifiers before
invoking GCC. This keeps generated output inspectable and makes the compiler
pipeline practical to teach and debug.

Diagnostics use the format:

```text
file:line:column: severity: message
```

Exit status `1` represents source-language errors. Exit status `2` represents
command-line or filesystem errors.
