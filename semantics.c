#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#include <math.h>
#include "semantics.h"

SymbolTable *global_table = NULL;
SymbolTable *current_local_table = NULL;
SymbolTable *all_tables_head = NULL;
SymbolTable *all_tables_tail = NULL;

extern int semantic_errors;

void add_table(SymbolTable *table) {
    if (!all_tables_head) {
        all_tables_head = table;
        all_tables_tail = table;
    } else {
        all_tables_tail->next = table;
        all_tables_tail = table;
    }
}

const char* get_op_string(char *category) {
    if (!category) return "";
    if (strcmp(category, "Add") == 0 || strcmp(category, "Plus") == 0) return "+";
    if (strcmp(category, "Sub") == 0 || strcmp(category, "Minus") == 0) return "-";
    if (strcmp(category, "Mul") == 0) return "*";
    if (strcmp(category, "Div") == 0) return "/";
    if (strcmp(category, "Mod") == 0) return "%";
    if (strcmp(category, "Assign") == 0) return "=";
    if (strcmp(category, "Eq") == 0) return "==";
    if (strcmp(category, "Ne") == 0) return "!=";
    if (strcmp(category, "Lt") == 0) return "<";
    if (strcmp(category, "Gt") == 0) return ">";
    if (strcmp(category, "Le") == 0) return "<=";
    if (strcmp(category, "Ge") == 0) return ">=";
    if (strcmp(category, "And") == 0) return "&&";
    if (strcmp(category, "Or") == 0) return "||";
    if (strcmp(category, "Xor") == 0) return "^";
    if (strcmp(category, "Not") == 0) return "!";
    if (strcmp(category, "Lshift") == 0) return "<<";
    if (strcmp(category, "Rshift") == 0) return ">>";
    return category;
}

Symbol* search_variable(SymbolTable *table, char *name) {
    if (!table) return NULL;
    Symbol *curr = table->first_symbol;
    while (curr) {
        if (strcmp(curr->name, name) == 0 && curr->param_types == NULL) return curr;
        curr = curr->next;
    }
    return NULL;
}

Symbol* search_method_by_name(SymbolTable *table, char *name) {
    if (!table) return NULL;
    Symbol *curr = table->first_symbol;
    while (curr) {
        if (strcmp(curr->name, name) == 0 && curr->param_types != NULL) return curr;
        curr = curr->next;
    }
    return NULL;
}

Symbol* search_method_exact(SymbolTable *table, char *name, char *sig) {
    if (!table) return NULL;
    Symbol *curr = table->first_symbol;
    while (curr) {
        if (strcmp(curr->name, name) == 0 && curr->param_types != NULL && strcmp(curr->param_types, sig) == 0) {
            return curr;
        }
        curr = curr->next;
    }
    return NULL;
}

Symbol* search_method_compatible(SymbolTable *table, char *name, Node *args_node) {
    Symbol *best_match = NULL;
    int match_count = 0;
    
    ExprType arg_types[256];
    int arg_count = 0;
    Node *arg = args_node;
    while(arg && arg_count < 256) {
        arg_types[arg_count++] = arg->type;
        arg = arg->sibling;
    }
    
    Symbol *curr = table->first_symbol;
    while (curr) {
        if (strcmp(curr->name, name) == 0 && curr->param_types != NULL) {
            int p_count = 0;
            ExprType p_types[256];
            char *p_sig = strdup(curr->param_types);
            char *tok = strtok(p_sig, "(,)");
            while(tok && p_count < 256) {
                if(strcmp(tok, "int")==0) p_types[p_count++] = TYPE_INT;
                else if(strcmp(tok, "double")==0) p_types[p_count++] = TYPE_DOUBLE;
                else if(strcmp(tok, "boolean")==0) p_types[p_count++] = TYPE_BOOLEAN;
                else if(strcmp(tok, "String[]")==0) p_types[p_count++] = TYPE_STRING_ARRAY;
                tok = strtok(NULL, "(,)");
            }
            free(p_sig);
            
            if (p_count == arg_count) {
                int compatible = 1;
                for(int i=0; i<arg_count; i++) {
                    if (arg_types[i] == p_types[i]) continue;
                    if (arg_types[i] == TYPE_INT && p_types[i] == TYPE_DOUBLE) continue;
                    compatible = 0; break;
                }
                if (compatible) {
                    best_match = curr;
                    match_count++;
                }
            }
        }
        curr = curr->next;
    }
    if (match_count == 1) return best_match;
    if (match_count > 1) return (Symbol*)1;
    return NULL;
}

Symbol* insert_symbol(SymbolTable *table, char *name, ExprType type, char *param_types, int is_param) {
    Symbol *new_sym = (Symbol*)malloc(sizeof(Symbol));
    new_sym->name = strdup(name);
    new_sym->type = type;
    new_sym->param_types = param_types ? strdup(param_types) : NULL;
    new_sym->is_param = is_param;
    new_sym->next = NULL;

    if (!table->first_symbol) {
        table->first_symbol = new_sym;
    } else {
        Symbol *curr = table->first_symbol;
        while (curr->next) curr = curr->next;
        curr->next = new_sym;
    }
    return new_sym;
}

ExprType get_type_from_node(Node *type_node) {
    if (!type_node) return TYPE_NONE;
    if (strcmp(type_node->category, "Int") == 0) return TYPE_INT;
    if (strcmp(type_node->category, "Double") == 0) return TYPE_DOUBLE;
    if (strcmp(type_node->category, "Bool") == 0) return TYPE_BOOLEAN;
    if (strcmp(type_node->category, "Void") == 0) return TYPE_VOID;
    if (strcmp(type_node->category, "StringArray") == 0) return TYPE_STRING_ARRAY;
    return TYPE_UNDEF;
}

void check_expression_internal(Node *expr, int is_minus) {
    if (!expr) return;

    Node *child = expr->child;
    while (child) {
        if (strcmp(expr->category, "Call") == 0 && child == expr->child) {
            child = child->sibling;
            continue;
        }
        int pass_minus = 0;
        if (strcmp(expr->category, "Minus") == 0 && child == expr->child) {
            pass_minus = 1;
        }
        check_expression_internal(child, pass_minus);
        child = child->sibling;
    }

    if (strcmp(expr->category, "Natural") == 0) {
        expr->type = TYPE_INT;
        char buffer[2048];
        int j = 0;
        
        for(int i = 0; expr->token[i] && j < 2047; i++) {
            if(expr->token[i] != '_') {
                buffer[j++] = expr->token[i];
            }
        }
        buffer[j] = '\0';
        
        unsigned long long val = 0;
        int overflow = 0;
        
        for(int i = 0; buffer[i]; i++) {
            unsigned long long next_val = val * 10 + (buffer[i] - '0');
            if (next_val < val) {
                overflow = 1;
            }
            val = next_val;
        }
        
        if (overflow || val > 2147483647ULL) {
            printf("Line %d, col %d: Number %s out of bounds\n", expr->line, expr->col, expr->token);
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Decimal") == 0) {
        expr->type = TYPE_DOUBLE;
        char buffer[2048];
        int j = 0;
        for(int i=0; expr->token[i] && j < 2047; i++) {
            if(expr->token[i] != '_') buffer[j++] = expr->token[i];
        }
        buffer[j] = '\0';
        
        errno = 0;
        double val = strtod(buffer, NULL);
        
        int has_nonzero = 0;
        for(int i=0; buffer[i]; i++) {
            if (buffer[i] == 'e' || buffer[i] == 'E') break;
            if(buffer[i] >= '1' && buffer[i] <= '9') { has_nonzero = 1; break; }
        }
        
        if (isinf(val) || (val == 0.0 && has_nonzero)) {
            printf("Line %d, col %d: Number %s out of bounds\n", expr->line, expr->col, expr->token);
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "BoolLit") == 0) expr->type = TYPE_BOOLEAN;
    else if (strcmp(expr->category, "StrLit") == 0) expr->type = TYPE_STRING;
    
    else if (strcmp(expr->category, "Identifier") == 0) {
        Symbol *sym = search_variable(current_local_table, expr->token);
        if (!sym) sym = search_variable(global_table, expr->token);
        
        if (sym) {
            expr->type = sym->type;
            if (sym->param_types) expr->param_types = strdup(sym->param_types);
        } else {
            printf("Line %d, col %d: Cannot find symbol %s\n", expr->line, expr->col, expr->token);
            expr->type = TYPE_UNDEF;
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Assign") == 0) {
        Node *id_node = expr->child;
        Node *val_node = id_node->sibling;
        
        expr->type = id_node->type; 
        int valid = 0;
        if (id_node->type != TYPE_UNDEF && val_node->type != TYPE_UNDEF) {
            if (id_node->type == TYPE_BOOLEAN && val_node->type == TYPE_BOOLEAN) valid = 1;
            else if (id_node->type == TYPE_INT && val_node->type == TYPE_INT) valid = 1;
            else if (id_node->type == TYPE_DOUBLE && (val_node->type == TYPE_DOUBLE || val_node->type == TYPE_INT)) valid = 1;
        }
        
        if (!valid) {
            printf("Line %d, col %d: Operator = cannot be applied to types %s, %s\n",
                   expr->line, expr->col, get_type_string(id_node->type), get_type_string(val_node->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Call") == 0) {
        Node *id_node = expr->child;
        char call_sig[1024] = "(";
        Node *arg = id_node->sibling;
        int has_undef = 0;
        
        while (arg) {
            if (arg->type != TYPE_UNDEF) strcat(call_sig, get_type_string(arg->type));
            else { strcat(call_sig, "undef"); has_undef = 1; }
            arg = arg->sibling;
            if (arg) strcat(call_sig, ",");
        }
        strcat(call_sig, ")");

        Symbol *sym = search_method_exact(global_table, id_node->token, call_sig);
        
        if (!sym && !has_undef) {
            sym = search_method_compatible(global_table, id_node->token, id_node->sibling);
            if (sym == (Symbol*)1) { 
                printf("Line %d, col %d: Reference to method %s%s is ambiguous\n", id_node->line, id_node->col, id_node->token, call_sig);
                id_node->type = TYPE_UNDEF;
                expr->type = TYPE_UNDEF;
                semantic_errors++;
                return;
            }
        }
        
        if (sym) {
            id_node->type = sym->type;
            id_node->param_types = strdup(sym->param_types);
            expr->type = sym->type; 
        } else {
            printf("Line %d, col %d: Cannot find symbol %s%s\n", id_node->line, id_node->col, id_node->token, call_sig);
            semantic_errors++;
            id_node->type = TYPE_UNDEF;
            expr->type = TYPE_UNDEF;
        }
    }
    else if (strcmp(expr->category, "Add") == 0 || strcmp(expr->category, "Sub") == 0 ||
             strcmp(expr->category, "Mul") == 0 || strcmp(expr->category, "Div") == 0 ||
             strcmp(expr->category, "Mod") == 0) {
        
        Node *left = expr->child;
        Node *right = left->sibling;
        
        if ((left->type == TYPE_DOUBLE || left->type == TYPE_INT) && 
            (right->type == TYPE_DOUBLE || right->type == TYPE_INT)) {
            if (left->type == TYPE_DOUBLE || right->type == TYPE_DOUBLE) expr->type = TYPE_DOUBLE;
            else expr->type = TYPE_INT;
        } else {
            printf("Line %d, col %d: Operator %s cannot be applied to types %s, %s\n",
                expr->line, expr->col, get_op_string(expr->category), get_type_string(left->type), get_type_string(right->type));
            expr->type = TYPE_UNDEF;
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Eq") == 0 || strcmp(expr->category, "Ne") == 0) {
        Node *left = expr->child;
        Node *right = left->sibling;
        
        expr->type = TYPE_BOOLEAN;
        int valid = 0;
        if (left->type != TYPE_UNDEF && right->type != TYPE_UNDEF) {
            if (left->type == TYPE_BOOLEAN && right->type == TYPE_BOOLEAN) valid = 1;
            else if ((left->type == TYPE_INT || left->type == TYPE_DOUBLE) &&
                     (right->type == TYPE_INT || right->type == TYPE_DOUBLE)) valid = 1;
        }
        
        if (!valid) {
            printf("Line %d, col %d: Operator %s cannot be applied to types %s, %s\n",
                expr->line, expr->col, get_op_string(expr->category), get_type_string(left->type), get_type_string(right->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Lt") == 0 || strcmp(expr->category, "Gt") == 0 ||
             strcmp(expr->category, "Le") == 0 || strcmp(expr->category, "Ge") == 0) {
        Node *left = expr->child;
        Node *right = left->sibling;
        
        expr->type = TYPE_BOOLEAN;
        if ((left->type != TYPE_INT && left->type != TYPE_DOUBLE) || 
            (right->type != TYPE_INT && right->type != TYPE_DOUBLE) ||
            left->type == TYPE_UNDEF || right->type == TYPE_UNDEF) {
            printf("Line %d, col %d: Operator %s cannot be applied to types %s, %s\n",
                expr->line, expr->col, get_op_string(expr->category), get_type_string(left->type), get_type_string(right->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "And") == 0 || strcmp(expr->category, "Or") == 0) {
        Node *left = expr->child;
        Node *right = left->sibling;
        
        expr->type = TYPE_BOOLEAN;
        if (left->type != TYPE_BOOLEAN || right->type != TYPE_BOOLEAN) {
            printf("Line %d, col %d: Operator %s cannot be applied to types %s, %s\n",
                   expr->line, expr->col, get_op_string(expr->category), get_type_string(left->type), get_type_string(right->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Xor") == 0) {
        Node *left = expr->child;
        Node *right = left->sibling;
        
        if (left->type == TYPE_INT && right->type == TYPE_INT) {
            expr->type = TYPE_INT;
        } else if (left->type == TYPE_BOOLEAN && right->type == TYPE_BOOLEAN) {
            expr->type = TYPE_BOOLEAN;
        } else {
            printf("Line %d, col %d: Operator ^ cannot be applied to types %s, %s\n",
                   expr->line, expr->col, get_type_string(left->type), get_type_string(right->type));
            expr->type = TYPE_UNDEF;
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Lshift") == 0 || strcmp(expr->category, "Rshift") == 0) {
        Node *left = expr->child;
        Node *right = left->sibling;
        

        if (left->type == TYPE_INT && right->type == TYPE_INT) {
            expr->type = TYPE_INT;
        } else {
            printf("Line %d, col %d: Operator %s cannot be applied to types %s, %s\n",
                   expr->line, expr->col, get_op_string(expr->category), 
                   get_type_string(left->type), get_type_string(right->type));
            expr->type = TYPE_UNDEF;
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Not") == 0) {
        Node *child = expr->child;
        expr->type = TYPE_BOOLEAN;
        
        if (child->type != TYPE_BOOLEAN) {
            printf("Line %d, col %d: Operator ! cannot be applied to type %s\n",
                   expr->line, expr->col, get_type_string(child->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Minus") == 0 || strcmp(expr->category, "Plus") == 0) {
        Node *child = expr->child;
        
        if (child->type == TYPE_INT || child->type == TYPE_DOUBLE) {
            expr->type = child->type;
        } else {
            printf("Line %d, col %d: Operator %s cannot be applied to type %s\n",
                   expr->line, expr->col, get_op_string(expr->category), get_type_string(child->type));
            expr->type = TYPE_UNDEF;
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Length") == 0) {
        Node *child = expr->child;
        expr->type = TYPE_INT;
        
        if (child->type != TYPE_STRING_ARRAY) {
            printf("Line %d, col %d: Operator .length cannot be applied to type %s\n",
                   expr->line, expr->col, get_type_string(child->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "ParseArgs") == 0) {
        Node *id_node = expr->child;
        Node *expr_node = id_node->sibling;
        
        expr->type = TYPE_INT;
        if (id_node->type != TYPE_STRING_ARRAY || expr_node->type != TYPE_INT) {
            printf("Line %d, col %d: Operator Integer.parseInt cannot be applied to types %s, %s\n",
                   expr->line, expr->col, get_type_string(id_node->type), get_type_string(expr_node->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "If") == 0 || strcmp(expr->category, "While") == 0) {
        Node *condition = expr->child;
        
        if (condition->type != TYPE_BOOLEAN) {
            printf("Line %d, col %d: Incompatible type %s in %s statement\n", 
                condition->line, condition->col, get_type_string(condition->type), 
                strcmp(expr->category, "If") == 0 ? "if" : "while");
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Print") == 0) {
        Node *to_print = expr->child;
        
        if (to_print->type == TYPE_STRING_ARRAY || to_print->type == TYPE_VOID || to_print->type == TYPE_UNDEF) {
            printf("Line %d, col %d: Incompatible type %s in System.out.print statement\n", 
                to_print->line, to_print->col, get_type_string(to_print->type));
            semantic_errors++;
        }
    }
    else if (strcmp(expr->category, "Return") == 0) {
        Node *ret_val = expr->child;
        Symbol *ret_sym = search_variable(current_local_table, "return");
        ExprType expected_type = ret_sym ? ret_sym->type : TYPE_NONE;

        if (expected_type == TYPE_VOID) {
            if (ret_val != NULL) {
                printf("Line %d, col %d: Incompatible type %s in return statement\n", 
                    ret_val->line, ret_val->col, get_type_string(ret_val->type));
                semantic_errors++;
            }
        } else {
            if (ret_val == NULL) {
                printf("Line %d, col %d: Incompatible type void in return statement\n", 
                    expr->line, expr->col);
                semantic_errors++;
            } else {
                ExprType actual_type = ret_val->type;
                if (expected_type != actual_type && !(expected_type == TYPE_DOUBLE && actual_type == TYPE_INT)) {
                    printf("Line %d, col %d: Incompatible type %s in return statement\n", 
                        ret_val->line, ret_val->col, get_type_string(actual_type));
                    semantic_errors++;
                }
            }
        }
    }
}

void check_expression(Node *expr) {
    check_expression_internal(expr, 0);
}

void build_signature(Node *params_node, char *sig) {
    strcpy(sig, "(");
    Node *param_iter = params_node->child;
    while (param_iter) {
        Node *p_type = param_iter->child;
        if (strcmp(p_type->category, "StringArray") == 0) strcat(sig, "String[]");
        else if (strcmp(p_type->category, "Int") == 0) strcat(sig, "int");
        else if (strcmp(p_type->category, "Double") == 0) strcat(sig, "double");
        else if (strcmp(p_type->category, "Bool") == 0) strcat(sig, "boolean");

        param_iter = param_iter->sibling;
        if (param_iter) strcat(sig, ",");
    }
    strcat(sig, ")");
}

SymbolTable* check_method_header(Node *method_node, char *param_sig, int attach_table) {
    Node *header = method_node->child;
    Node *return_type_node = header->child;
    Node *id_node = return_type_node->sibling;
    Node *params_node = id_node->sibling;

    SymbolTable *local_table = (SymbolTable*)malloc(sizeof(SymbolTable));
    local_table->name = strdup(id_node->token);
    local_table->method_signature = strdup(param_sig);
    local_table->first_symbol = NULL;
    local_table->next = NULL;
    
    if (attach_table) {
        add_table(local_table);
    }

    ExprType return_type = get_type_from_node(return_type_node);
    insert_symbol(local_table, "return", return_type, NULL, 0);

    Node *param = params_node->child;
    while (param) {
        Node *p_type = param->child;
        Node *p_id = p_type->sibling;
        
        if (strcmp(p_id->token, "_") == 0) {
            printf("Line %d, col %d: Symbol %s is reserved\n", p_id->line, p_id->col, p_id->token);
            semantic_errors++;
        } else if (search_variable(local_table, p_id->token)) {
            printf("Line %d, col %d: Symbol %s already defined\n", p_id->line, p_id->col, p_id->token);
            semantic_errors++;
        } else {
            insert_symbol(local_table, p_id->token, get_type_from_node(p_type), NULL, 1);
        }
        param = param->sibling;
    }
    
    return local_table;
}

void check_method_statements(Node *method_node, SymbolTable *local_table) {
    current_local_table = local_table;
    
    Node *header = method_node->child;
    Node *body = header->sibling;
    Node *stmt = body->child;
    while (stmt) {
        if (strcmp(stmt->category, "VarDecl") == 0) {
            Node *v_type = stmt->child;
            Node *v_id = v_type->sibling;
            while (v_id) {
                if (strcmp(v_id->token, "_") == 0) {
                    printf("Line %d, col %d: Symbol %s is reserved\n", v_id->line, v_id->col, v_id->token);
                    semantic_errors++;
                } else if (search_variable(current_local_table, v_id->token)) {
                     printf("Line %d, col %d: Symbol %s already defined\n", v_id->line, v_id->col, v_id->token);
                     semantic_errors++;
                } else {
                     insert_symbol(current_local_table, v_id->token, get_type_from_node(v_type), NULL, 0);
                }
                v_id = v_id->sibling;
            }
        } else {
            check_expression(stmt);
        }
        stmt = stmt->sibling;
    }
}

static int method_is_dup(Node *first_decl, Node *decl, const char *name, const char *sig) {
    Node *prev = first_decl;
    while (prev != decl) {
        if (strcmp(prev->category, "MethodDecl") == 0) {
            Node *p_id = prev->child->child->sibling;
            if (strcmp(p_id->token, name) == 0) {
                char p_sig[1024];
                build_signature(p_id->sibling, p_sig);
                if (strcmp(sig, p_sig) == 0) return 1;
            }
        }
        prev = prev->sibling;
    }
    return 0;
}

void check_program(Node *program) {
    Node *id_node = program->child;

    global_table = (SymbolTable*)malloc(sizeof(SymbolTable));
    global_table->name = strdup(id_node->token);
    global_table->method_signature = NULL;
    global_table->first_symbol = NULL;
    global_table->next = NULL;
    add_table(global_table);

    Node *first_decl = id_node->sibling;

    int method_count = 0;
    Node *d = first_decl;
    while(d) {
        if (strcmp(d->category, "MethodDecl") == 0) method_count++;
        d = d->sibling;
    }
    SymbolTable **method_tables = (SymbolTable**)malloc(sizeof(SymbolTable*) * (method_count + 1));
    int method_idx = 0;

    Node *decl = first_decl;
    while (decl) {
        if (strcmp(decl->category, "MethodDecl") == 0) {
            Node *header        = decl->child;
            Node *ret_type_node = header->child;
            Node *m_id_node     = ret_type_node->sibling;
            Node *params_node   = m_id_node->sibling;

            char sig[1024];
            build_signature(params_node, sig);

            if (strcmp(m_id_node->token, "_") != 0) {
                if (search_method_exact(global_table, m_id_node->token, sig) == NULL) {
                    insert_symbol(global_table, m_id_node->token,
                                  get_type_from_node(ret_type_node), sig, 0);
                }
            }
        } else if (strcmp(decl->category, "FieldDecl") == 0) {
            Node *f_type = decl->child;
            Node *f_id   = f_type->sibling;
            while (f_id) {
                if (strcmp(f_id->token, "_") != 0) {
                    if (search_variable(global_table, f_id->token) == NULL) {
                        insert_symbol(global_table, f_id->token,
                                      get_type_from_node(f_type), NULL, 0);
                    }
                }
                f_id = f_id->sibling;
            }
        }
        decl = decl->sibling;
    }

    decl = first_decl;
    while (decl) {
        if (strcmp(decl->category, "MethodDecl") == 0) {
            Node *m_id_node = decl->child->child->sibling;
            char sig[1024];
            build_signature(m_id_node->sibling, sig);

            int is_reserved = (strcmp(m_id_node->token, "_") == 0);
            int is_dup = (!is_reserved && method_is_dup(first_decl, decl, m_id_node->token, sig));
            int attach = (!is_reserved && !is_dup);

            method_tables[method_idx++] = check_method_header(decl, sig, attach);

            if (is_reserved) {
                printf("Line %d, col %d: Symbol %s is reserved\n",
                       m_id_node->line, m_id_node->col, m_id_node->token);
                semantic_errors++;
            } else if (is_dup) {
                printf("Line %d, col %d: Symbol %s%s already defined\n",
                       m_id_node->line, m_id_node->col, m_id_node->token, sig);
                semantic_errors++;
            }

        } else if (strcmp(decl->category, "FieldDecl") == 0) {
            Node *f_id = decl->child->sibling;
            while (f_id) {
                if (strcmp(f_id->token, "_") == 0) {
                    printf("Line %d, col %d: Symbol %s is reserved\n",
                           f_id->line, f_id->col, f_id->token);
                    semantic_errors++;
                } else {
                    int is_dup = 0;
                    Node *prev = first_decl;
                    while (prev != decl) {
                        if (strcmp(prev->category, "FieldDecl") == 0) {
                            Node *p_id = prev->child->sibling;
                            while (p_id) {
                                if (strcmp(p_id->token, f_id->token) == 0) {
                                    is_dup = 1; break;
                                }
                                p_id = p_id->sibling;
                            }
                        }
                        if (is_dup) break;
                        prev = prev->sibling;
                    }
                    if (is_dup) {
                        printf("Line %d, col %d: Symbol %s already defined\n",
                               f_id->line, f_id->col, f_id->token);
                        semantic_errors++;
                    }
                }
                f_id = f_id->sibling;
            }
        }
        decl = decl->sibling;
    }

    int current_method = 0;
    decl = first_decl;
    while (decl) {
        if (strcmp(decl->category, "MethodDecl") == 0) {
            Node *m_id_node = decl->child->child->sibling;
            char sig[1024];
            build_signature(m_id_node->sibling, sig);

            int is_reserved = (strcmp(m_id_node->token, "_") == 0);
            int is_dup = (!is_reserved && method_is_dup(first_decl, decl, m_id_node->token, sig));

            if (!is_dup && !is_reserved) {
                check_method_statements(decl, method_tables[current_method]);
            }
            current_method++;
        }
        decl = decl->sibling;
    }

    free(method_tables);
}

void print_symbol_tables() {
    SymbolTable *curr_tb = all_tables_head;
    while (curr_tb) {
        if (curr_tb == all_tables_head) {
            printf("===== Class %s Symbol Table =====\n", curr_tb->name);
        } else {
            printf("\n===== Method %s%s Symbol Table =====\n", curr_tb->name, curr_tb->method_signature ? curr_tb->method_signature : "()");
        }
        
        Symbol *sym = curr_tb->first_symbol;
        while (sym) {
            printf("%s\t", sym->name);
            if (sym->param_types) {
                printf("%s\t", sym->param_types);
            } else {
                printf("\t");
            }
            printf("%s", get_type_string(sym->type));
            if (sym->is_param) {
                printf("\tparam");
            }
            printf("\n");
            sym = sym->next;
        }
        curr_tb = curr_tb->next;
    }
    
    if (all_tables_head != NULL) {
        printf("\n"); 
    }
}