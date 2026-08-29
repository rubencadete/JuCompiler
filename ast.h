#ifndef AST_H
#define AST_H

typedef enum {
    TYPE_NONE, 
    TYPE_INT, 
    TYPE_DOUBLE, 
    TYPE_BOOLEAN, 
    TYPE_STRING_ARRAY, 
    TYPE_STRING,
    TYPE_VOID, 
    TYPE_UNDEF
} ExprType;

typedef struct node {
    char *category;
    char *token;
    int line;
    int col;
    ExprType type;
    char *param_types;
    struct node *child;
    struct node *sibling;
} Node;

Node *new_node(char *category, char *token, int line, int col);
void add_child(Node *parent, Node *child);
void add_sibling(Node *node, Node *sibling);
void print_ast(Node *node, int depth);
void free_ast(Node *node);

// Nova função para corrigir FieldDecl e VarDecl na AST
Node *insert_type_to_decls(Node *type_node, Node *decl_list, const char *decl_category);

const char* get_type_string(ExprType type);

#endif