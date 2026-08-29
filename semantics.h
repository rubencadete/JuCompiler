#ifndef SEMANTICS_H
#define SEMANTICS_H

#include "ast.h"

typedef struct symbol {
    char *name;
    ExprType type;
    char *param_types;
    int is_param;
    struct symbol *next;
} Symbol;

typedef struct symbol_table {
    char *name;
    char *method_signature;
    Symbol *first_symbol;
    struct symbol_table *next;
} SymbolTable;

void check_program(Node *program);
void print_symbol_tables();

#endif