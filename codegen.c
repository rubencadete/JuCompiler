#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#include <stdint.h>

#include "codegen.h"

extern int semantic_errors;

static int temp_counter = 1;
static int label_counter = 0;
static int string_counter = 0;
static int block_terminated = 0;
static ExprType current_method_ret_type;
static int current_method_is_main = 0;

static ExprType last_expr_type = TYPE_NONE;

static int next_temp() { return temp_counter++; }
static int next_label() { return label_counter++; }

static void emit_dummy_block() {
    int dummy = next_label();
    printf("L_dummy_%d:\n", dummy);
    block_terminated = 0;
}

typedef struct var_map {
    char *name;
    int alloc_reg;
    int is_global;
    ExprType type;
    struct var_map *next;
} VarMap;

typedef struct method_map {
    char *name;
    char *sig; 
    ExprType ret_type;
    struct method_map *next;
} MethodMap;

typedef struct str_lit {
    int id;
    char *original;
    char *llvm_str;
    int length;
    struct str_lit *next;
} StrLit;

static VarMap *current_env = NULL;
static VarMap *global_env = NULL;
static MethodMap *methods_env = NULL;
static StrLit *strings_env = NULL;

static void add_global_var(char *name, ExprType type) {
    VarMap *v = malloc(sizeof(VarMap));
    v->name = strdup(name);
    v->alloc_reg = -1; 
    v->is_global = 1;
    v->type = type;
    v->next = global_env;
    global_env = v;
}

static void add_var(char *name, int reg, ExprType type) {
    VarMap *v = malloc(sizeof(VarMap));
    v->name = strdup(name);
    v->alloc_reg = reg;
    v->is_global = 0;
    v->type = type;
    v->next = current_env;
    current_env = v;
}

static VarMap* get_var(char *name) {
    VarMap *curr = current_env;
    while(curr) {
        if(strcmp(curr->name, name) == 0) return curr;
        curr = curr->next;
    }
    curr = global_env;
    while(curr) {
        if(strcmp(curr->name, name) == 0) return curr;
        curr = curr->next;
    }
    return NULL;
}

static void clear_env() {
    VarMap *curr = current_env;
    while(curr) {
        VarMap *next = curr->next;
        free(curr->name);
        free(curr);
        curr = next;
    }
    current_env = NULL;
}

static const char *llvm_type(ExprType type) {
    switch(type) {
        case TYPE_INT: return "i32";
        case TYPE_BOOLEAN: return "i1";
        case TYPE_DOUBLE: return "double";
        case TYPE_STRING_ARRAY: return "i8**";
        case TYPE_VOID: return "void";
        default: return "i32";
    }
}

static ExprType get_type_from_category(const char *category) {
    if (!category) return TYPE_NONE;
    if (strcmp(category, "Int") == 0) return TYPE_INT;
    if (strcmp(category, "Double") == 0) return TYPE_DOUBLE;
    if (strcmp(category, "Bool") == 0) return TYPE_BOOLEAN;
    if (strcmp(category, "StringArray") == 0) return TYPE_STRING_ARRAY;
    if (strcmp(category, "Void") == 0) return TYPE_VOID;
    return TYPE_NONE;
}

static void get_call_mangled_name(Node *node, char *mangled_name) {
    Node *id_node = node->child;
    strcpy(mangled_name, id_node->token);
    
    char *sig = id_node->param_types ? id_node->param_types : node->param_types;
    int is_main_call = (strcmp(id_node->token, "main") == 0 && sig && strcmp(sig, "String[]") == 0);
    
    if (!is_main_call && sig) {
        for(int i=0; sig[i]; i++) {
            if (strncmp(&sig[i], "int", 3) == 0) { strcat(mangled_name, "_i"); i+=2; }
            else if (strncmp(&sig[i], "double", 6) == 0) { strcat(mangled_name, "_d"); i+=5; }
            else if (strncmp(&sig[i], "boolean", 7) == 0) { strcat(mangled_name, "_b"); i+=6; }
            else if (strncmp(&sig[i], "String[]", 8) == 0) { strcat(mangled_name, "_s"); i+=7; }
        }
    }
}

static void generate_method(Node *method);
static void generate_statement(Node *node);
static int generate_expression(Node *node);

static void scan_var_decls(Node *node) {
    if (!node) return;
    if (strcmp(node->category, "VarDecl") == 0) {
        Node *type_node = node->child;
        ExprType v_actual_type = get_type_from_category(type_node->category);
        Node *id_node = type_node->sibling;
        while(id_node) {
            int ptr_reg = next_temp();
            printf("  %%%d = alloca %s\n", ptr_reg, llvm_type(v_actual_type));
            add_var(id_node->token, ptr_reg, v_actual_type);
            id_node = id_node->sibling;
        }
    } else if (strcmp(node->category, "MethodDecl") != 0) {
        scan_var_decls(node->child);
    }
    scan_var_decls(node->sibling);
}

static void register_string(char *token) {
    StrLit *s = malloc(sizeof(StrLit));
    s->id = string_counter++;
    s->original = strdup(token);
    
    char buffer[2048] = {0};
    int b_idx = 0;
    int len = 1;
    
    for(int i = 1; token[i] != '\0' && token[i] != '"'; i++) {
        if(token[i] == '\\' && token[i+1] != '\0') {
            i++;
            switch(token[i]) {
                case 'n': b_idx += sprintf(&buffer[b_idx], "\\0A"); break;
                case 't': b_idx += sprintf(&buffer[b_idx], "\\09"); break;
                case 'r': b_idx += sprintf(&buffer[b_idx], "\\0D"); break;
                case 'f': b_idx += sprintf(&buffer[b_idx], "\\0C"); break;
                case 'b': b_idx += sprintf(&buffer[b_idx], "\\08"); break;
                case '\'': b_idx += sprintf(&buffer[b_idx], "\\27"); break;
                case '"': b_idx += sprintf(&buffer[b_idx], "\\22"); break;
                case '\\': b_idx += sprintf(&buffer[b_idx], "\\5C"); break;
                default: b_idx += sprintf(&buffer[b_idx], "%c", token[i]); break;
            }
        } else {
            buffer[b_idx++] = token[i];
        }
        len++;
    }
    buffer[b_idx] = '\0';
    
    s->llvm_str = strdup(buffer);
    s->length = len;
    s->next = strings_env;
    strings_env = s;
}

static void scan_for_strings(Node *node) {
    if (!node) return;
    if (strcmp(node->category, "StrLit") == 0) register_string(node->token);
    scan_for_strings(node->child);
    scan_for_strings(node->sibling);
}

static int get_string_id(char *token) {
    StrLit *curr = strings_env;
    while(curr) {
        if(strcmp(curr->original, token) == 0) return curr->id;
        curr = curr->next;
    }
    return -1;
}

static int get_string_len(char *token) {
    StrLit *curr = strings_env;
    while(curr) {
        if(strcmp(curr->original, token) == 0) return curr->length;
        curr = curr->next;
    }
    return 1;
}

void generate_program(Node *program) {
    if (semantic_errors > 0) return; 

    Node *ch = program->child->sibling;
    while(ch) {
        if(strcmp(ch->category, "MethodDecl") == 0) {
            Node *header = ch->child;
            Node *return_type = header->child;
            Node *identifier = return_type->sibling;
            Node *params = identifier->sibling; 
            
            ExprType ret_type = get_type_from_category(return_type->category);
            
            char mangled_name[1024];
            strcpy(mangled_name, identifier->token);
            int is_real_main = (strcmp(identifier->token, "main") == 0 && ret_type == TYPE_VOID && 
                                params->child && params->child->child && strcmp(params->child->child->category, "StringArray") == 0);

            if (!is_real_main) {
                Node *param = params->child;
                while(param) {
                    const char *cat = param->child->category;
                    if (strcmp(cat, "Int") == 0) strcat(mangled_name, "_i");
                    else if (strcmp(cat, "Double") == 0) strcat(mangled_name, "_d");
                    else if (strcmp(cat, "Bool") == 0) strcat(mangled_name, "_b");
                    else if (strcmp(cat, "StringArray") == 0) strcat(mangled_name, "_s");
                    param = param->sibling;
                }
            }
            MethodMap *m = malloc(sizeof(MethodMap));
            m->name = strdup(identifier->token);
            m->sig = strdup(mangled_name);
            m->ret_type = ret_type;
            m->next = methods_env;
            methods_env = m;
        }
        ch = ch->sibling;
    }

    printf("declare i32 @printf(i8*, ...)\n");
    printf("declare i32 @atoi(i8*)\n\n");

    printf("define i32 @safe_atoi(i32 %%argc_val, i32 %%idx, i8** %%argv) {\n");
    printf("entry:\n");
    printf("  %%actual_idx = add i32 %%idx, 1\n");
    printf("  %%cmp_high = icmp sge i32 %%actual_idx, %%argc_val\n");
    printf("  %%cmp_low = icmp slt i32 %%actual_idx, 1\n");
    printf("  %%out = or i1 %%cmp_high, %%cmp_low\n");
    printf("  br i1 %%out, label %%out_of_bounds, label %%in_bounds\n");
    printf("in_bounds:\n");
    printf("  %%ptr = getelementptr inbounds i8*, i8** %%argv, i32 %%actual_idx\n");
    printf("  %%str = load i8*, i8** %%ptr\n");
    printf("  %%res = call i32 @atoi(i8* %%str)\n");
    printf("  ret i32 %%res\n");
    printf("out_of_bounds:\n");
    printf("  ret i32 0\n");
    printf("}\n\n");

    printf("@.str_int = private unnamed_addr constant [3 x i8] c\"%%d\\00\"\n");
    printf("@.str_double = private unnamed_addr constant [6 x i8] c\"%%.16e\\00\"\n");
    printf("@.str_true = private unnamed_addr constant [5 x i8] c\"true\\00\"\n");
    printf("@.str_false = private unnamed_addr constant [6 x i8] c\"false\\00\"\n");
    printf("@.str_string = private unnamed_addr constant [3 x i8] c\"%%s\\00\"\n");
    printf("@.argc = global i32 0\n\n");

    scan_for_strings(program);
    StrLit *curr_str = strings_env;
    while(curr_str) {
        printf("@.str.lit.%d = private unnamed_addr constant [%d x i8] c\"%s\\00\"\n", 
            curr_str->id, curr_str->length, curr_str->llvm_str);
        curr_str = curr_str->next;
    }
    printf("\n");

    Node *child = program->child->sibling;
    while(child) {
        if(strcmp(child->category, "FieldDecl") == 0) {
            Node *type_node = child->child;
            ExprType actual_type = get_type_from_category(type_node->category);
            Node *id_node = type_node->sibling;
            while(id_node) {
                printf("@global_%s = global %s ", id_node->token, llvm_type(actual_type));
                if (actual_type == TYPE_DOUBLE) printf("0.0\n");
                else printf("0\n");
                
                add_global_var(id_node->token, actual_type);
                id_node = id_node->sibling;
            }
        }
        child = child->sibling;
    }
    printf("\n");

    child = program->child->sibling;
    while(child) {
        if(strcmp(child->category, "MethodDecl") == 0) {
            generate_method(child);
        }
        child = child->sibling;
    }
}

static void generate_method(Node *method) {
    Node *header = method->child;
    Node *body = header->sibling;

    Node *return_type = header->child;
    Node *identifier = return_type->sibling;
    Node *params = identifier->sibling; 

    current_method_ret_type = get_type_from_category(return_type->category);
    const char *ret_type = llvm_type(current_method_ret_type);
    
    char mangled_name[1024];
    strcpy(mangled_name, identifier->token);
    
    int is_real_main = (strcmp(identifier->token, "main") == 0 && current_method_ret_type == TYPE_VOID && 
                        params->child && params->child->child && strcmp(params->child->child->category, "StringArray") == 0);

    if (!is_real_main) {
        Node *param = params->child;
        while(param) {
            const char *cat = param->child->category;
            if (strcmp(cat, "Int") == 0) strcat(mangled_name, "_i");
            else if (strcmp(cat, "Double") == 0) strcat(mangled_name, "_d");
            else if (strcmp(cat, "Bool") == 0) strcat(mangled_name, "_b");
            else if (strcmp(cat, "StringArray") == 0) strcat(mangled_name, "_s");
            param = param->sibling;
        }
    }

    if (is_real_main) {
        current_method_is_main = 1;
        printf("\ndefine i32 @main(i32 %%0, i8** %%1) {\n");
        printf("entry:\n");
        clear_env();
        temp_counter = 2; 
        block_terminated = 0;
        
        printf("  store i32 %%0, i32* @.argc\n");
        Node *p_id = params->child->child->sibling;
        int ptr_reg = next_temp();
        printf("  %%%d = alloca i8**\n", ptr_reg);
        printf("  store i8** %%1, i8*** %%%d\n", ptr_reg);
        add_var(p_id->token, ptr_reg, TYPE_STRING_ARRAY);
    } else {
        current_method_is_main = 0;
        printf("\ndefine %s @%s(", ret_type, mangled_name);
        Node *param_decl = params->child;
        int param_count = 0;
        while(param_decl) {
            Node *p_type = param_decl->child;
            ExprType p_actual_type = get_type_from_category(p_type->category);
            if(param_count > 0) printf(", ");
            printf("%s %%%d", llvm_type(p_actual_type), param_count);
            param_count++;
            param_decl = param_decl->sibling;
        }
        printf(") {\n");
        printf("entry:\n"); 

        clear_env();
        temp_counter = (param_count == 0) ? 1 : param_count;
        block_terminated = 0;
        
        param_decl = params->child;
        int current_param_reg = 0;
        while(param_decl) {
            Node *p_type = param_decl->child;
            ExprType p_actual_type = get_type_from_category(p_type->category);
            Node *p_id = p_type->sibling;
            
            int ptr_reg = next_temp();
            printf("  %%%d = alloca %s\n", ptr_reg, llvm_type(p_actual_type));
            printf("  store %s %%%d, %s* %%%d\n", llvm_type(p_actual_type), current_param_reg, llvm_type(p_actual_type), ptr_reg);
            add_var(p_id->token, ptr_reg, p_actual_type);
            
            current_param_reg++;
            param_decl = param_decl->sibling;
        }
    }

    if (body) {
        scan_var_decls(body->child);
    }

    Node *stmt = body ? body->child : NULL;
    while(stmt) {
        if (strcmp(stmt->category, "VarDecl") != 0) generate_statement(stmt);
        stmt = stmt->sibling;
    }

    if(!block_terminated) {
        if(is_real_main || current_method_ret_type == TYPE_INT) printf("  ret i32 0\n");
        else if(current_method_ret_type == TYPE_VOID) printf("  ret void\n");
        else if(current_method_ret_type == TYPE_DOUBLE) printf("  ret double 0.0\n");
        else if(current_method_ret_type == TYPE_BOOLEAN) printf("  ret i1 0\n");
        else printf("  ret i32 0\n");
    }
    printf("}\n");
}

static void generate_statement(Node *node) {
    if(node == NULL) return;
    
    if (block_terminated) return;

    if(strcmp(node->category, "Block") == 0) {
        Node *stmt = node->child;
        while(stmt) {
            if (strcmp(stmt->category, "VarDecl") != 0)
                generate_statement(stmt);
            stmt = stmt->sibling;
        }
    }
    else if(strcmp(node->category, "Return") == 0) {
        if (!block_terminated) {
            if(node->child == NULL || current_method_ret_type == TYPE_VOID) {
                if (node->child) {
                    generate_expression(node->child);
                }
                if (current_method_is_main) {
                    printf("  ret i32 0\n");
                } else {
                    printf("  ret void\n");
                }
            } else {
                int value = generate_expression(node->child);
                ExprType act_type = last_expr_type;
                
                if (current_method_ret_type == TYPE_DOUBLE && act_type != TYPE_DOUBLE) {
                    int conv = next_temp();
                    printf("  %%%d = sitofp %s %%%d to double\n", conv, act_type == TYPE_BOOLEAN ? "i1" : "i32", value);
                    printf("  ret double %%%d\n", conv);
                } else if (current_method_ret_type == TYPE_INT && act_type == TYPE_BOOLEAN) {
                    int conv = next_temp();
                    printf("  %%%d = zext i1 %%%d to i32\n", conv, value);
                    printf("  ret i32 %%%d\n", conv);
                } else if (current_method_ret_type == TYPE_BOOLEAN && act_type == TYPE_INT) {
                    int conv = next_temp();
                    printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, value);
                    printf("  ret i1 %%%d\n", conv);
                } else {
                    printf("  ret %s %%%d\n", llvm_type(current_method_ret_type), value);
                }
            }
            block_terminated = 1;
            int dummy = next_label();
            printf("L%d:\n", dummy);
            block_terminated = 0;
        }
    }
    else if(strcmp(node->category, "If") == 0) {
        Node *cond = node->child;
        Node *if_block = cond->sibling;
        Node *else_block = if_block->sibling;
        
        int cond_reg = generate_expression(cond);
        if (last_expr_type != TYPE_BOOLEAN) {
            int conv = next_temp();
            if (last_expr_type == TYPE_DOUBLE)
                printf("  %%%d = fcmp une double %%%d, 0.0\n", conv, cond_reg);
            else
                printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, cond_reg);
            cond_reg = conv;
        }

        int l_true = next_label();
        int l_end = next_label();
        int l_false = (else_block != NULL) ? next_label() : l_end;
        
        if (!block_terminated) printf("  br i1 %%%d, label %%L%d, label %%L%d\n", cond_reg, l_true, l_false);
        
        printf("L%d:\n", l_true);
        block_terminated = 0;
        generate_statement(if_block);
        if (!block_terminated) printf("  br label %%L%d\n", l_end);
        
        if (else_block != NULL) {
            printf("L%d:\n", l_false);
            block_terminated = 0;
            generate_statement(else_block);
            if (!block_terminated) printf("  br label %%L%d\n", l_end);
        }
        
        printf("L%d:\n", l_end);
        block_terminated = 0;
    }
    else if(strcmp(node->category, "While") == 0) {
        Node *cond = node->child;
        Node *body = cond->sibling;
        
        int l_cond = next_label();
        int l_body = next_label();
        int l_end = next_label();
        
        if (!block_terminated) printf("  br label %%L%d\n", l_cond);
        
        printf("L%d:\n", l_cond);
        block_terminated = 0;
        int cond_reg = generate_expression(cond);
        if (last_expr_type != TYPE_BOOLEAN) {
            int conv = next_temp();
            if (last_expr_type == TYPE_DOUBLE)
                printf("  %%%d = fcmp une double %%%d, 0.0\n", conv, cond_reg);
            else
                printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, cond_reg);
            cond_reg = conv;
        }
        
        if (!block_terminated) printf("  br i1 %%%d, label %%L%d, label %%L%d\n", cond_reg, l_body, l_end);
        
        printf("L%d:\n", l_body);
        block_terminated = 0;
        generate_statement(body);
        if (!block_terminated) printf("  br label %%L%d\n", l_cond);
        
        printf("L%d:\n", l_end);
        block_terminated = 0;
    }
    else if(strcmp(node->category, "Print") == 0) {
        Node *expr = node->child;
        if(strcmp(expr->category, "StrLit") == 0) {
            int id = get_string_id(expr->token);
            int len = get_string_len(expr->token);
            int tmp = next_temp();
            printf("  %%%d = call i32 (i8*, ...) @printf(i8* getelementptr inbounds ([3 x i8], [3 x i8]* @.str_string, i32 0, i32 0), i8* getelementptr inbounds ([%d x i8], [%d x i8]* @.str.lit.%d, i32 0, i32 0))\n", tmp, len, len, id);
        } else {
            int value = generate_expression(expr);
            ExprType act_type = last_expr_type;
            
            if(act_type == TYPE_BOOLEAN) {
                int l_true = next_label();
                int l_false = next_label();
                int l_end = next_label();
                
                printf("  br i1 %%%d, label %%L%d, label %%L%d\n", value, l_true, l_false);
                printf("L%d:\n", l_true);
                int tmp1 = next_temp();
                printf("  %%%d = call i32 (i8*, ...) @printf(i8* getelementptr inbounds ([5 x i8], [5 x i8]* @.str_true, i32 0, i32 0))\n", tmp1);
                printf("  br label %%L%d\n", l_end);
                
                printf("L%d:\n", l_false);
                int tmp2 = next_temp();
                printf("  %%%d = call i32 (i8*, ...) @printf(i8* getelementptr inbounds ([6 x i8], [6 x i8]* @.str_false, i32 0, i32 0))\n", tmp2);
                printf("  br label %%L%d\n", l_end);
                printf("L%d:\n", l_end);
            }
            else if(act_type == TYPE_DOUBLE) {
                int tmp = next_temp();
                printf("  %%%d = call i32 (i8*, ...) @printf(i8* getelementptr inbounds ([6 x i8], [6 x i8]* @.str_double, i32 0, i32 0), double %%%d)\n", tmp, value);
            }
            else {
                int tmp = next_temp();
                printf("  %%%d = call i32 (i8*, ...) @printf(i8* getelementptr inbounds ([3 x i8], [3 x i8]* @.str_int, i32 0, i32 0), i32 %%%d)\n", tmp, value);
            }
        }
    }
    else if(strcmp(node->category, "VarDecl") != 0) {
        generate_expression(node);
    }
}

static int generate_binary_op(Node *node, const char *i_op, const char *f_op) {
    int left = generate_expression(node->child);
    ExprType t_left = last_expr_type;
    
    int right = generate_expression(node->child->sibling);
    ExprType t_right = last_expr_type;
    
    int is_double = (t_left == TYPE_DOUBLE || t_right == TYPE_DOUBLE || node->type == TYPE_DOUBLE);
    
    if (is_double) {
        if (t_left != TYPE_DOUBLE) {
            int conv = next_temp();
            printf("  %%%d = sitofp %s %%%d to double\n", conv, t_left == TYPE_BOOLEAN ? "i1" : "i32", left);
            left = conv;
        }
        if (t_right != TYPE_DOUBLE) {
            int conv = next_temp();
            printf("  %%%d = sitofp %s %%%d to double\n", conv, t_right == TYPE_BOOLEAN ? "i1" : "i32", right);
            right = conv;
        }
        int temp = next_temp();
        printf("  %%%d = %s double %%%d, %%%d\n", temp, f_op, left, right);
        last_expr_type = TYPE_DOUBLE;
        return temp;
    } else {
        if (t_left == TYPE_BOOLEAN) {
            int conv = next_temp();
            printf("  %%%d = zext i1 %%%d to i32\n", conv, left);
            left = conv;
        }
        if (t_right == TYPE_BOOLEAN) {
            int conv = next_temp();
            printf("  %%%d = zext i1 %%%d to i32\n", conv, right);
            right = conv;
        }
        int temp = next_temp();
        printf("  %%%d = %s i32 %%%d, %%%d\n", temp, i_op, left, right);
        last_expr_type = TYPE_INT;
        return temp;
    }
}

static int generate_cmp_op(Node *node, const char *i_op, const char *f_op) {
    int left = generate_expression(node->child);
    ExprType t_left = last_expr_type;
    
    int right = generate_expression(node->child->sibling);
    ExprType t_right = last_expr_type;
    
    int is_double = (t_left == TYPE_DOUBLE || t_right == TYPE_DOUBLE);
    
    if (is_double) {
        if (t_left != TYPE_DOUBLE) {
            int conv = next_temp();
            printf("  %%%d = sitofp %s %%%d to double\n", conv, t_left == TYPE_BOOLEAN ? "i1" : "i32", left);
            left = conv;
        }
        if (t_right != TYPE_DOUBLE) {
            int conv = next_temp();
            printf("  %%%d = sitofp %s %%%d to double\n", conv, t_right == TYPE_BOOLEAN ? "i1" : "i32", right);
            right = conv;
        }
        int temp = next_temp();
        printf("  %%%d = fcmp %s double %%%d, %%%d\n", temp, f_op, left, right);
        last_expr_type = TYPE_BOOLEAN;
        return temp;
    } else if (t_left == TYPE_BOOLEAN || t_right == TYPE_BOOLEAN) {
        if (t_left == TYPE_INT) {
            int conv = next_temp();
            printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, left);
            left = conv;
        }
        if (t_right == TYPE_INT) {
            int conv = next_temp();
            printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, right);
            right = conv;
        }
        int temp = next_temp();
        printf("  %%%d = icmp %s i1 %%%d, %%%d\n", temp, i_op, left, right);
        last_expr_type = TYPE_BOOLEAN;
        return temp;
    } else {
        int temp = next_temp();
        printf("  %%%d = icmp %s i32 %%%d, %%%d\n", temp, i_op, left, right);
        last_expr_type = TYPE_BOOLEAN;
        return temp;
    }
}

static int generate_expression(Node *node) {
    if(node == NULL) {
        int fallback = next_temp();
        printf("  %%%d = add i32 0, 0\n", fallback);
        last_expr_type = TYPE_INT;
        return fallback;
    }

    if(strcmp(node->category, "Natural") == 0 || strcmp(node->category, "Decimal") == 0) {
        int temp = next_temp();
        char clean_num[256];
        int j = 0;
        for(int i = 0; node->token[i] != '\0'; i++) {
            if(node->token[i] != '_') clean_num[j++] = node->token[i];
        }
        clean_num[j] = '\0';
        
        if (node->type == TYPE_DOUBLE || strcmp(node->category, "Decimal") == 0) {
            double val = strtod(clean_num, NULL);
            uint64_t hex_val;
            memcpy(&hex_val, &val, sizeof(double));
            printf("  %%%d = fadd double 0.0, 0x%016llX\n", temp, (unsigned long long)hex_val);
            last_expr_type = TYPE_DOUBLE;
        } else {
            printf("  %%%d = add i32 0, %s\n", temp, clean_num);
            last_expr_type = TYPE_INT;
        }
        return temp;
    }
    else if(strcmp(node->category, "BoolLit") == 0) {
        int temp = next_temp();
        int val = (strcmp(node->token, "true") == 0) ? 1 : 0;
        printf("  %%%d = or i1 0, %d\n", temp, val);
        last_expr_type = TYPE_BOOLEAN;
        return temp;
    }
    else if(strcmp(node->category, "Identifier") == 0) {
        VarMap *v = get_var(node->token);
        if (v) {
            int temp = next_temp();
            if(v->is_global) {
                printf("  %%%d = load %s, %s* @global_%s\n", temp, llvm_type(v->type), llvm_type(v->type), v->name);
            } else {
                printf("  %%%d = load %s, %s* %%%d\n", temp, llvm_type(v->type), llvm_type(v->type), v->alloc_reg);
            }
            last_expr_type = v->type;
            return temp;
        }
        int fallback = next_temp();
        printf("  %%%d = add i32 0, 0\n", fallback);
        last_expr_type = TYPE_INT;
        return fallback;
    }
    else if(strcmp(node->category, "Assign") == 0) {
        Node *id_node = node->child;
        Node *val_node = id_node->sibling;
        
        int val_reg = generate_expression(val_node);
        ExprType val_type = last_expr_type;
        
        VarMap *v = get_var(id_node->token);
        ExprType id_type = v ? v->type : TYPE_INT;
        
        int final_val_reg = val_reg;
        if (id_type == TYPE_DOUBLE && val_type != TYPE_DOUBLE) {
            final_val_reg = next_temp();
            printf("  %%%d = sitofp %s %%%d to double\n", final_val_reg, val_type == TYPE_BOOLEAN ? "i1" : "i32", val_reg);
        } else if (id_type == TYPE_INT && val_type == TYPE_DOUBLE) {
            final_val_reg = next_temp();
            printf("  %%%d = fptosi double %%%d to i32\n", final_val_reg, val_reg);
        } else if (id_type == TYPE_BOOLEAN && val_type != TYPE_BOOLEAN) {
            final_val_reg = next_temp();
            if (val_type == TYPE_DOUBLE) {
                printf("  %%%d = fcmp une double %%%d, 0.0\n", final_val_reg, val_reg);
            } else {
                printf("  %%%d = icmp ne i32 %%%d, 0\n", final_val_reg, val_reg);
            }
        }
        
        if (v) {
            if(v->is_global) {
                printf("  store %s %%%d, %s* @global_%s\n", llvm_type(id_type), final_val_reg, llvm_type(id_type), v->name);
            } else {
                printf("  store %s %%%d, %s* %%%d\n", llvm_type(id_type), final_val_reg, llvm_type(id_type), v->alloc_reg);
            }
        }
        last_expr_type = id_type;
        return final_val_reg; 
    }
    else if(strcmp(node->category, "Call") == 0) {
        Node *id_node = node->child;
        char mangled_name[1024];
        get_call_mangled_name(node, mangled_name);

        int args_regs[256];
        const char *args_types[256];
        int arg_idx = 0;
        
        ExprType expected_types[256];
        int ext_idx = 0;
        char *sig = id_node->param_types ? id_node->param_types : node->param_types;
        
        int is_main_call = (strcmp(id_node->token, "main") == 0 && sig && strcmp(sig, "String[]") == 0);

        if (sig) {
            for(int i=0; sig[i]; i++) {
                if (strncmp(&sig[i], "int", 3) == 0) { expected_types[ext_idx++] = TYPE_INT; i+=2; }
                else if (strncmp(&sig[i], "double", 6) == 0) { expected_types[ext_idx++] = TYPE_DOUBLE; i+=5; }
                else if (strncmp(&sig[i], "boolean", 7) == 0) { expected_types[ext_idx++] = TYPE_BOOLEAN; i+=6; }
                else if (strncmp(&sig[i], "String[]", 8) == 0) { expected_types[ext_idx++] = TYPE_STRING_ARRAY; i+=7; }
            }
        }

        Node *arg = id_node->sibling;
        while(arg) {
            int reg = generate_expression(arg);
            ExprType act_type = last_expr_type;
            
            if (expected_types[arg_idx] == TYPE_DOUBLE && act_type != TYPE_DOUBLE) {
                int conv = next_temp();
                printf("  %%%d = sitofp %s %%%d to double\n", conv, act_type == TYPE_BOOLEAN ? "i1" : "i32", reg);
                reg = conv;
            } else if (expected_types[arg_idx] == TYPE_INT && act_type == TYPE_BOOLEAN) {
                int conv = next_temp();
                printf("  %%%d = zext i1 %%%d to i32\n", conv, reg);
                reg = conv;
            } else if (expected_types[arg_idx] == TYPE_BOOLEAN && act_type == TYPE_INT) {
                int conv = next_temp();
                printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, reg);
                reg = conv;
            }
            args_regs[arg_idx] = reg;
            args_types[arg_idx] = llvm_type(expected_types[arg_idx]);
            arg_idx++;
            arg = arg->sibling;
        }

        if (is_main_call) {
            int argc_reg = next_temp();
            printf("  %%%d = load i32, i32* @.argc\n", argc_reg);
            int res_reg = next_temp();
            printf("  %%%d = call i32 @main(i32 %%%d, i8** %%%d)\n", res_reg, argc_reg, args_regs[0]);
            last_expr_type = TYPE_INT; 
            return res_reg;
        }

        ExprType call_type = TYPE_INT; 
        if (node->type != TYPE_NONE && node->type != TYPE_UNDEF) {
            call_type = node->type;
        } else {
            MethodMap *m = methods_env;
            while(m) {
                if(strcmp(m->sig, mangled_name) == 0) { call_type = m->ret_type; break; }
                m = m->next;
            }
        }
        
        last_expr_type = call_type;

        if (call_type == TYPE_VOID || call_type == TYPE_NONE) {
            printf("  call void @%s(", mangled_name);
            for(int i=0; i<arg_idx; i++) {
                if(i>0) printf(", ");
                printf("%s %%%d", args_types[i], args_regs[i]);
            }
            printf(")\n");
            int fallback = next_temp();
            printf("  %%%d = add i32 0, 0\n", fallback);
            return fallback;
        } else {
            int res_reg = next_temp();
            printf("  %%%d = call %s @%s(", res_reg, llvm_type(call_type), mangled_name);
            for(int i=0; i<arg_idx; i++) {
                if(i>0) printf(", ");
                printf("%s %%%d", args_types[i], args_regs[i]);
            }
            printf(")\n");
            return res_reg;
        }
    }
    else if (strcmp(node->category, "ParseArgs") == 0) {
        Node *id_node = node->child;
        Node *idx_node = id_node->sibling;
        
        int array_reg = generate_expression(id_node); 
        int idx_reg = generate_expression(idx_node);  
        
        int argc_reg = next_temp();
        printf("  %%%d = load i32, i32* @.argc\n", argc_reg);
        
        int res = next_temp();
        printf("  %%%d = call i32 @safe_atoi(i32 %%%d, i32 %%%d, i8** %%%d)\n", res, argc_reg, idx_reg, array_reg);
        last_expr_type = TYPE_INT;
        return res;
    }
    else if (strcmp(node->category, "Length") == 0) {
        int tmp1 = next_temp();
        printf("  %%%d = load i32, i32* @.argc\n", tmp1);
        int tmp2 = next_temp();
        printf("  %%%d = sub i32 %%%d, 1\n", tmp2, tmp1);
        
        int tmp3 = next_temp();
        printf("  %%%d = icmp slt i32 %%%d, 0\n", tmp3, tmp2);
        int tmp4 = next_temp();
        printf("  %%%d = select i1 %%%d, i32 0, i32 %%%d\n", tmp4, tmp3, tmp2);
        last_expr_type = TYPE_INT;
        return tmp4;
    }
    else if(strcmp(node->category, "Add") == 0) return generate_binary_op(node, "add", "fadd");
    else if(strcmp(node->category, "Sub") == 0) return generate_binary_op(node, "sub", "fsub");
    else if(strcmp(node->category, "Mul") == 0) return generate_binary_op(node, "mul", "fmul");
    else if(strcmp(node->category, "Div") == 0) return generate_binary_op(node, "sdiv", "fdiv");
    else if(strcmp(node->category, "Mod") == 0) return generate_binary_op(node, "srem", "frem");
    
    else if(strcmp(node->category, "Gt") == 0) return generate_cmp_op(node, "sgt", "ogt");
    else if(strcmp(node->category, "Lt") == 0) return generate_cmp_op(node, "slt", "olt");
    else if(strcmp(node->category, "Ge") == 0) return generate_cmp_op(node, "sge", "oge");
    else if(strcmp(node->category, "Le") == 0) return generate_cmp_op(node, "sle", "ole");
    else if(strcmp(node->category, "Eq") == 0) return generate_cmp_op(node, "eq", "oeq");
    else if(strcmp(node->category, "Ne") == 0) return generate_cmp_op(node, "ne", "one");
    
    else if(strcmp(node->category, "Xor") == 0) {
        int left = generate_expression(node->child);
        ExprType t_left = last_expr_type;
        int right = generate_expression(node->child->sibling);
        ExprType t_right = last_expr_type;
        
        if (t_left == TYPE_BOOLEAN && t_right == TYPE_BOOLEAN) {
            int temp = next_temp();
            printf("  %%%d = xor i1 %%%d, %%%d\n", temp, left, right);
            last_expr_type = TYPE_BOOLEAN;
            return temp;
        } else {
            if (t_left == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, left); left=conv; }
            if (t_right == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, right); right=conv; }
            int temp = next_temp();
            printf("  %%%d = xor i32 %%%d, %%%d\n", temp, left, right);
            last_expr_type = TYPE_INT;
            return temp;
        }
    }
    else if(strcmp(node->category, "Lshift") == 0) {
        int left = generate_expression(node->child);
        if (last_expr_type == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, left); left=conv; }
        int right = generate_expression(node->child->sibling);
        if (last_expr_type == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, right); right=conv; }
        int temp = next_temp();
        printf("  %%%d = shl i32 %%%d, %%%d\n", temp, left, right);
        last_expr_type = TYPE_INT;
        return temp;
    }
    else if(strcmp(node->category, "Rshift") == 0) {
        int left = generate_expression(node->child);
        if (last_expr_type == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, left); left=conv; }
        int right = generate_expression(node->child->sibling);
        if (last_expr_type == TYPE_BOOLEAN) { int conv=next_temp(); printf("  %%%d = zext i1 %%%d to i32\n", conv, right); right=conv; }
        int temp = next_temp();
        printf("  %%%d = ashr i32 %%%d, %%%d\n", temp, left, right);
        last_expr_type = TYPE_INT;
        return temp;
    }
    else if(strcmp(node->category, "Minus") == 0) {
        int child_reg = generate_expression(node->child);
        ExprType t_child = last_expr_type;
        int temp = next_temp();
        if (t_child == TYPE_DOUBLE || node->type == TYPE_DOUBLE) {
            if (t_child != TYPE_DOUBLE) {
                int conv = next_temp();
                printf("  %%%d = sitofp %s %%%d to double\n", conv, t_child == TYPE_BOOLEAN ? "i1" : "i32", child_reg);
                child_reg = conv;
            }
            printf("  %%%d = fsub double -0.0, %%%d\n", temp, child_reg);
            last_expr_type = TYPE_DOUBLE;
        } else {
            if (t_child == TYPE_BOOLEAN) {
                int conv = next_temp();
                printf("  %%%d = zext i1 %%%d to i32\n", conv, child_reg);
                child_reg = conv;
            }
            printf("  %%%d = sub i32 0, %%%d\n", temp, child_reg);
            last_expr_type = TYPE_INT;
        }
        return temp;
    }
    else if(strcmp(node->category, "Plus") == 0) {
        return generate_expression(node->child);
    }
    else if(strcmp(node->category, "Not") == 0) {
        int child_reg = generate_expression(node->child);
        if (last_expr_type != TYPE_BOOLEAN) {
            int conv = next_temp();
            if (last_expr_type == TYPE_DOUBLE)
                printf("  %%%d = fcmp une double %%%d, 0.0\n", conv, child_reg);
            else
                printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, child_reg);
            child_reg = conv;
        }
        int temp = next_temp();
        printf("  %%%d = xor i1 %%%d, 1\n", temp, child_reg);
        last_expr_type = TYPE_BOOLEAN;
        return temp;
    }
    else if(strcmp(node->category, "Or") == 0 || strcmp(node->category, "And") == 0) {
        int is_or = (strcmp(node->category, "Or") == 0);
        
        int left = generate_expression(node->child);
        if (last_expr_type != TYPE_BOOLEAN) {
            int conv = next_temp();
            if (last_expr_type == TYPE_DOUBLE) printf("  %%%d = fcmp une double %%%d, 0.0\n", conv, left);
            else printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, left);
            left = conv;
        }
        
        int l_eval_right = next_label();
        int l_short = next_label();
        int l_end = next_label();
        
        if (is_or) {
            printf("  br i1 %%%d, label %%L%d, label %%L%d\n", left, l_short, l_eval_right);
        } else {
            printf("  br i1 %%%d, label %%L%d, label %%L%d\n", left, l_eval_right, l_short);
        }
        
        printf("L%d:\n", l_eval_right);
        block_terminated = 0;
        int right = generate_expression(node->child->sibling);
        if (last_expr_type != TYPE_BOOLEAN) {
            int conv = next_temp();
            if (last_expr_type == TYPE_DOUBLE) printf("  %%%d = fcmp une double %%%d, 0.0\n", conv, right);
            else printf("  %%%d = icmp ne i32 %%%d, 0\n", conv, right);
            right = conv;
        }
        int l_from_eval = next_label();
        printf("  br label %%L%d\n", l_from_eval);
        printf("L%d:\n", l_from_eval);
        printf("  br label %%L%d\n", l_end);
        
        printf("L%d:\n", l_short);
        block_terminated = 0;
        printf("  br label %%L%d\n", l_end);
        
        printf("L%d:\n", l_end);
        block_terminated = 0;
        int final_res = next_temp();
        if (is_or) {
            printf("  %%%d = phi i1 [ %%%d, %%L%d ], [ 1, %%L%d ]\n", final_res, right, l_from_eval, l_short);
        } else {
            printf("  %%%d = phi i1 [ %%%d, %%L%d ], [ 0, %%L%d ]\n", final_res, right, l_from_eval, l_short);
        }
        last_expr_type = TYPE_BOOLEAN;
        return final_res;
    }

    int fallback = next_temp();
    printf("  %%%d = add i32 0, 0\n", fallback);
    last_expr_type = TYPE_INT;
    return fallback;
}