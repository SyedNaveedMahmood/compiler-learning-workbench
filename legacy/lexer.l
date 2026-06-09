%option noyywrap

%{
#include<bits/stdc++.h>

#include "symbol_info.hpp"

#define YYSTYPE symbol_info*

#include "y.tab.h"

extern YYSTYPE yylval;

using namespace std;

void yyerror(char *);


string loglist;

extern int lines;

extern ofstream outlog;

%}

/* Regular Definitions */

delim	 [ \t\v\r]

/* write regular expressions for whitespace and newline */
ws		{delim}+

newline	[\n]

letter_	[A-Za-z_]
digit	[0-9]

/* write regular expressions for id, float and integers */
id		{letter_}({letter_}|{digit})*
const_int	{digit}+
const_float	{digit}*"."{digit}+([eE][+-]?{digit}+)?|{digit}+[eE][+-]?{digit}+


%%

{ws}		{ /* ignore whitespace */ }
{newline}	{ lines++; }

"if"        { return IF; }
"else"      { return ELSE; }
"for"       { return FOR; }
"while"     { return WHILE; }
"do"        { return DO; }
"break"     { return BREAK; }
"int"       { return INT; }
"char"      { return CHAR; }
"float"     { return FLOAT; }
"double"    { return DOUBLE; }
"void"      { return VOID; }
"return"    { return RETURN; }
"switch"    { return SWITCH; }
"case"      { return CASE; }
"default"   { return DEFAULT; }
"continue"  { return CONTINUE; }
"goto"      { return GOTO; }
"printf"    { return PRINTLN; }

{const_int}  {
                symbol_info *s = new symbol_info((string)yytext,"CONST_INT");
                yylval = (YYSTYPE)s;
                return CONST_INT;
            }

{const_float} {
                symbol_info *s = new symbol_info((string)yytext,"CONST_FLOAT");
                yylval = (YYSTYPE)s;
                return CONST_FLOAT;
            }

"+"|"-"	    {
                symbol_info *s = new symbol_info((string)yytext,"ADDOP");
                yylval = (YYSTYPE)s;
                return ADDOP;
		    }

"*"|"/"|"%" {
                symbol_info *s = new symbol_info((string)yytext,"MULOP");
                yylval = (YYSTYPE)s;
                return MULOP;
            }

"++"        {
                symbol_info *s = new symbol_info((string)yytext,"INCOP");
                yylval = (YYSTYPE)s;
                return INCOP;
            }

"--"        {
                symbol_info *s = new symbol_info((string)yytext,"DECOP");
                yylval = (YYSTYPE)s;
                return DECOP;
            }

"<"|"<="|">"|">=" {
                symbol_info *s = new symbol_info((string)yytext,"RELOP");
                yylval = (YYSTYPE)s;
                return RELOP;
            }

"=="|"!="   {
                symbol_info *s = new symbol_info((string)yytext,"RELOP");
                yylval = (YYSTYPE)s;
                return RELOP;
            }

"="         {
                symbol_info *s = new symbol_info((string)yytext,"ASSIGNOP");
                yylval = (YYSTYPE)s;
                return ASSIGNOP;
            }

"&&"        {
                symbol_info *s = new symbol_info((string)yytext,"LOGICOP");
                yylval = (YYSTYPE)s;
                return LOGICOP;
            }

"||"        {
                symbol_info *s = new symbol_info((string)yytext,"LOGICOP");
                yylval = (YYSTYPE)s;
                return LOGICOP;
            }

"!"         { return NOT; }
"("         { return LPAREN; }
")"         { return RPAREN; }
"{"         { return LCURL; }
"}"         { return RCURL; }
"["         { return LTHIRD; }
"]"         { return RTHIRD; }
","         { return COMMA; }
":"         { return COLON; }
";"         { return SEMICOLON; }

{id}       {
                symbol_info *s = new symbol_info((string)yytext,"ID");
                yylval = (YYSTYPE)s;
                return ID;
            }

.           { /* Ignore unrecognized characters */ }

%%
