#ifndef LEGACY_SYMBOL_INFO_HPP
#define LEGACY_SYMBOL_INFO_HPP

#include<bits/stdc++.h>
using namespace std;

class symbol_info
{
private:
    string name;
    string type;
    
    
    string symbol_type;   
    string return_type;   
    vector<string> parameters;
    int array_size;         
    symbol_info* next;      

public:
    symbol_info(string name, string type)
    {
        this->name = name;
        this->type = type;
        this->symbol_type = "";
        this->return_type = "";
        this->array_size = -1;
        this->next = nullptr;
    }
    
    
    string getname()
    {
        return name;
    }
    string get_name()
    {
        return name;
    }
    string get_type()
    {
        return type;
    }
    void set_name(string name)
    {
        this->name = name;
    }
    void set_type(string type)
    {
        this->type = type;
    }
    
    
    string get_symbol_type()
    {
        return symbol_type;
    }
    void set_symbol_type(string symbol_type)
    {
        this->symbol_type = symbol_type;
    }
    
    
    string get_return_type()
    {
        return return_type;
    }
    void set_return_type(string return_type)
    {
        this->return_type = return_type;
    }
    
    
    vector<string> get_params()
    {
        return parameters;
    }
    void set_params(vector<string> params)
    {
        this->parameters = params;
    }
    void add_param(string param)
    {
        this->parameters.push_back(param);
    }
    
    
    int get_size()
    {
        return array_size;
    }
    void set_size(int size)
    {
        this->array_size = size;
    }
    
    
    symbol_info* get_next()
    {
        return next;
    }
    void set_next(symbol_info* next)
    {
        this->next = next;
    }

    ~symbol_info()
    {
        
    }
};

#endif
