# JuCompiler - Compiler for the Juc Language

## Overview

JuCompiler is a compiler for **Juc**, a simplified Java-like language, developed as part of a Compilers course project. It implements the full pipeline of a real compiler: lexical analysis, syntax analysis, semantic analysis, and code generation, producing **LLVM IR** as output.

The compiler is built with **Flex** (lexer) and **Bison/Yacc** (LALR(1) parser), and is written in C.

---

## Features

- Custom **LALR(1) grammar** derived from an EBNF specification, with full operator precedence and associativity rules
- **Dangling-else** resolution using precedence tokens, matching standard Java semantics
- **Abstract Syntax Tree (AST)** built with a child-sibling linked list representation
- **Symbol table** with scoped method/field resolution
- **Three-pass semantic analysis**:
  1. Collects method signatures for forward references
  2. Registers class fields and detects duplicate global names
  3. Type-checks method bodies and resolves local declarations
- Type compatibility resolution with **widening** (`int` → `double`)
- **Syntax error recovery** rules for field declarations, statements, method invocations, and parenthesized expressions
- **Code generation to LLVM IR**:
  - `boolean`, `int`, `double` mapped to `i1`, `i32`, `double`
  - Stack allocation (`alloca`) for locals, with `load`/`store` access
  - Control flow (`if`/`while`) compiled to basic blocks with conditional branches
  - `System.out.print` mapped to `printf` calls
  - `Integer.parseInt` mapped to `atoi`
  - Automatic `sitofp` insertion for type widening

---

## Project Structure

| File | Description |
|---|---|
| `jucompiler.l` | Flex lexer: tokenizes the Juc source |
| `jucompiler.y` | Bison grammar: builds the AST, entry point (`main`) |
| `ast.c` / `ast.h` | AST node definitions and tree operations |
| `semantics.c` / `semantics.h` | Three-pass semantic analysis and symbol tables |
| `codegen.c` / `codegen.h` | LLVM IR code generation |

---

## Build

Requires `flex`, `bison`, and `gcc`.

```bash
bison -d jucompiler.y
flex jucompiler.l
gcc -o jucompiler y.tab.c lex.yy.c ast.c semantics.c codegen.c -ll -ly
```

## Usage

```bash
./jucompiler [flags] < source.juc
```

Available flags:

| Flag | Description |
|---|---|
| `-l` | Print lexical tokens only |
| `-t` | Print the resulting AST |
| `-e1` | Run lexical analysis only, stop |
| `-e2` | Stop after syntax analysis |
| `-s` | Print symbol tables and AST after semantic analysis |
| *(none)* | Full pipeline: parse, semantic check, emit LLVM IR |

---

## Technical Highlights

- Precedence directives (`%left`, `%right`, `%nonassoc`) ordered from `ASSIGN` (right-associative) through logical, relational, shift, additive, and multiplicative operators, up to unary operators (highest precedence)
- EBNF repetition (`{...}`) and optional (`[...]`) constructs converted into left-recursive grammar productions
- Multiple variable declarations (`int a, b;`) expanded into individual `VarDecl`/`FieldDecl` nodes via `insert_type_to_decls`
- `Expr` split from `OpExpr` to isolate right-associative assignment from other binary expressions
- Method overload resolution: exact match first, then widening compatibility, with ambiguity reporting

---

## Academic Context

Developed for the Compilers course (2025/2026), by:
- João Almeida
- Rúben Cadete

The goal was to implement a complete compiler pipeline — from lexical analysis to LLVM IR generation — while handling real-world grammar ambiguities, semantic type checking, and error recovery.
