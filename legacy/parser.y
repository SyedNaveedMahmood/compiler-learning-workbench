%{
#include<bits/stdc++.h>
#include "symbol_info.hpp"
#include "symbol_table.hpp"

#define YYSTYPE symbol_info*

using namespace std;

bool skip_scope_for_next_compound = false;
std::stack<bool> scope_creation_stack;

int yyparse(void);
int yylex(void);
void yyerror(char *);

extern FILE *yyin;

ofstream outlog;
ofstream outerror;

int lines;
int error_count = 0;

symbol_table* st;

vector<string> parse_params(string param_str);
vector<string> parse_declaration_list(string decl_str, string data_type);

string get_var_type(string var_name);
bool is_function_declared(string func_name);
symbol_info* get_function_info(string func_name);
void validate_function_call(string func_name, vector<string> arg_types, vector<bool> arg_errors, int line_no);
bool is_array_variable(string var_name);
bool is_variable_declared(string var_name);
string get_expression_type(symbol_info* expr);

%}

%token IF ELSE FOR WHILE DO BREAK INT CHAR FLOAT DOUBLE VOID RETURN 
%token SWITCH CASE DEFAULT CONTINUE GOTO PRINTLN
%token CONST_INT CONST_FLOAT ID
%token ADDOP MULOP INCOP DECOP RELOP ASSIGNOP LOGICOP NOT
%token LPAREN RPAREN LCURL RCURL LTHIRD RTHIRD COMMA COLON SEMICOLON

%left LOGICOP
%left RELOP
%left ADDOP
%left MULOP
%right NOT
%nonassoc LOWER_THAN_ELSE
%nonassoc ELSE

%%

start : program
	{
		outlog<<"At line no: "<<lines<<" start : program "<<endl<<endl;
	}
	;

program : program unit
	{
		outlog<<"At line no: "<<lines<<" program : program unit "<<endl<<endl;
		outlog<<$1->getname()+"\n"+$2->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname()+"\n"+$2->getname(),"program");
	}
| unit
	{
		outlog<<"At line no: "<<lines<<" program : unit "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"program");
	}
	;

unit : var_declaration
	{
		outlog<<"At line no: "<<lines<<" unit : var_declaration "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"unit");
	}
	| func_definition
	{
		outlog<<"At line no: "<<lines<<" unit : func_definition "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"unit");
	}
	;

func_definition : type_specifier ID LPAREN parameter_list RPAREN
        {
            symbol_info* func_symbol = new symbol_info($2->getname(), "ID");
            func_symbol->set_symbol_type("Function Definition");
            func_symbol->set_return_type($1->getname());

            vector<string> params = parse_params($4->getname());
            func_symbol->set_params(params);

            symbol_info* existing = st->lookup(func_symbol);
            if (existing != nullptr) {
                outlog << "At line no: " << lines << " Multiple declaration of function " << $2->getname() << endl << endl;
                outerror << "At line no: " << lines << " Multiple declaration of function " << $2->getname() << endl << endl;
                error_count++;
            } else {
                st->insert(func_symbol);
            }

            st->enter_scope();
            skip_scope_for_next_compound = true;

            for (string param : params) {
                size_t space_pos = param.find(' ');
                if (space_pos != string::npos) {
                    string param_type = param.substr(0, space_pos);
                    string param_name = param.substr(space_pos + 1);

                    symbol_info* param_symbol = new symbol_info(param_name, "ID");
                    param_symbol->set_symbol_type("Variable");
                    param_symbol->set_return_type(param_type);
                    
                    if (!st->insert(param_symbol)) {
                        outlog << "At line no: " << lines << " Multiple declaration of variable " << param_name << " in parameter of " << $2->getname() << endl << endl;
                        outerror << "At line no: " << lines << " Multiple declaration of variable " << param_name << " in parameter of " << $2->getname() << endl << endl;
                        error_count++;
                    }
                }
            }
        }
        compound_statement
        {
            st->exit_scope();

            outlog<<"At line no: "<<lines<<" func_definition : type_specifier ID LPAREN parameter_list RPAREN compound_statement "<<endl<<endl;
            outlog<<$1->getname()<<" "<<$2->getname()<<"("<<$4->getname()<<")\n"<<$7->getname()<<endl<<endl;

            $$ = new symbol_info($1->getname()+" "+$2->getname()+"("+$4->getname()+")\n"+$7->getname(),"func_def");
        }
        | type_specifier ID LPAREN RPAREN
        {
            symbol_info* func_symbol = new symbol_info($2->getname(), "ID");
            func_symbol->set_symbol_type("Function Definition");
            func_symbol->set_return_type($1->getname());
            vector<string> empty_params;
            func_symbol->set_params(empty_params);

            symbol_info* existing = st->lookup(func_symbol);
            if (existing != nullptr) {
                outlog << "At line no: " << lines << " Multiple declaration of function " << $2->getname() << endl << endl;
                outerror << "At line no: " << lines << " Multiple declaration of function " << $2->getname() << endl << endl;
                error_count++;
            } else {
                st->insert(func_symbol);
            }

            st->enter_scope();
            skip_scope_for_next_compound = true;
        }
        compound_statement
        {
            st->exit_scope();

            outlog<<"At line no: "<<lines<<" func_definition : type_specifier ID LPAREN RPAREN compound_statement "<<endl<<endl;
            outlog<<$1->getname()<<" "<<$2->getname()<<"()\n"<<$6->getname()<<endl<<endl;

            $$ = new symbol_info($1->getname()+" "+$2->getname()+"()\n"+$6->getname(),"func_def");	
        }
 		;

parameter_list : parameter_list COMMA type_specifier ID
		{
			outlog<<"At line no: "<<lines<<" parameter_list : parameter_list COMMA type_specifier ID "<<endl<<endl;
			outlog<<$1->getname()<<","<<$3->getname()<<" "<<$4->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+","+$3->getname()+" "+$4->getname(),"param_list");
		}
		| parameter_list COMMA type_specifier
		{
			outlog<<"At line no: "<<lines<<" parameter_list : parameter_list COMMA type_specifier "<<endl<<endl;
			outlog<<$1->getname()<<","<<$3->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+","+$3->getname(),"param_list");
		}
		| type_specifier ID
		{
			outlog<<"At line no: "<<lines<<" parameter_list : type_specifier ID "<<endl<<endl;
			outlog<<$1->getname()<<" "<<$2->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+" "+$2->getname(),"param_list");
		}
		| type_specifier
		{
			outlog<<"At line no: "<<lines<<" parameter_list : type_specifier "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"param_list");
		}
		;

compound_statement
        : LCURL
            {
                if (skip_scope_for_next_compound) {
                    scope_creation_stack.push(false);
                    skip_scope_for_next_compound = false;
                } else {
                    st->enter_scope();
                    scope_creation_stack.push(true);
                }
            }
            statements RCURL
            {
                string stmts_str = $3->getname();

                bool created = scope_creation_stack.top();
                scope_creation_stack.pop();
                if (created) {
                    st->exit_scope();
                }

                outlog<<"At line no: "<<lines<<" compound_statement : LCURL statements RCURL "<<endl<<endl;
                outlog<<"{\n"<<stmts_str<<"\n}"<<endl<<endl;
                
                $$ = new symbol_info("{\n"+stmts_str+"\n}","compound_stmnt");
            }
        | LCURL
            {
                if (skip_scope_for_next_compound) {
                    scope_creation_stack.push(false);
                    skip_scope_for_next_compound = false;
                } else {
                    st->enter_scope();
                    scope_creation_stack.push(true);
                }
            }
            RCURL
            {
                bool created = scope_creation_stack.top();
                scope_creation_stack.pop();
                if (created) {
                    st->exit_scope();
                }

                outlog<<"At line no: "<<lines<<" compound_statement : LCURL RCURL "<<endl<<endl;
                outlog<<"{}"<<endl<<endl;
                
                $$ = new symbol_info("{}","compound_stmnt");
            }
        ;

var_declaration : type_specifier declaration_list SEMICOLON
		{
			outlog<<"At line no: "<<lines<<" var_declaration : type_specifier declaration_list SEMICOLON "<<endl<<endl;
			outlog<<$1->getname()<<" "<<$2->getname()<<";"<<endl<<endl;
			
			if ($1->getname() == "void") {
				outlog << "At line no: " << lines << " variable type can not be void " << endl << endl;
				outerror << "At line no: " << lines << " variable type can not be void " << endl << endl;
				error_count++;
			}
			
			vector<string> variables = parse_declaration_list($2->getname(), $1->getname());
			for (string var_info : variables) {
				size_t colon_pos = var_info.find(':');
				if (colon_pos != string::npos) {
					string var_name = var_info.substr(0, colon_pos);
					string var_type = var_info.substr(colon_pos + 1);
					
					symbol_info* var_symbol = new symbol_info(var_name, "ID");
					
					if (var_type.find('[') != string::npos) {
						var_symbol->set_symbol_type("Array");
						var_symbol->set_return_type($1->getname());
						
						size_t bracket_start = var_type.find('[');
						size_t bracket_end = var_type.find(']');
						if (bracket_start != string::npos && bracket_end != string::npos) {
							string size_str = var_type.substr(bracket_start + 1, bracket_end - bracket_start - 1);
							var_symbol->set_size(stoi(size_str));
						}
					} else {
						var_symbol->set_symbol_type("Variable");
						var_symbol->set_return_type($1->getname());
					}
					
					if (!st->insert(var_symbol)) {
						outlog << "At line no: " << lines << " Multiple declaration of variable " << var_name << endl << endl;
						outerror << "At line no: " << lines << " Multiple declaration of variable " << var_name << endl << endl;
						error_count++;
					}
				}
			}
			
			$$ = new symbol_info($1->getname()+" "+$2->getname()+";","var_decl");
		}
		;

type_specifier : INT
		{
			outlog<<"At line no: "<<lines<<" type_specifier : INT "<<endl<<endl;
			outlog<<"int"<<endl<<endl;
			
			$$ = new symbol_info("int","type_spec");
		}
		| FLOAT
		{
			outlog<<"At line no: "<<lines<<" type_specifier : FLOAT "<<endl<<endl;
			outlog<<"float"<<endl<<endl;
			
			$$ = new symbol_info("float","type_spec");
		}
		| VOID
		{
			outlog<<"At line no: "<<lines<<" type_specifier : VOID "<<endl<<endl;
			outlog<<"void"<<endl<<endl;
			
			$$ = new symbol_info("void","type_spec");
		}
		;

declaration_list : declaration_list COMMA ID
		{
			outlog<<"At line no: "<<lines<<" declaration_list : declaration_list COMMA ID "<<endl<<endl;
			outlog<<$1->getname()<<","<<$3->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+","+$3->getname(),"decl_list");
		}
		| declaration_list COMMA ID LTHIRD CONST_INT RTHIRD
		{
			outlog<<"At line no: "<<lines<<" declaration_list : declaration_list COMMA ID LTHIRD CONST_INT RTHIRD "<<endl<<endl;
			outlog<<$1->getname()<<","<<$3->getname()<<"["<<$5->getname()<<"]"<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+","+$3->getname()+"["+$5->getname()+"]","decl_list");
		}
		| ID
		{
			outlog<<"At line no: "<<lines<<" declaration_list : ID "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"decl_list");
		}
		| ID LTHIRD CONST_INT RTHIRD
		{
			outlog<<"At line no: "<<lines<<" declaration_list : ID LTHIRD CONST_INT RTHIRD "<<endl<<endl;
			outlog<<$1->getname()<<"["<<$3->getname()<<"]"<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+"["+$3->getname()+"]","decl_list");
		}
		;

statements : statement
		{
			outlog<<"At line no: "<<lines<<" statements : statement "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"stmnts");
		}
		| statements statement
		{
			outlog<<"At line no: "<<lines<<" statements : statements statement "<<endl<<endl;
			outlog<<$1->getname()<<"\n"<<$2->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+"\n"+$2->getname(),"stmnts");
		}
		;

statement : var_declaration
	  {
		outlog<<"At line no: "<<lines<<" statement : var_declaration "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"stmnt");
	  }
	  | expression_statement
	  {
		outlog<<"At line no: "<<lines<<" statement : expression_statement "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"stmnt");
	  }
	  | compound_statement
	  {
		outlog<<"At line no: "<<lines<<" statement : compound_statement "<<endl<<endl;
		outlog<<$1->getname()<<endl<<endl;
		
		$$ = new symbol_info($1->getname(),"stmnt");
	  }
	  | FOR LPAREN expression_statement expression_statement expression RPAREN statement
	  {
	    	outlog<<"At line no: "<<lines<<" statement : FOR LPAREN expression_statement expression_statement expression RPAREN statement "<<endl<<endl;
			outlog<<"for("<<$3->getname()<<$4->getname()<<$5->getname()<<")\n"<<$7->getname()<<endl<<endl;
			
			$$ = new symbol_info("for("+$3->getname()+$4->getname()+$5->getname()+")\n"+$7->getname(),"stmnt");
	  }
	  | IF LPAREN expression RPAREN statement %prec LOWER_THAN_ELSE
	  {
		outlog<<"At line no: "<<lines<<" statement : IF LPAREN expression RPAREN statement "<<endl<<endl;
		outlog<<"if("<<$3->getname()<<")\n"<<$5->getname()<<endl<<endl;
		
		$$ = new symbol_info("if("+$3->getname()+")\n"+$5->getname(),"stmnt");
	  }
	  | IF LPAREN expression RPAREN statement ELSE statement
	  {
		outlog<<"At line no: "<<lines<<" statement : IF LPAREN expression RPAREN statement ELSE statement "<<endl<<endl;
		outlog<<"if("<<$3->getname()<<")\n"<<$5->getname()<<"\nelse\n"<<$7->getname()<<endl<<endl;
		
		$$ = new symbol_info("if("+$3->getname()+")\n"+$5->getname()+"\nelse\n"+$7->getname(),"stmnt");
	  }
	  | WHILE LPAREN expression RPAREN statement
	  {
		outlog<<"At line no: "<<lines<<" statement : WHILE LPAREN expression RPAREN statement "<<endl<<endl;
		outlog<<"while("<<$3->getname()<<")\n"<<$5->getname()<<endl<<endl;
		
		$$ = new symbol_info("while("+$3->getname()+")\n"+$5->getname(),"stmnt");
	  }
	  | PRINTLN LPAREN ID RPAREN SEMICOLON
	  {
		outlog<<"At line no: "<<lines<<" statement : PRINTLN LPAREN ID RPAREN SEMICOLON "<<endl<<endl;
		outlog<<"printf("<<$3->getname()<<");"<<endl<<endl;
		
		if (!is_variable_declared($3->getname())) {
			outlog << "At line no: " << lines << " Undeclared variable " << $3->getname() << endl << endl;
			outerror << "At line no: " << lines << " Undeclared variable " << $3->getname() << endl << endl;
			error_count++;
		}
		
		$$ = new symbol_info("printf("+$3->getname()+");","stmnt");
	  }
  | RETURN expression SEMICOLON
  {
	outlog<<"At line no: "<<lines<<" statement : RETURN expression SEMICOLON "<<endl<<endl;
	outlog<<"return "<<$2->getname()<<";"<<endl<<endl;
	
	$$ = new symbol_info("return "+$2->getname()+";","stmnt");
  }
  ;

expression_statement : SEMICOLON
		{
			outlog<<"At line no: "<<lines<<" expression_statement : SEMICOLON "<<endl<<endl;
			outlog<<";"<<endl<<endl;
			
			$$ = new symbol_info(";","expr_stmnt");
		}
		| expression SEMICOLON
		{
			outlog<<"At line no: "<<lines<<" expression_statement : expression SEMICOLON "<<endl<<endl;
			outlog<<$1->getname()<<";"<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+";","expr_stmnt");
		}
		;

variable : ID
		{
			outlog<<"At line no: "<<lines<<" variable : ID "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			bool error_found = false;
			
			if (!is_variable_declared($1->getname())) {
				outlog << "At line no: " << lines << " Undeclared variable " << $1->getname() << endl << endl;
				outerror << "At line no: " << lines << " Undeclared variable " << $1->getname() << endl << endl;
				error_count++;
				error_found = true;
				$$ = new symbol_info($1->getname(), "var");
				$$->set_return_type("error");
			} else {
				$$ = new symbol_info($1->getname(), "var");
				$$->set_return_type(get_var_type($1->getname()));
				
				if (is_array_variable($1->getname())) {
					outlog << "At line no: " << lines << " variable is of array type : " << $1->getname() << endl << endl;
					outerror << "At line no: " << lines << " variable is of array type : " << $1->getname() << endl << endl;
					error_count++;
					error_found = true;
				}
			}
		
			$$->set_size(error_found ? 1 : 0);
		}
		| ID LTHIRD expression RTHIRD
		{
			outlog<<"At line no: "<<lines<<" variable : ID LTHIRD expression RTHIRD "<<endl<<endl;
			outlog<<$1->getname()<<"["<<$3->getname()<<"]"<<endl<<endl;
			
			bool error_found = false;
			
			if (!is_variable_declared($1->getname())) {
				outlog << "At line no: " << lines << " Undeclared variable " << $1->getname() << endl << endl;
				outerror << "At line no: " << lines << " Undeclared variable " << $1->getname() << endl << endl;
				error_count++;
				error_found = true;
				$$ = new symbol_info($1->getname()+"["+$3->getname()+"]", "var");
				$$->set_return_type("error");
			} else if (!is_array_variable($1->getname())) {
				outlog << "At line no: " << lines << " variable is not of array type : " << $1->getname() << endl << endl;
				outerror << "At line no: " << lines << " variable is not of array type : " << $1->getname() << endl << endl;
				error_count++;
				error_found = true;
				$$ = new symbol_info($1->getname()+"["+$3->getname()+"]", "var");
				$$->set_return_type(get_var_type($1->getname()));
			} else {
				string index_type = get_expression_type($3);
				if (index_type != "int") {
					outlog << "At line no: " << lines << " array index is not of integer type : " << $1->getname() << endl << endl;
					outerror << "At line no: " << lines << " array index is not of integer type : " << $1->getname() << endl << endl;
					error_count++;
					error_found = true;
				}
				
				$$ = new symbol_info($1->getname()+"["+$3->getname()+"]", "var");
				$$->set_return_type(get_var_type($1->getname()));
			}
			

			$$->set_size(error_found ? 1 : 0);
		}
		;

expression : logic_expression
		{
			outlog<<"At line no: "<<lines<<" expression : logic_expression "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"expr");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| variable ASSIGNOP logic_expression
		{
			outlog<<"At line no: "<<lines<<" expression : variable ASSIGNOP logic_expression "<<endl<<endl;
			outlog<<$1->getname()<<"="<<$3->getname()<<endl<<endl;
			
			string var_type = $1->get_return_type();
			string expr_type = $3->get_return_type();
			
			if (var_type != "error" && expr_type != "error") {
				if (var_type == "int" && expr_type == "float") {
					outlog << "At line no: " << lines << " Warning: Assignment of float value into variable of integer type " << endl << endl;
					outerror << "At line no: " << lines << " Warning: Assignment of float value into variable of integer type " << endl << endl;
					error_count++;
				}
			}
			
			if (expr_type == "void") {
				outlog << "At line no: " << lines << " operation on void type " << endl << endl;
				outerror << "At line no: " << lines << " operation on void type " << endl << endl;
				error_count++;
			}
			
			$$ = new symbol_info($1->getname()+"="+$3->getname(),"expr");
			$$->set_return_type(var_type);
			 
			$$->set_size($1->get_size() || $3->get_size() ? 1 : 0);
		}
		;

logic_expression : rel_expression
		{
			outlog<<"At line no: "<<lines<<" logic_expression : rel_expression "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"logic_expr");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| rel_expression LOGICOP rel_expression
		{
			outlog<<"At line no: "<<lines<<" logic_expression : rel_expression LOGICOP rel_expression "<<endl<<endl;
			outlog<<$1->getname()<<$2->getname()<<$3->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+$2->getname()+$3->getname(),"logic_expr");
			$$->set_return_type("int");
			
			$$->set_size($1->get_size() || $3->get_size() ? 1 : 0);
		}
		;

rel_expression : simple_expression
		{
			outlog<<"At line no: "<<lines<<" rel_expression : simple_expression "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"rel_expr");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| simple_expression RELOP simple_expression
		{
			outlog<<"At line no: "<<lines<<" rel_expression : simple_expression RELOP simple_expression "<<endl<<endl;
			outlog<<$1->getname()<<$2->getname()<<$3->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+$2->getname()+$3->getname(),"rel_expr");
			$$->set_return_type("int");

			$$->set_size($1->get_size() || $3->get_size() ? 1 : 0);
		}
		;

simple_expression : term
		{
			outlog<<"At line no: "<<lines<<" simple_expression : term "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"simple_expr");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| simple_expression ADDOP term
		{
			outlog<<"At line no: "<<lines<<" simple_expression : simple_expression ADDOP term "<<endl<<endl;
			outlog<<$1->getname()<<$2->getname()<<$3->getname()<<endl<<endl;
			
			string left_type = $1->get_return_type();
			string right_type = $3->get_return_type();
			string result_type = "int";
			
			if (left_type == "void" || right_type == "void") {
				outlog << "At line no: " << lines << " operation on void type " << endl << endl;
				outerror << "At line no: " << lines << " operation on void type " << endl << endl;
				error_count++;
				result_type = "error";
			} else if (left_type == "float" || right_type == "float") {
				result_type = "float";
			}
			
			$$ = new symbol_info($1->getname()+$2->getname()+$3->getname(),"simple_expr");
			$$->set_return_type(result_type);
			
			$$->set_size($1->get_size() || $3->get_size() ? 1 : 0);
		}
		;

term : unary_expression
{
    outlog<<"At line no: "<<lines<<" term : unary_expression "<<endl<<endl;
    outlog<<$1->getname()<<endl<<endl;

    $$ = new symbol_info($1->getname(),"term");
    $$->set_return_type($1->get_return_type());
    $$->set_size($1->get_size()); 
}
| term MULOP unary_expression
{
    outlog<<"At line no: "<<lines<<" term : term MULOP unary_expression "<<endl<<endl;
    outlog<<$1->getname()<<$2->getname()<<$3->getname()<<endl<<endl;

    string left_type  = $1->get_return_type();
    string right_type = $3->get_return_type();
    string result_type = "int";
    bool error_found = $1->get_size() || $3->get_size();

    if ($2->getname() == "%") {
    
        if (left_type != "int" || right_type != "int") {
            outlog << "At line no: " << lines << " Modulus operator on non integer type " << endl << endl;
            outerror << "At line no: " << lines << " Modulus operator on non integer type " << endl << endl;
            error_count++;
            result_type = "error";
            error_found = true;
        } else if ($3->getname() == "0") {
            outlog << "At line no: " << lines << " Modulus by 0 " << endl << endl;
            outerror << "At line no: " << lines << " Modulus by 0 " << endl << endl;
            error_count++;
            result_type = "error";
            error_found = true;
        }
    }
    else if ($2->getname() == "/") {

        if (left_type == "void" || right_type == "void") {
            outlog << "At line no: " << lines << " operation on void type " << endl << endl;
            outerror << "At line no: " << lines << " operation on void type " << endl << endl;
            error_count++;
            result_type = "error";
            error_found = true;
        } else {
            bool isZero = false;
            string rhs = $3->getname();

            if (right_type == "int") {
                
                if (rhs == "0") isZero = true;
            } else if (right_type == "float") {
                
                try {
                    double v = std::stod(rhs);
                    if (v == 0.0) isZero = true;
                } catch (...) {
                
                }
            }

            if (isZero) {
                outlog << "At line no: " << lines << " Division by 0 " << endl << endl;
                outerror << "At line no: " << lines << " Division by 0 " << endl << endl;
                error_count++;
                result_type = "error";
                error_found = true;
            } else if (left_type == "float" || right_type == "float") {
                
                result_type = "float";
            }
        }
    }
    else {
        if (left_type == "void" || right_type == "void") {
            outlog << "At line no: " << lines << " operation on void type " << endl << endl;
            outerror << "At line no: " << lines << " operation on void type " << endl << endl;
            error_count++;
            result_type = "error";
            error_found = true;
        } else if (left_type == "float" || right_type == "float") {
            result_type = "float";
        }
    }

    $$ = new symbol_info($1->getname()+$2->getname()+$3->getname(),"term");
    $$->set_return_type(result_type);
    $$->set_size(error_found ? 1 : 0);
}
;


unary_expression : ADDOP unary_expression
		{
			outlog<<"At line no: "<<lines<<" unary_expression : ADDOP unary_expression "<<endl<<endl;
			outlog<<$1->getname()<<$2->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+$2->getname(),"unary_expr");
			$$->set_return_type($2->get_return_type());
			$$->set_size($2->get_size()); 
		}
		| NOT unary_expression
		{
			outlog<<"At line no: "<<lines<<" unary_expression : NOT unary_expression "<<endl<<endl;
			outlog<<"!"<<$2->getname()<<endl<<endl;
			
			$$ = new symbol_info("!"+$2->getname(),"unary_expr");
			$$->set_return_type("int");
			$$->set_size($2->get_size()); 
		}
		| factor
		{
			outlog<<"At line no: "<<lines<<" unary_expression : factor "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"unary_expr");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		;

factor : variable
		{
			outlog<<"At line no: "<<lines<<" factor : variable "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"factor");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| ID LPAREN argument_list RPAREN
		{
			outlog<<"At line no: "<<lines<<" factor : ID LPAREN argument_list RPAREN "<<endl<<endl;
			outlog<<$1->getname()<<"("<<$3->getname()<<")"<<endl<<endl;
			
			string return_type = "int";   
			bool error_found = false;
			
			if (!is_function_declared($1->getname())) {
				outlog << "At line no: " << lines << " Undeclared function: " << $1->getname() << endl << endl;
				outerror << "At line no: " << lines << " Undeclared function: " << $1->getname() << endl << endl;
				error_count++;
				return_type = "error";
				error_found = true;
			} else {
				
				vector<string> arg_types;
				vector<bool> arg_errors;
				string args_str = $3->getname();
				if (!args_str.empty()) {
					stringstream ss(args_str);
					string arg;
					vector<string> arg_strs;
		
					size_t pos = 0;
					string token;
					while ((pos = args_str.find(",")) != string::npos) {
						token = args_str.substr(0, pos);
						arg_strs.push_back(token);
						args_str.erase(0, pos + 1);
					}
					arg_strs.push_back(args_str); 
			
					for (size_t i = 0; i < arg_strs.size(); i++) {
				
						if (arg_strs[i].find('.') != string::npos || 
							arg_strs[i].find('e') != string::npos || 
							arg_strs[i].find('E') != string::npos) {
							arg_types.push_back("float");
							arg_errors.push_back(false);
						} 
			
						else {
							bool all_digits = true;
							for (char c : arg_strs[i]) {
								if (!isdigit(c)) {
									all_digits = false;
									break;
								}
							}
							if (all_digits && !arg_strs[i].empty()) {
								arg_types.push_back("int");
								arg_errors.push_back(false);
							} else {
								symbol_info* temp = new symbol_info(arg_strs[i], "expr");
								string expr_type = get_expression_type(temp);
								
								if (is_variable_declared(arg_strs[i]) && is_array_variable(arg_strs[i]) && 
									arg_strs[i].find('[') == string::npos) {
									arg_errors.push_back(true);  
								} else {
									arg_errors.push_back(false);
								}
								
								arg_types.push_back(expr_type);
								delete temp;
							}
						}
					}
				}
				
				validate_function_call($1->getname(), arg_types, arg_errors, lines);
				
				symbol_info* func_info = get_function_info($1->getname());
				if (func_info != nullptr) {
					return_type = func_info->get_return_type();
				}
			}
			
			$$ = new symbol_info($1->getname()+"("+$3->getname()+")","factor");
			$$->set_return_type(return_type);
			$$->set_size(error_found ? 1 : 0);
		}
		| LPAREN expression RPAREN
		{
			outlog<<"At line no: "<<lines<<" factor : LPAREN expression RPAREN "<<endl<<endl;
			outlog<<"("<<$2->getname()<<")"<<endl<<endl;
			
			$$ = new symbol_info("("+$2->getname()+")","factor");
			$$->set_return_type($2->get_return_type());
			$$->set_size($2->get_size()); 
		}
		| CONST_INT
		{
			outlog<<"At line no: "<<lines<<" factor : CONST_INT "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"factor");
			$$->set_return_type("int");
			$$->set_size(0); 
		}
		| CONST_FLOAT
		{
			outlog<<"At line no: "<<lines<<" factor : CONST_FLOAT "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"factor");
			$$->set_return_type("float");
			$$->set_size(0); 
		}
		| variable INCOP
		{
			outlog<<"At line no: "<<lines<<" factor : variable INCOP "<<endl<<endl;
			outlog<<$1->getname()<<"++"<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+"++","factor");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		| variable DECOP
		{
			outlog<<"At line no: "<<lines<<" factor : variable DECOP "<<endl<<endl;
			outlog<<$1->getname()<<"--"<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+"--","factor");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		;

argument_list : arguments
		{
			outlog<<"At line no: "<<lines<<" argument_list : arguments "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"arg_list");
			$$->set_size($1->get_size()); 
		}
		|
		{
			outlog<<"At line no: "<<lines<<" argument_list : "<<endl<<endl;
			outlog<<""<<endl<<endl;
			
			$$ = new symbol_info("","arg_list");
			$$->set_size(0); 
		}
		;

arguments : arguments COMMA logic_expression
		{
			outlog<<"At line no: "<<lines<<" arguments : arguments COMMA logic_expression "<<endl<<endl;
			outlog<<$1->getname()<<","<<$3->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname()+","+$3->getname(),"args");
			
			$$->set_size($1->get_size() || $3->get_size() ? 1 : 0);
		}
		| logic_expression
		{
			outlog<<"At line no: "<<lines<<" arguments : logic_expression "<<endl<<endl;
			outlog<<$1->getname()<<endl<<endl;
			
			$$ = new symbol_info($1->getname(),"args");
			$$->set_return_type($1->get_return_type());
			$$->set_size($1->get_size()); 
		}
		;

%%

int main(int argc, char *argv[])
{
	if(argc != 2) 
	{
		cout<<"Usage: ./a.out <input file>"<<endl;
		return 0;
	}
	yyin = fopen(argv[1], "r");
	outlog.open("parser_log.txt", ios::trunc);
	outerror.open("parser_errors.txt", ios::trunc);
	
	if(yyin == NULL)
	{
		cout<<"Couldn't open file"<<endl;
		return 0;
	}
	
	st = new symbol_table(10);
	st->set_log_file(&outlog);
	st->enter_scope();
	
	lines = 1;
	yyparse();
	
	outlog << "Symbol Table" << endl << endl;
	st->print_all_scopes(outlog);
	
	outlog<<"\nTotal lines: "<<lines<<endl;
	outlog<<"Total errors: "<<error_count<<endl;
	
	outerror<<"Total errors: "<<error_count<<endl;
	
	outlog.close();
	outerror.close();
	
	fclose(yyin);
	
	delete st;
	
	return 0;
}

void yyerror(char *s)
{
	cout<<"Error: "<<s<<endl;
}

vector<string> parse_params(string param_str) 
{
	vector<string> params;
	if (param_str.empty()) return params;
	
	string processed = "";
	for (char c : param_str) {
		if (c == ',') {
			processed += ", ";
		} else {
			processed += c;
		}
	}
	
	size_t start = 0;
	size_t end = processed.find(", ");
	
	while (end != string::npos) {
		params.push_back(processed.substr(start, end - start));
		start = end + 2;
		end = processed.find(", ", start);
	}
	
	params.push_back(processed.substr(start));
	
	return params;
}

vector<string> parse_declaration_list(string decl_str, string data_type) 
{
	vector<string> variables;
	if (decl_str.empty()) return variables;
	
	size_t start = 0;
	size_t end = decl_str.find(',');
	
	while (end != string::npos) {
        string var = decl_str.substr(start, end - start);
        
        var.erase(0, var.find_first_not_of(" \t\n\r"));
        var.erase(var.find_last_not_of(" \t\n\r") + 1);
        
        string trimmed_var = var;
        size_t bracket_pos = var.find('[');
        if (bracket_pos != string::npos) {
            trimmed_var = var.substr(0, bracket_pos);
        }
        variables.push_back(trimmed_var + ":" + var);
		start = end + 1;
		end = decl_str.find(',', start);
	}
	
	string var = decl_str.substr(start);
    
    var.erase(0, var.find_first_not_of(" \t\n\r"));
    var.erase(var.find_last_not_of(" \t\n\r") + 1);
    string trimmed_var = var;
    size_t bracket_pos = var.find('[');
    if (bracket_pos != string::npos) {
        trimmed_var = var.substr(0, bracket_pos);
    }
    variables.push_back(trimmed_var + ":" + var);
	
	return variables;
}

string get_var_type(string var_name)
{
	symbol_info* temp = new symbol_info(var_name, "ID");
	symbol_info* found = st->lookup(temp);
	delete temp;
	
	if (found != nullptr) {
		return found->get_return_type();
	}
	return "error";
}

bool is_function_declared(string func_name)
{
	symbol_info* temp = new symbol_info(func_name, "ID");
	symbol_info* found = st->lookup(temp);
	delete temp;
	
	return (found != nullptr && found->get_symbol_type() == "Function Definition");
}

symbol_info* get_function_info(string func_name)
{
	symbol_info* temp = new symbol_info(func_name, "ID");
	symbol_info* found = st->lookup(temp);
	delete temp;
	
	if (found != nullptr && found->get_symbol_type() == "Function Definition") {
		return found;
	}
	return nullptr;
}

void validate_function_call(string func_name, vector<string> arg_types, vector<bool> arg_errors, int line_no)
{
	symbol_info* func_info = get_function_info(func_name);
	if (func_info == nullptr) return;
	
	vector<string> params = func_info->get_params();
	
	if (params.size() != arg_types.size()) {
		outlog << "At line no: " << line_no << " Inconsistencies in number of arguments in function call: " << func_name << endl << endl;
		outerror << "At line no: " << line_no << " Inconsistencies in number of arguments in function call: " << func_name << endl << endl;
		error_count++;
		return;
	}
	
	for (size_t i = 0; i < params.size(); i++) {
		string param = params[i];
		size_t space_pos = param.find(' ');
		if (space_pos != string::npos) {
			string param_type = param.substr(0, space_pos);
			
			if (!arg_errors[i] && param_type != arg_types[i] && arg_types[i] != "error") {
				outlog << "At line no: " << line_no << " argument " << (i+1) << " type mismatch in function call: " << func_name << endl << endl;
				outerror << "At line no: " << line_no << " argument " << (i+1) << " type mismatch in function call: " << func_name << endl << endl;
				error_count++;
			}
		}
	}
}

bool is_array_variable(string var_name)
{
	symbol_info* temp = new symbol_info(var_name, "ID");
	symbol_info* found = st->lookup(temp);
	delete temp;
	
	return (found != nullptr && found->get_symbol_type() == "Array");
}

bool is_variable_declared(string var_name)
{
	symbol_info* temp = new symbol_info(var_name, "ID");
	symbol_info* found = st->lookup(temp);
	delete temp;
	
	return (found != nullptr);
}

string get_expression_type(symbol_info* expr)
{
    if (expr == nullptr) return "error";
    
    
    string return_type = expr->get_return_type();
    if (!return_type.empty() && return_type != "error") {
        return return_type;
    }
    
    string expr_text = expr->getname();
    

    if (expr_text.find('.') != string::npos || expr_text.find('e') != string::npos || expr_text.find('E') != string::npos) {
        return "float";
    }
    
    
    bool all_digits = true;
    for (char c : expr_text) {
        if (!isdigit(c)) {
            all_digits = false;
            break;
        }
    }
    if (all_digits && !expr_text.empty()) {
        return "int";
    }
    

    if (expr_text.find_first_of("+-*/%()[]") == string::npos) {
        if (is_variable_declared(expr_text)) {
            return get_var_type(expr_text);
        }
    }
    

    size_t bracket_pos = expr_text.find('[');
    if (bracket_pos != string::npos) {
        string var_name = expr_text.substr(0, bracket_pos);
        if (is_variable_declared(var_name)) {
            return get_var_type(var_name);
        }
    }

    return return_type.empty() ? "int" : return_type;
}
