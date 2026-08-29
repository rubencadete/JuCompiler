#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"

extern int flag_s;

Node *new_node(char *category, char *token, int line, int col) {
    Node *n = (Node *)malloc(sizeof(Node));
    n->category = category ? strdup(category) : NULL;
    n->token = token ? strdup(token) : NULL;
    n->line = line;
    n->col = col;
    n->type = TYPE_NONE;
    n->param_types = NULL;
    n->child = NULL;
    n->sibling = NULL;
    return n;
}

void add_child(Node *parent, Node *child) {
    if (!parent || !child) return;
    if (parent->child == NULL) {
        parent->child = child;
    } else {
        add_sibling(parent->child, child);
    }
}

void add_sibling(Node *node, Node *sibling) {
    if (!node || !sibling) return;
    Node *curr = node;
    while (curr->sibling != NULL) {
        curr = curr->sibling;
    }
    curr->sibling = sibling;
}

Node *insert_type_to_decls(Node *type_node, Node *decl_list, const char *decl_category) {
    Node *first = NULL;
    Node *curr_decl = NULL;
    Node *curr_id = decl_list;
    
    while (curr_id != NULL) {
        Node *next_id = curr_id->sibling;
        curr_id->sibling = NULL;
        
        Node *new_decl = new_node((char*)decl_category, NULL, curr_id->line, curr_id->col);
        Node *type_copy = new_node(type_node->category, type_node->token, type_node->line, type_node->col);
        
        add_child(new_decl, type_copy);
        add_child(new_decl, curr_id);
        
        if (first == NULL) {
            first = new_decl;
            curr_decl = new_decl;
        } else {
            curr_decl->sibling = new_decl;
            curr_decl = new_decl;
        }
        
        curr_id = next_id;
    }
    free_ast(type_node);
    return first;
}

const char* get_type_string(ExprType type) {
    switch (type) {
        case TYPE_INT: return "int";
        case TYPE_DOUBLE: return "double";
        case TYPE_BOOLEAN: return "boolean";
        case TYPE_STRING_ARRAY: return "String[]";
        case TYPE_STRING: return "String";
        case TYPE_VOID: return "void";
        case TYPE_UNDEF: return "undef";
        default: return "";
    }
}

void print_ast(Node *node, int depth) {
    if (!node) return;
    for (int i = 0; i < depth; i++) {
        printf("..");
    }
    
    if (node->token != NULL) {
        printf("%s(%s)", node->category, node->token);
    } else {
        printf("%s", node->category);
    }

    if (flag_s && node->type != TYPE_NONE) {
        if (node->param_types != NULL && strcmp(node->category, "Identifier") == 0) {
            printf(" - %s", node->param_types);
        } else {
            printf(" - %s", get_type_string(node->type));
        }
    }
    printf("\n");

    print_ast(node->child, depth + 1);
    print_ast(node->sibling, depth);
}

void free_ast(Node *node) {
    if (!node) return;
    free_ast(node->child);
    free_ast(node->sibling);
    if (node->category) free(node->category);
    if (node->token) free(node->token);
    if (node->param_types) free(node->param_types);
    free(node);
}