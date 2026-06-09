#include "scope_table.hpp"

class symbol_table
{
private:
    scope_table *current_scope;
    int bucket_count;
    int current_scope_id;
    ofstream* log_file;

public:
    symbol_table(int bucket_count);
    ~symbol_table();
    void enter_scope();
    void exit_scope();
    bool insert(symbol_info* symbol);
    symbol_info* lookup(symbol_info* symbol);
    void print_current_scope();
    void print_all_scopes(ofstream& outlog);
    void set_log_file(ofstream* log);

    
};


symbol_table::symbol_table(int bucket_count)
{
    this->bucket_count = bucket_count;
    this->current_scope_id = 0;
    this->current_scope = nullptr;
    this->log_file = nullptr;
    
}

symbol_table::~symbol_table()
{
    while (current_scope != nullptr)
    {
        scope_table* temp = current_scope;
        current_scope = current_scope->get_parent_scope();
        delete temp;
    }
}

void symbol_table::set_log_file(ofstream* log)
{
    this->log_file = log;
}

void symbol_table::enter_scope()
{
    current_scope_id++;
    scope_table* new_scope = new scope_table(bucket_count, current_scope_id, current_scope);
    current_scope = new_scope;
    if (log_file)
    {
        *log_file << "New ScopeTable with ID " << current_scope_id << " created" << endl << endl;
    }
}

void symbol_table::exit_scope()
{
    if (current_scope == nullptr) return;
    
    if (log_file)
    {
        print_all_scopes(*log_file);
        *log_file << "Scopetable with ID " << current_scope->get_unique_id() << " removed" << endl << endl;
    }
    
    scope_table* temp = current_scope;
    current_scope = current_scope->get_parent_scope();
    delete temp;
}

bool symbol_table::insert(symbol_info* symbol)
{
    if (current_scope == nullptr) return false;
    return current_scope->insert_in_scope(symbol);
}

symbol_info* symbol_table::lookup(symbol_info* symbol)
{
    scope_table* temp = current_scope;
    while (temp != nullptr)
    {
        symbol_info* found = temp->lookup_in_scope(symbol);
        if (found != nullptr)
            return found;
        temp = temp->get_parent_scope();
    }
    return nullptr;
}

void symbol_table::print_current_scope()
{
    if (current_scope != nullptr && log_file != nullptr)
    {
        current_scope->print_scope_table(*log_file);
    }
}

void symbol_table::print_all_scopes(ofstream& outlog)
{
    outlog << "################################" << endl << endl;
    scope_table *temp = current_scope;
    while (temp != nullptr)
    {
        temp->print_scope_table(outlog);
        temp = temp->get_parent_scope();
    }
    outlog << "################################" << endl << endl;
}
