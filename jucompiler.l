/* João Almeida 2023210134 Rúben Cadete 2023210177 */

%option noyywrap
%option nounput
%option noinput

%{
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "ast.h"
#include "y.tab.h"

int line = 1;
int col  = 1;
int tok_line, tok_col;
extern int flag_l;

#define STRBUF_MAX 65536
char strbuf[STRBUF_MAX];
int  strbuf_len = 0;
int  str_has_invalid_escape = 0;

#define SAVE_POS() do { \
    tok_line = line; \
    tok_col = col; \
    yylval.tok_info.line = line; \
    yylval.tok_info.col = col; \
} while(0)

#define ADV() do { col += yyleng; } while(0)

#define TOK(name) do { \
    if (flag_l) printf("%s\n", #name); \
    SAVE_POS(); \
    yylval.tok_info.id = NULL; \
    ADV(); \
    return name; \
} while(0)

#define TOKV(name, val, node_cat) do { \
    if (flag_l) printf("%s(%s)\n", #name, val); \
    SAVE_POS(); \
    if (node_cat != NULL) { yylval.tok_info.id = strdup(val); } \
    else { yylval.tok_info.id = NULL; } \
    ADV(); \
    return name; \
} while(0)

%}

digit      [0-9]
digits     {digit}({digit}|_)*{digit}|{digit}
letter     [a-zA-Z_$]
alnum      [a-zA-Z0-9_$]
exponent   [eE][+\-]?{digits}
natural    0|[1-9]({digit}|_)*{digit}|[1-9]
decimal    {digits}\.({digits})?({exponent})?|\.{digits}({exponent})?|{digits}{exponent}
identifier {letter}{alnum}*

%x COMMENT_BLOCK
%x STRING_LIT
%x LINE_COMMENT

%%

\r\n            { line++; col = 1; }
\n              { line++; col = 1; }
\r              { line++; col = 1; }
[ \t\f\v]+      { col += yyleng; }

"//"                  { col += yyleng; BEGIN(LINE_COMMENT); }
<LINE_COMMENT>\r\n    { line++; col = 1; BEGIN(INITIAL); }
<LINE_COMMENT>\n      { line++; col = 1; BEGIN(INITIAL); }
<LINE_COMMENT>\r      { line++; col = 1; BEGIN(INITIAL); }
<LINE_COMMENT>.       { col++; }

"/*"                   { SAVE_POS(); ADV(); BEGIN(COMMENT_BLOCK); }
<COMMENT_BLOCK>"*/"    { col += yyleng; BEGIN(INITIAL); }
<COMMENT_BLOCK>\r\n    { line++; col = 1; }
<COMMENT_BLOCK>\n      { line++; col = 1; }
<COMMENT_BLOCK>\r      { line++; col = 1; }
<COMMENT_BLOCK>.       { col++; }
<COMMENT_BLOCK><<EOF>> {
    printf("Line %d, col %d: unterminated comment\n", tok_line, tok_col);
    SAVE_POS();
    return 0;
}

\"  {
    SAVE_POS();
    col++;
    strbuf[0]  = '"';
    strbuf_len = 1;
    str_has_invalid_escape = 0;
    BEGIN(STRING_LIT);
}

<STRING_LIT>\\[fnrt\\"] {
    if (strbuf_len + yyleng < STRBUF_MAX) {
        memcpy(strbuf + strbuf_len, yytext, yyleng);
        strbuf_len += yyleng;
    }
    col += yyleng;
}

<STRING_LIT>(\\\r\n|\\\n|\\\r) {
    printf("Line %d, col %d: invalid escape sequence (\\)\n", line, col);
    str_has_invalid_escape = 1;
    printf("Line %d, col %d: unterminated string literal\n", tok_line, tok_col);
    line++; col = 1;
    BEGIN(INITIAL);
}

<STRING_LIT>\\[^\n\r] {
    printf("Line %d, col %d: invalid escape sequence (%s)\n", line, col, yytext);
    str_has_invalid_escape = 1;
    col += yyleng;
}

<STRING_LIT>(\r\n|\n|\r) {
    printf("Line %d, col %d: unterminated string literal\n", tok_line, tok_col);
    line++; col = 1;
    BEGIN(INITIAL);
}

<STRING_LIT>\" {
    col++;
    if (!str_has_invalid_escape) {
        strbuf[strbuf_len++] = '"';
        strbuf[strbuf_len]   = '\0';
        if (flag_l) printf("STRLIT(%s)\n", strbuf);
        yylval.tok_info.id = strdup(strbuf);
        BEGIN(INITIAL);
        return STRLIT;
    }
    BEGIN(INITIAL);
}

<STRING_LIT><<EOF>> {
    printf("Line %d, col %d: unterminated string literal\n", tok_line, tok_col);
    SAVE_POS();
    return 0;
}

<STRING_LIT>[^\\\"\n\r]+ {
    if (strbuf_len + yyleng < STRBUF_MAX) {
        memcpy(strbuf + strbuf_len, yytext, yyleng);
        strbuf_len += yyleng;
    }
    col += yyleng;
}

"System.out.print"   { SAVE_POS(); TOK(PRINT); }
"Integer.parseInt"   { SAVE_POS(); TOK(PARSEINT); }
".length"            { SAVE_POS(); TOK(DOTLENGTH); }

"boolean"   { SAVE_POS(); TOK(BOOL); }
"class"     { SAVE_POS(); TOK(CLASS); }
"double"    { SAVE_POS(); TOK(DOUBLE); }
"else"      { SAVE_POS(); TOK(ELSE); }
"if"        { SAVE_POS(); TOK(IF); }
"int"       { SAVE_POS(); TOK(INT); }
"public"    { SAVE_POS(); TOK(PUBLIC); }
"return"    { SAVE_POS(); TOK(RETURN); }
"static"    { SAVE_POS(); TOK(STATIC); }
"void"      { SAVE_POS(); TOK(VOID); }
"while"     { SAVE_POS(); TOK(WHILE); }
"String"    { SAVE_POS(); TOK(STRING); }

"true"      { SAVE_POS(); TOKV(BOOLLIT, yytext, "BoolLit"); }
"false"     { SAVE_POS(); TOKV(BOOLLIT, yytext, "BoolLit"); }

"null"|"Integer"|"System"|"++"|"--"|"abstract"|"assert"|"break"|"byte"|"case"|"catch"|"char"|"const"|"continue"|"default"|"do"|"enum"|"extends"|"final"|"finally"|"float"|"for"|"goto"|"implements"|"import"|"instanceof"|"interface"|"long"|"native"|"new"|"package"|"private"|"protected"|"short"|"strictfp"|"super"|"switch"|"synchronized"|"this"|"throw"|"throws"|"transient"|"try"|"volatile" {
    SAVE_POS(); TOKV(RESERVED, yytext, NULL);
}

"&&"   { SAVE_POS(); TOK(AND); }
"||"   { SAVE_POS(); TOK(OR); }
"=="   { SAVE_POS(); TOK(EQ); }
"!="   { SAVE_POS(); TOK(NE); }
">="   { SAVE_POS(); TOK(GE); }
"<="   { SAVE_POS(); TOK(LE); }
"->"   { SAVE_POS(); TOK(ARROW); }
"<<"   { SAVE_POS(); TOK(LSHIFT); }
">>"   { SAVE_POS(); TOK(RSHIFT); }

"="   { SAVE_POS(); TOK(ASSIGN); }
"*"   { SAVE_POS(); TOK(STAR); }
","   { SAVE_POS(); TOK(COMMA); }
"/"   { SAVE_POS(); TOK(DIV); }
">"   { SAVE_POS(); TOK(GT); }
"<"   { SAVE_POS(); TOK(LT); }
"{"   { SAVE_POS(); TOK(LBRACE); }
"("   { SAVE_POS(); TOK(LPAR); }
"["   { SAVE_POS(); TOK(LSQ); }
"-"   { SAVE_POS(); TOK(MINUS); }
"%"   { SAVE_POS(); TOK(MOD); }
"!"   { SAVE_POS(); TOK(NOT); }
"+"   { SAVE_POS(); TOK(PLUS); }
"}"   { SAVE_POS(); TOK(RBRACE); }
")"   { SAVE_POS(); TOK(RPAR); }
"]"   { SAVE_POS(); TOK(RSQ); }
";"   { SAVE_POS(); TOK(SEMICOLON); }
"^"   { SAVE_POS(); TOK(XOR); }

{decimal}    { SAVE_POS(); TOKV(DECIMAL, yytext, "Decimal"); }
{natural}    { SAVE_POS(); TOKV(NATURAL, yytext, "Natural"); }
{identifier} { SAVE_POS(); TOKV(IDENTIFIER, yytext, "Identifier"); }

<INITIAL,LINE_COMMENT><<EOF>> {
    SAVE_POS();
    return 0;
}

.  {
    SAVE_POS();
    printf("Line %d, col %d: illegal character (%s)\n", line, col, yytext);
    col++;
}

%%