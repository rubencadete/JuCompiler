%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "ast.h"
#include "semantics.h"
#include "codegen.h"

int yylex(void);
void yyerror(char *s);

extern int tok_line;
extern int tok_col;
extern char *yytext;
extern int yychar;

extern char strbuf[];
extern int strbuf_len;

Node *ast_root = NULL;
int has_syntax_errors = 0;
int flag_l = 0;
int flag_t = 0;
int flag_e = 0;
int flag_s = 0;
int semantic_errors = 0;
%}


%union {
    struct node *node;
    struct {
        char *id;
        int line;
        int col;
    } tok_info;
}

%token <tok_info> CLASS PUBLIC STATIC STRING DOTLENGTH PRINT PARSEINT
%token <tok_info> BOOL DOUBLE INT VOID IF ELSE WHILE RETURN
%token <tok_info> AND OR EQ NE GE LE GT LT LSHIFT RSHIFT ARROW
%token <tok_info> ASSIGN STAR DIV MOD PLUS MINUS NOT XOR
%token <tok_info> LBRACE RBRACE LPAR RPAR LSQ RSQ COMMA SEMICOLON
%token <tok_info> RESERVED
%token <tok_info> IDENTIFIER NATURAL DECIMAL STRLIT BOOLLIT

%type <node> Program FieldMethodDecls FieldMethodDecl
%type <node> MethodDecl FieldDecl Type MethodHeader FormalParams
%type <node> MethodBody MethodBodyDecls StatementList Statement VarDecl VarDeclList Expr ExprList
%type <node> MethodInvocation Assignment ParseArgs OpExpr
%type <node> ParamList

%right ASSIGN
%left OR
%left AND
%left XOR
%left EQ NE
%left LT LE GT GE
%left LSHIFT RSHIFT
%left PLUS MINUS
%left STAR DIV MOD
%right NOT MIN_UN PLUS_UN

%nonassoc IF_NO_ELSE
%nonassoc ELSE

%%

Program:
    CLASS IDENTIFIER LBRACE FieldMethodDecls RBRACE {
        $$ = new_node("Program", NULL, $1.line, $1.col);
        add_child($$, new_node("Identifier", $2.id, $2.line, $2.col));
        if ($4 != NULL) add_child($$, $4);
        ast_root = $$;
    }
    ;

FieldMethodDecls:
    FieldMethodDecls FieldMethodDecl {
        if ($1 != NULL) {
            if ($2 != NULL) add_sibling($1, $2);
            $$ = $1;
        } else {
            $$ = $2;
        }
    }
    | /* empty */ { $$ = NULL; }
    ;

FieldMethodDecl:
    MethodDecl { $$ = $1; }
    | FieldDecl { $$ = $1; }
    | SEMICOLON { $$ = NULL; }
    ;

MethodDecl:
    PUBLIC STATIC MethodHeader MethodBody {
        $$ = new_node("MethodDecl", NULL, $1.line, $1.col);
        add_child($$, $3);
        add_child($$, $4);
    }
    ;

FieldDecl:
    PUBLIC STATIC Type VarDeclList SEMICOLON {
        $$ = insert_type_to_decls($3, $4, "FieldDecl");
    }
    | error SEMICOLON { $$ = NULL; }
    ;

Type:
    BOOL { $$ = new_node("Bool", NULL, $1.line, $1.col); }
    | INT { $$ = new_node("Int", NULL, $1.line, $1.col); }
    | DOUBLE { $$ = new_node("Double", NULL, $1.line, $1.col); }
    ;

MethodHeader:
    Type IDENTIFIER LPAR FormalParams RPAR {
        $$ = new_node("MethodHeader", NULL, $1->line, $1->col);
        add_child($$, $1);
        add_child($$, new_node("Identifier", $2.id, $2.line, $2.col));
        add_child($$, $4);
    }
    | VOID IDENTIFIER LPAR FormalParams RPAR {
        $$ = new_node("MethodHeader", NULL, $1.line, $1.col);
        add_child($$, new_node("Void", NULL, $1.line, $1.col));
        add_child($$, new_node("Identifier", $2.id, $2.line, $2.col));
        add_child($$, $4);
    }
    ;

ParamList:
    Type IDENTIFIER {
        Node *param = new_node("ParamDecl", NULL, $1->line, $1->col);
        add_child(param, $1);
        add_child(param, new_node("Identifier", $2.id, $2.line, $2.col));
        $$ = new_node("MethodParams", NULL, $1->line, $1->col); 
        add_child($$, param);
    }
    | ParamList COMMA Type IDENTIFIER {
        Node *param = new_node("ParamDecl", NULL, $3->line, $3->col);
        add_child(param, $3);
        add_child(param, new_node("Identifier", $4.id, $4.line, $4.col));
        if ($1 != NULL) { 
            add_child($1, param);
            $$ = $1; 
        } else { 
            $$ = param;
        }
    }
    ;

FormalParams:
    ParamList { $$ = $1; }
    | STRING LSQ RSQ IDENTIFIER {
        Node *param = new_node("ParamDecl", NULL, $1.line, $1.col);
        add_child(param, new_node("StringArray", NULL, $1.line, $1.col));
        add_child(param, new_node("Identifier", $4.id, $4.line, $4.col));
        $$ = new_node("MethodParams", NULL, $1.line, $1.col);
        add_child($$, param);
    }
    | /* empty */ {
        $$ = new_node("MethodParams", NULL, tok_line, tok_col);
    }
    ;

MethodBody:
    LBRACE MethodBodyDecls RBRACE {
        $$ = new_node("MethodBody", NULL, $1.line, $1.col);
        if ($2 != NULL) add_child($$, $2);
    }
    ;

MethodBodyDecls:
    MethodBodyDecls Statement {
        if ($1 != NULL) {
            if ($2 != NULL) add_sibling($1, $2);
            $$ = $1;
        } else {
            $$ = $2;
        }
    }
    | MethodBodyDecls VarDecl {
        if ($1 != NULL) {
            if ($2 != NULL) add_sibling($1, $2);
            $$ = $1;
        } else {
            $$ = $2;
        }
    }
    | /* empty */ { $$ = NULL; }
    ;

VarDecl:
    Type VarDeclList SEMICOLON {
        $$ = insert_type_to_decls($1, $2, "VarDecl");
    }
    ;

VarDeclList:
    IDENTIFIER {
        $$ = new_node("Identifier", $1.id, $1.line, $1.col);
    }
    | VarDeclList COMMA IDENTIFIER {
        if ($1 != NULL) { 
            add_sibling($1, new_node("Identifier", $3.id, $3.line, $3.col));
            $$ = $1; 
        } else { 
            $$ = new_node("Identifier", $3.id, $3.line, $3.col);
        }
    }
    ;

StatementList:
    StatementList Statement {
        if ($1 != NULL) {
            if ($2 != NULL) add_sibling($1, $2);
            $$ = $1;
        } else {
            $$ = $2;
        }
    }
    | /* empty */ { $$ = NULL; }
    ;

Statement:
    LBRACE StatementList RBRACE {
        int count = 0;
        Node *curr = $2;
        while (curr) { count++; curr = curr->sibling; }
        
        if (count > 1) {
            $$ = new_node("Block", NULL, $1.line, $1.col);
            add_child($$, $2);
        } else if (count == 1) {
            $$ = $2;
        } else {
            $$ = NULL;
        }
    }
    | IF LPAR Expr RPAR Statement %prec IF_NO_ELSE {
        $$ = new_node("If", NULL, $1.line, $1.col);
        add_child($$, $3);
        add_child($$, $5 ? $5 : new_node("Block", NULL, $1.line, $1.col));
        add_child($$, new_node("Block", NULL, $1.line, $1.col));
    }
    | IF LPAR Expr RPAR Statement ELSE Statement {
        $$ = new_node("If", NULL, $1.line, $1.col);
        add_child($$, $3);
        add_child($$, $5 ? $5 : new_node("Block", NULL, $1.line, $1.col));
        add_child($$, $7 ? $7 : new_node("Block", NULL, $1.line, $1.col));
    }
    | WHILE LPAR Expr RPAR Statement {
        $$ = new_node("While", NULL, $1.line, $1.col);
        add_child($$, $3);
        add_child($$, $5 ? $5 : new_node("Block", NULL, $1.line, $1.col));
    }
    | RETURN Expr SEMICOLON {
        $$ = new_node("Return", NULL, $1.line, $1.col);
        if ($2 != NULL) add_child($$, $2);
    }
    | RETURN SEMICOLON { $$ = new_node("Return", NULL, $1.line, $1.col); }
    | MethodInvocation SEMICOLON { $$ = $1; }
    | Assignment SEMICOLON { $$ = $1; }
    | ParseArgs SEMICOLON { $$ = $1; }
    | SEMICOLON { $$ = NULL; }
    | PRINT LPAR Expr RPAR SEMICOLON {
        $$ = new_node("Print", NULL, $1.line, $1.col);
        if ($3 != NULL) add_child($$, $3);
    }
    | PRINT LPAR STRLIT RPAR SEMICOLON {
        $$ = new_node("Print", NULL, $1.line, $1.col);
        add_child($$, new_node("StrLit", $3.id, $3.line, $3.col));
    }
    | error SEMICOLON { $$ = NULL; }
    ;

MethodInvocation:
    IDENTIFIER LPAR ExprList RPAR {
        $$ = new_node("Call", NULL, $1.line, $1.col);
        add_child($$, new_node("Identifier", $1.id, $1.line, $1.col));
        if ($3 != NULL) add_child($$, $3);
    }
    | IDENTIFIER LPAR RPAR {
        $$ = new_node("Call", NULL, $1.line, $1.col);
        add_child($$, new_node("Identifier", $1.id, $1.line, $1.col));
    }
    | IDENTIFIER LPAR error RPAR { $$ = NULL; }
    ;

ExprList:
    Expr { $$ = $1; }
    | ExprList COMMA Expr {
        if ($1 != NULL) { if ($3 != NULL) add_sibling($1, $3);
        $$ = $1; }
        else { $$ = $3; }
    }
    ;

Assignment:
    IDENTIFIER ASSIGN Expr {
        $$ = new_node("Assign", NULL, $2.line, $2.col);
        add_child($$, new_node("Identifier", $1.id, $1.line, $1.col));
        if ($3 != NULL) add_child($$, $3);
    }
    ;

ParseArgs:
    PARSEINT LPAR IDENTIFIER LSQ Expr RSQ RPAR {
        $$ = new_node("ParseArgs", NULL, $1.line, $1.col);
        add_child($$, new_node("Identifier", $3.id, $3.line, $3.col));
        if ($5 != NULL) add_child($$, $5);
    }
    | PARSEINT LPAR error RPAR { $$ = NULL; }
    ;

Expr:
    Assignment { $$ = $1; }
    | OpExpr   { $$ = $1; }
    ;

OpExpr:
      OpExpr PLUS OpExpr { $$ = new_node("Add", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr MINUS OpExpr { $$ = new_node("Sub", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr STAR OpExpr { $$ = new_node("Mul", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr DIV OpExpr { $$ = new_node("Div", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr MOD OpExpr { $$ = new_node("Mod", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr AND OpExpr { $$ = new_node("And", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr OR OpExpr { $$ = new_node("Or", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr XOR OpExpr { $$ = new_node("Xor", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr LSHIFT OpExpr { $$ = new_node("Lshift", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr RSHIFT OpExpr { $$ = new_node("Rshift", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr EQ OpExpr { $$ = new_node("Eq", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr GE OpExpr { $$ = new_node("Ge", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr GT OpExpr { $$ = new_node("Gt", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr LE OpExpr { $$ = new_node("Le", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr LT OpExpr { $$ = new_node("Lt", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | OpExpr NE OpExpr { $$ = new_node("Ne", NULL, $2.line, $2.col); add_child($$, $1); add_child($$, $3); }
    | MINUS OpExpr %prec MIN_UN { $$ = new_node("Minus", NULL, $1.line, $1.col); add_child($$, $2); }
    | NOT OpExpr { $$ = new_node("Not", NULL, $1.line, $1.col); add_child($$, $2); }
    | PLUS OpExpr %prec PLUS_UN { $$ = new_node("Plus", NULL, $1.line, $1.col); add_child($$, $2); }
    | LPAR Expr RPAR { $$ = $2; }
    | LPAR error RPAR { $$ = NULL; }
    | MethodInvocation { $$ = $1; }
    | ParseArgs { $$ = $1; }
    | IDENTIFIER DOTLENGTH {
        $$ = new_node("Length", NULL, $2.line, $2.col);
        add_child($$, new_node("Identifier", $1.id, $1.line, $1.col));
    }
    | IDENTIFIER { $$ = new_node("Identifier", $1.id, $1.line, $1.col); }
    | NATURAL { $$ = new_node("Natural", $1.id, $1.line, $1.col); }
    | DECIMAL { $$ = new_node("Decimal", $1.id, $1.line, $1.col); }
    | BOOLLIT { $$ = new_node("BoolLit", $1.id, $1.line, $1.col); }
    ;

%%

void yyerror(char *s) {
    has_syntax_errors = 1;
    if (yychar == STRLIT) {
        printf("Line %d, col %d: %s: %s\n", tok_line, tok_col, s, yylval.tok_info.id);
    } else {
        printf("Line %d, col %d: %s: %s\n", tok_line, tok_col, s, yytext);
    }
}

int main(int argc, char *argv[]) {
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-l") == 0) flag_l = 1;
        if (strcmp(argv[i], "-t") == 0) flag_t = 1;
        if (strcmp(argv[i], "-e1") == 0) flag_e = 1;
        if (strcmp(argv[i], "-e2") == 0) flag_e = 2;
        if (strcmp(argv[i], "-s") == 0) flag_s = 1;
    }

    if (flag_l || flag_e == 1) {
        yylex();
        return 0;
    }

    yyparse();

    if (!has_syntax_errors && ast_root != NULL) {
        if (flag_t) {
            print_ast(ast_root, 0);
        } else if (flag_s) {
            check_program(ast_root);
            print_symbol_tables();
            print_ast(ast_root, 0);
        } else {
            check_program(ast_root);
            if (semantic_errors == 0) {
                generate_program(ast_root);
            }
        }
    }

    free_ast(ast_root);
    return 0;
}