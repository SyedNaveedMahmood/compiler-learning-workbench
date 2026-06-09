#include <algorithm>
#include <cerrno>
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <optional>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include <sys/wait.h>
#include <unistd.h>

using std::make_unique;
using std::optional;
using std::string;
using std::unique_ptr;
using std::vector;

struct SourceLoc {
    int line = 1;
    int column = 1;
};

struct DiagnosticEntry {
    string severity;
    SourceLoc loc;
    string message;
};

class Diagnostics {
    string file_;
    int errors_ = 0;
    int warnings_ = 0;
    bool print_;
    vector<DiagnosticEntry> entries_;
    std::unordered_set<string> seen_;

    void add(const string& severity, SourceLoc loc, const string& message) {
        const string key = severity + ":" + std::to_string(loc.line) + ":" +
                           std::to_string(loc.column) + ":" + message;
        if (!seen_.insert(key).second) return;
        entries_.push_back({severity, loc, message});
        if (severity == "error") {
            ++errors_;
        } else {
            ++warnings_;
        }
        if (print_) {
            std::cerr << file_ << ':' << loc.line << ':' << loc.column << ": "
                      << severity << ": " << message << '\n';
        }
    }

public:
    explicit Diagnostics(string file, bool print = true)
        : file_(std::move(file)), print_(print) {}

    void error(SourceLoc loc, const string& message) {
        add("error", loc, message);
    }

    void warning(SourceLoc loc, const string& message) {
        add("warning", loc, message);
    }

    int errors() const { return errors_; }
    int warnings() const { return warnings_; }
    const vector<DiagnosticEntry>& entries() const { return entries_; }
};

enum class TokenKind {
    End,
    Identifier,
    IntLiteral,
    FloatLiteral,
    CharLiteral,

    KwInt,
    KwFloat,
    KwDouble,
    KwChar,
    KwVoid,
    KwIf,
    KwElse,
    KwFor,
    KwWhile,
    KwDo,
    KwBreak,
    KwContinue,
    KwReturn,
    KwSwitch,
    KwCase,
    KwDefault,
    KwPrint,

    LParen,
    RParen,
    LBrace,
    RBrace,
    LBracket,
    RBracket,
    Comma,
    Colon,
    Semicolon,

    Plus,
    Minus,
    Star,
    Slash,
    Percent,
    PlusPlus,
    MinusMinus,
    Assign,
    Equal,
    NotEqual,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    AndAnd,
    OrOr,
    Bang
};

static string tokenKindName(TokenKind kind) {
    switch (kind) {
        case TokenKind::End: return "End";
        case TokenKind::Identifier: return "Identifier";
        case TokenKind::IntLiteral: return "IntLiteral";
        case TokenKind::FloatLiteral: return "FloatLiteral";
        case TokenKind::CharLiteral: return "CharLiteral";
        case TokenKind::KwInt: return "KwInt";
        case TokenKind::KwFloat: return "KwFloat";
        case TokenKind::KwDouble: return "KwDouble";
        case TokenKind::KwChar: return "KwChar";
        case TokenKind::KwVoid: return "KwVoid";
        case TokenKind::KwIf: return "KwIf";
        case TokenKind::KwElse: return "KwElse";
        case TokenKind::KwFor: return "KwFor";
        case TokenKind::KwWhile: return "KwWhile";
        case TokenKind::KwDo: return "KwDo";
        case TokenKind::KwBreak: return "KwBreak";
        case TokenKind::KwContinue: return "KwContinue";
        case TokenKind::KwReturn: return "KwReturn";
        case TokenKind::KwSwitch: return "KwSwitch";
        case TokenKind::KwCase: return "KwCase";
        case TokenKind::KwDefault: return "KwDefault";
        case TokenKind::KwPrint: return "KwPrint";
        case TokenKind::LParen: return "LParen";
        case TokenKind::RParen: return "RParen";
        case TokenKind::LBrace: return "LBrace";
        case TokenKind::RBrace: return "RBrace";
        case TokenKind::LBracket: return "LBracket";
        case TokenKind::RBracket: return "RBracket";
        case TokenKind::Comma: return "Comma";
        case TokenKind::Colon: return "Colon";
        case TokenKind::Semicolon: return "Semicolon";
        case TokenKind::Plus: return "Plus";
        case TokenKind::Minus: return "Minus";
        case TokenKind::Star: return "Star";
        case TokenKind::Slash: return "Slash";
        case TokenKind::Percent: return "Percent";
        case TokenKind::PlusPlus: return "PlusPlus";
        case TokenKind::MinusMinus: return "MinusMinus";
        case TokenKind::Assign: return "Assign";
        case TokenKind::Equal: return "Equal";
        case TokenKind::NotEqual: return "NotEqual";
        case TokenKind::Less: return "Less";
        case TokenKind::LessEqual: return "LessEqual";
        case TokenKind::Greater: return "Greater";
        case TokenKind::GreaterEqual: return "GreaterEqual";
        case TokenKind::AndAnd: return "AndAnd";
        case TokenKind::OrOr: return "OrOr";
        case TokenKind::Bang: return "Bang";
    }
    return "Unknown";
}

static string tokenCategory(TokenKind kind) {
    if (kind >= TokenKind::KwInt && kind <= TokenKind::KwPrint) {
        return "keyword";
    }
    if (kind == TokenKind::Identifier) return "identifier";
    if (kind == TokenKind::IntLiteral || kind == TokenKind::FloatLiteral ||
        kind == TokenKind::CharLiteral) {
        return "literal";
    }
    if (kind >= TokenKind::Plus && kind <= TokenKind::Bang) return "operator";
    if (kind == TokenKind::End) return "eof";
    return "punctuation";
}

struct Token {
    TokenKind kind = TokenKind::End;
    string text;
    SourceLoc loc;
};

class Lexer {
    const string& source_;
    Diagnostics& diagnostics_;
    std::size_t offset_ = 0;
    int line_ = 1;
    int column_ = 1;

    char current(std::size_t lookahead = 0) const {
        const std::size_t index = offset_ + lookahead;
        return index < source_.size() ? source_[index] : '\0';
    }

    char advance() {
        const char c = current();
        if (c == '\0') {
            return c;
        }
        ++offset_;
        if (c == '\n') {
            ++line_;
            column_ = 1;
        } else {
            ++column_;
        }
        return c;
    }

    bool match(char expected) {
        if (current() != expected) {
            return false;
        }
        advance();
        return true;
    }

    SourceLoc location() const { return {line_, column_}; }

    void skipTrivia() {
        for (;;) {
            while (std::isspace(static_cast<unsigned char>(current()))) {
                advance();
            }

            if (current() == '/' && current(1) == '/') {
                while (current() != '\0' && current() != '\n') {
                    advance();
                }
                continue;
            }

            if (current() == '/' && current(1) == '*') {
                const SourceLoc start = location();
                advance();
                advance();
                while (current() != '\0' &&
                       !(current() == '*' && current(1) == '/')) {
                    advance();
                }
                if (current() == '\0') {
                    diagnostics_.error(start, "unterminated block comment");
                    return;
                }
                advance();
                advance();
                continue;
            }
            return;
        }
    }

    Token identifierOrKeyword() {
        const SourceLoc start = location();
        const std::size_t begin = offset_;
        while (std::isalnum(static_cast<unsigned char>(current())) ||
               current() == '_') {
            advance();
        }
        string text = source_.substr(begin, offset_ - begin);
        static const std::unordered_map<string, TokenKind> keywords = {
            {"int", TokenKind::KwInt},
            {"float", TokenKind::KwFloat},
            {"double", TokenKind::KwDouble},
            {"char", TokenKind::KwChar},
            {"void", TokenKind::KwVoid},
            {"if", TokenKind::KwIf},
            {"else", TokenKind::KwElse},
            {"for", TokenKind::KwFor},
            {"while", TokenKind::KwWhile},
            {"do", TokenKind::KwDo},
            {"break", TokenKind::KwBreak},
            {"continue", TokenKind::KwContinue},
            {"return", TokenKind::KwReturn},
            {"switch", TokenKind::KwSwitch},
            {"case", TokenKind::KwCase},
            {"default", TokenKind::KwDefault},
            {"printf", TokenKind::KwPrint},
            {"println", TokenKind::KwPrint},
        };
        const auto it = keywords.find(text);
        if (it != keywords.end()) {
            return {it->second, std::move(text), start};
        }
        static const std::unordered_set<string> unsupportedKeywords = {
            "auto",       "const",       "enum",        "extern",
            "goto",       "inline",      "long",        "register",
            "restrict",   "short",       "signed",      "sizeof",
            "static",     "struct",      "typedef",     "union",
            "unsigned",   "volatile",    "_Alignas",    "_Alignof",
            "_Atomic",    "_Bool",       "_Complex",    "_Generic",
            "_Imaginary", "_Noreturn",   "_Static_assert",
            "_Thread_local",
        };
        if (unsupportedKeywords.count(text) != 0) {
            diagnostics_.error(start,
                               "keyword '" + text +
                                   "' is not supported by this language");
        }
        return {TokenKind::Identifier, std::move(text), start};
    }

    Token number() {
        const SourceLoc start = location();
        const std::size_t begin = offset_;
        bool isFloat = false;

        while (std::isdigit(static_cast<unsigned char>(current()))) {
            advance();
        }
        if (current() == '.') {
            isFloat = true;
            advance();
            while (std::isdigit(static_cast<unsigned char>(current()))) {
                advance();
            }
        }
        if (current() == 'e' || current() == 'E') {
            isFloat = true;
            advance();
            if (current() == '+' || current() == '-') {
                advance();
            }
            if (!std::isdigit(static_cast<unsigned char>(current()))) {
                diagnostics_.error(start, "malformed exponent in numeric literal");
            }
            while (std::isdigit(static_cast<unsigned char>(current()))) {
                advance();
            }
        }
        return {isFloat ? TokenKind::FloatLiteral : TokenKind::IntLiteral,
                source_.substr(begin, offset_ - begin), start};
    }

    Token charLiteral() {
        const SourceLoc start = location();
        const std::size_t begin = offset_;
        advance();
        if (current() == '\'') {
            diagnostics_.error(start, "empty character literal");
        } else if (current() == '\\') {
            advance();
            if (current() != '\0') {
                advance();
            }
        } else if (current() != '\0' && current() != '\n' && current() != '\'') {
            advance();
        }
        if (!match('\'')) {
            diagnostics_.error(start, "unterminated character literal");
            while (current() != '\0' && current() != '\n' && current() != '\'') {
                advance();
            }
            match('\'');
        }
        return {TokenKind::CharLiteral,
                source_.substr(begin, offset_ - begin), start};
    }

public:
    Lexer(const string& source, Diagnostics& diagnostics)
        : source_(source), diagnostics_(diagnostics) {}

    Token next() {
        skipTrivia();
        const SourceLoc start = location();
        const char c = current();
        if (c == '\0') {
            return {TokenKind::End, "", start};
        }
        if (std::isalpha(static_cast<unsigned char>(c)) || c == '_') {
            return identifierOrKeyword();
        }
        if (std::isdigit(static_cast<unsigned char>(c)) ||
            (c == '.' && std::isdigit(static_cast<unsigned char>(current(1))))) {
            return number();
        }
        if (c == '\'') {
            return charLiteral();
        }

        advance();
        switch (c) {
            case '(': return {TokenKind::LParen, "(", start};
            case ')': return {TokenKind::RParen, ")", start};
            case '{': return {TokenKind::LBrace, "{", start};
            case '}': return {TokenKind::RBrace, "}", start};
            case '[': return {TokenKind::LBracket, "[", start};
            case ']': return {TokenKind::RBracket, "]", start};
            case ',': return {TokenKind::Comma, ",", start};
            case ':': return {TokenKind::Colon, ":", start};
            case ';': return {TokenKind::Semicolon, ";", start};
            case '+':
                if (match('+')) return {TokenKind::PlusPlus, "++", start};
                return {TokenKind::Plus, "+", start};
            case '-':
                if (match('-')) return {TokenKind::MinusMinus, "--", start};
                return {TokenKind::Minus, "-", start};
            case '*': return {TokenKind::Star, "*", start};
            case '/': return {TokenKind::Slash, "/", start};
            case '%': return {TokenKind::Percent, "%", start};
            case '=':
                if (match('=')) return {TokenKind::Equal, "==", start};
                return {TokenKind::Assign, "=", start};
            case '!':
                if (match('=')) return {TokenKind::NotEqual, "!=", start};
                return {TokenKind::Bang, "!", start};
            case '<':
                if (match('=')) return {TokenKind::LessEqual, "<=", start};
                return {TokenKind::Less, "<", start};
            case '>':
                if (match('=')) return {TokenKind::GreaterEqual, ">=", start};
                return {TokenKind::Greater, ">", start};
            case '&':
                if (match('&')) return {TokenKind::AndAnd, "&&", start};
                diagnostics_.error(start, "single '&' is not supported; use '&&'");
                return next();
            case '|':
                if (match('|')) return {TokenKind::OrOr, "||", start};
                diagnostics_.error(start, "single '|' is not supported; use '||'");
                return next();
            default:
                diagnostics_.error(start, string("unexpected character '") + c + "'");
                return next();
        }
    }
};

enum class BaseType { Char, Int, Float, Double, Void, Error };

struct Type {
    BaseType base = BaseType::Error;

    bool operator==(const Type& other) const { return base == other.base; }
    bool operator!=(const Type& other) const { return !(*this == other); }
    bool isError() const { return base == BaseType::Error; }
    bool isVoid() const { return base == BaseType::Void; }
    bool isIntegral() const {
        return base == BaseType::Char || base == BaseType::Int;
    }
    bool isNumeric() const {
        return isIntegral() || base == BaseType::Float || base == BaseType::Double;
    }

    string name() const {
        switch (base) {
            case BaseType::Char: return "char";
            case BaseType::Int: return "int";
            case BaseType::Float: return "float";
            case BaseType::Double: return "double";
            case BaseType::Void: return "void";
            case BaseType::Error: return "<error>";
        }
        return "<error>";
    }
};

static string backendName(const string& sourceName) {
    return sourceName == "main" ? sourceName : "compiler_user_" + sourceName;
}

struct Expr {
    SourceLoc loc;
    Type type;
    bool lvalue = false;
    bool arrayValue = false;

    explicit Expr(SourceLoc loc) : loc(loc) {}
    virtual ~Expr() = default;
    virtual string emit() const = 0;
};

using ExprPtr = unique_ptr<Expr>;

struct LiteralExpr final : Expr {
    string text;
    explicit LiteralExpr(SourceLoc loc, string text)
        : Expr(loc), text(std::move(text)) {}
    string emit() const override { return text; }
};

struct NameExpr final : Expr {
    string name;
    explicit NameExpr(SourceLoc loc, string name)
        : Expr(loc), name(std::move(name)) {}
    string emit() const override { return backendName(name); }
};

struct IndexExpr final : Expr {
    ExprPtr base;
    ExprPtr index;
    IndexExpr(SourceLoc loc, ExprPtr base, ExprPtr index)
        : Expr(loc), base(std::move(base)), index(std::move(index)) {}
    string emit() const override {
        return "(" + base->emit() + ")[" + index->emit() + "]";
    }
};

struct UnaryExpr final : Expr {
    string op;
    ExprPtr operand;
    bool postfix;
    UnaryExpr(SourceLoc loc, string op, ExprPtr operand, bool postfix = false)
        : Expr(loc), op(std::move(op)), operand(std::move(operand)),
          postfix(postfix) {}
    string emit() const override {
        return postfix ? "(" + operand->emit() + op + ")"
                       : "(" + op + operand->emit() + ")";
    }
};

struct BinaryExpr final : Expr {
    string op;
    ExprPtr left;
    ExprPtr right;
    BinaryExpr(SourceLoc loc, string op, ExprPtr left, ExprPtr right)
        : Expr(loc), op(std::move(op)), left(std::move(left)),
          right(std::move(right)) {}
    string emit() const override {
        return "(" + left->emit() + " " + op + " " + right->emit() + ")";
    }
};

struct AssignExpr final : Expr {
    ExprPtr target;
    ExprPtr value;
    AssignExpr(SourceLoc loc, ExprPtr target, ExprPtr value)
        : Expr(loc), target(std::move(target)), value(std::move(value)) {}
    string emit() const override {
        return "(" + target->emit() + " = " + value->emit() + ")";
    }
};

struct CallExpr final : Expr {
    string callee;
    vector<ExprPtr> arguments;
    CallExpr(SourceLoc loc, string callee, vector<ExprPtr> arguments)
        : Expr(loc), callee(std::move(callee)), arguments(std::move(arguments)) {}
    string emit() const override {
        std::ostringstream out;
        out << backendName(callee) << '(';
        for (std::size_t i = 0; i < arguments.size(); ++i) {
            if (i != 0) out << ", ";
            out << arguments[i]->emit();
        }
        out << ')';
        return out.str();
    }
};

struct VarDecl {
    SourceLoc loc;
    Type type;
    string name;
    optional<int> arraySize;
    ExprPtr initializer;
};

struct Stmt {
    SourceLoc loc;
    explicit Stmt(SourceLoc loc) : loc(loc) {}
    virtual ~Stmt() = default;
    virtual void emit(std::ostream& out, int indent) const = 0;
};

using StmtPtr = unique_ptr<Stmt>;

static void emitIndent(std::ostream& out, int indent) {
    for (int i = 0; i < indent; ++i) {
        out << "    ";
    }
}

static void emitVarDecl(std::ostream& out, const VarDecl& decl) {
    out << decl.type.name() << ' ' << backendName(decl.name);
    if (decl.arraySize) {
        out << '[' << *decl.arraySize << ']';
    }
    if (decl.initializer) {
        out << " = " << decl.initializer->emit();
    }
}

static void emitControlledStatement(std::ostream& out, const Stmt& statement,
                                    int indent);

struct BlockStmt final : Stmt {
    vector<StmtPtr> statements;
    explicit BlockStmt(SourceLoc loc) : Stmt(loc) {}
    void emit(std::ostream& out, int indent) const override {
        out << "{\n";
        for (const auto& statement : statements) {
            statement->emit(out, indent + 1);
        }
        emitIndent(out, indent);
        out << "}\n";
    }
};

struct DeclStmt final : Stmt {
    vector<VarDecl> declarations;
    DeclStmt(SourceLoc loc, vector<VarDecl> declarations)
        : Stmt(loc), declarations(std::move(declarations)) {}
    void emit(std::ostream& out, int indent) const override {
        for (const auto& decl : declarations) {
            emitIndent(out, indent);
            emitVarDecl(out, decl);
            out << ";\n";
        }
    }
};

struct ExprStmt final : Stmt {
    ExprPtr expression;
    ExprStmt(SourceLoc loc, ExprPtr expression)
        : Stmt(loc), expression(std::move(expression)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        if (expression) out << expression->emit();
        out << ";\n";
    }
};

struct IfStmt final : Stmt {
    ExprPtr condition;
    StmtPtr thenBranch;
    StmtPtr elseBranch;
    IfStmt(SourceLoc loc, ExprPtr condition, StmtPtr thenBranch,
           StmtPtr elseBranch)
        : Stmt(loc), condition(std::move(condition)),
          thenBranch(std::move(thenBranch)), elseBranch(std::move(elseBranch)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "if (" << condition->emit() << ") ";
        emitControlledStatement(out, *thenBranch, indent);
        if (elseBranch) {
            emitIndent(out, indent);
            out << "else ";
            emitControlledStatement(out, *elseBranch, indent);
        }
    }
};

struct WhileStmt final : Stmt {
    ExprPtr condition;
    StmtPtr body;
    WhileStmt(SourceLoc loc, ExprPtr condition, StmtPtr body)
        : Stmt(loc), condition(std::move(condition)), body(std::move(body)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "while (" << condition->emit() << ") ";
        emitControlledStatement(out, *body, indent);
    }
};

struct DoWhileStmt final : Stmt {
    StmtPtr body;
    ExprPtr condition;
    DoWhileStmt(SourceLoc loc, StmtPtr body, ExprPtr condition)
        : Stmt(loc), body(std::move(body)), condition(std::move(condition)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "do ";
        emitControlledStatement(out, *body, indent);
        emitIndent(out, indent);
        out << "while (" << condition->emit() << ");\n";
    }
};

struct ForStmt final : Stmt {
    vector<VarDecl> initDeclarations;
    ExprPtr initializer;
    ExprPtr condition;
    ExprPtr update;
    StmtPtr body;

    explicit ForStmt(SourceLoc loc) : Stmt(loc) {}

    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "for (";
        if (!initDeclarations.empty()) {
            out << initDeclarations.front().type.name() << ' ';
            for (std::size_t i = 0; i < initDeclarations.size(); ++i) {
                if (i != 0) out << ", ";
                const auto& decl = initDeclarations[i];
                out << backendName(decl.name);
                if (decl.arraySize) out << '[' << *decl.arraySize << ']';
                if (decl.initializer) out << " = " << decl.initializer->emit();
            }
        } else if (initializer) {
            out << initializer->emit();
        }
        out << "; ";
        if (condition) out << condition->emit();
        out << "; ";
        if (update) out << update->emit();
        out << ") ";
        emitControlledStatement(out, *body, indent);
    }
};

struct ReturnStmt final : Stmt {
    ExprPtr value;
    ReturnStmt(SourceLoc loc, ExprPtr value)
        : Stmt(loc), value(std::move(value)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "return";
        if (value) out << ' ' << value->emit();
        out << ";\n";
    }
};

struct BreakStmt final : Stmt {
    explicit BreakStmt(SourceLoc loc) : Stmt(loc) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "break;\n";
    }
};

struct ContinueStmt final : Stmt {
    explicit ContinueStmt(SourceLoc loc) : Stmt(loc) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "continue;\n";
    }
};

struct PrintStmt final : Stmt {
    ExprPtr value;
    explicit PrintStmt(SourceLoc loc, ExprPtr value)
        : Stmt(loc), value(std::move(value)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        if (value->type.base == BaseType::Char) {
            out << "printf(\"%c\\n\", (int)(" << value->emit() << "));\n";
        } else if (value->type.base == BaseType::Float ||
                   value->type.base == BaseType::Double) {
            out << "printf(\"%g\\n\", (double)(" << value->emit() << "));\n";
        } else {
            out << "printf(\"%d\\n\", (int)(" << value->emit() << "));\n";
        }
    }
};

struct SwitchSection {
    SourceLoc loc;
    ExprPtr label;
    bool isDefault = false;
    vector<StmtPtr> statements;
};

struct SwitchStmt final : Stmt {
    ExprPtr value;
    vector<SwitchSection> sections;
    SwitchStmt(SourceLoc loc, ExprPtr value)
        : Stmt(loc), value(std::move(value)) {}
    void emit(std::ostream& out, int indent) const override {
        emitIndent(out, indent);
        out << "switch (" << value->emit() << ") {\n";
        for (const auto& section : sections) {
            emitIndent(out, indent + 1);
            if (section.isDefault) {
                out << "default: {\n";
            } else {
                out << "case " << section.label->emit() << ": {\n";
            }
            for (const auto& statement : section.statements) {
                statement->emit(out, indent + 2);
            }
            emitIndent(out, indent + 1);
            out << "}\n";
        }
        emitIndent(out, indent);
        out << "}\n";
    }
};

static void emitControlledStatement(std::ostream& out, const Stmt& statement,
                                    int indent) {
    if (const auto* block = dynamic_cast<const BlockStmt*>(&statement)) {
        block->emit(out, indent);
        return;
    }
    out << "{\n";
    statement.emit(out, indent + 1);
    emitIndent(out, indent);
    out << "}\n";
}

struct Parameter {
    SourceLoc loc;
    Type type;
    string name;
};

struct Function {
    SourceLoc loc;
    Type returnType;
    string name;
    vector<Parameter> parameters;
    unique_ptr<BlockStmt> body;
};

struct Program {
    vector<VarDecl> globals;
    vector<Function> functions;
};

static void appendTreeLine(std::ostringstream& out, int depth,
                           const string& label, SourceLoc loc) {
    out << string(static_cast<std::size_t>(depth * 2), ' ') << label
        << " @ " << loc.line << ':' << loc.column << '\n';
}

static string expressionTypeSuffix(const Expr* expression) {
    return expression->type.isError() ? ""
                                      : " : " + expression->type.name();
}

static void appendExpressionTree(std::ostringstream& out,
                                 const Expr* expression, int depth) {
    if (!expression) {
        appendTreeLine(out, depth, "Empty expression", {1, 1});
        return;
    }
    if (const auto* literal = dynamic_cast<const LiteralExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Literal " + literal->text +
                           expressionTypeSuffix(expression),
                       expression->loc);
    } else if (const auto* name =
                   dynamic_cast<const NameExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Identifier " + name->name +
                           expressionTypeSuffix(expression),
                       expression->loc);
    } else if (const auto* index =
                   dynamic_cast<const IndexExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Array access" + expressionTypeSuffix(expression),
                       expression->loc);
        appendExpressionTree(out, index->base.get(), depth + 1);
        appendExpressionTree(out, index->index.get(), depth + 1);
    } else if (const auto* unary =
                   dynamic_cast<const UnaryExpr*>(expression)) {
        appendTreeLine(out, depth,
                       string(unary->postfix ? "Postfix " : "Unary ") +
                           unary->op + expressionTypeSuffix(expression),
                       expression->loc);
        appendExpressionTree(out, unary->operand.get(), depth + 1);
    } else if (const auto* binary =
                   dynamic_cast<const BinaryExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Binary " + binary->op +
                           expressionTypeSuffix(expression),
                       expression->loc);
        appendExpressionTree(out, binary->left.get(), depth + 1);
        appendExpressionTree(out, binary->right.get(), depth + 1);
    } else if (const auto* assignment =
                   dynamic_cast<const AssignExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Assignment" + expressionTypeSuffix(expression),
                       expression->loc);
        appendExpressionTree(out, assignment->target.get(), depth + 1);
        appendExpressionTree(out, assignment->value.get(), depth + 1);
    } else if (const auto* call =
                   dynamic_cast<const CallExpr*>(expression)) {
        appendTreeLine(out, depth,
                       "Call " + call->callee +
                           expressionTypeSuffix(expression),
                       expression->loc);
        for (const auto& argument : call->arguments) {
            appendExpressionTree(out, argument.get(), depth + 1);
        }
    }
}

static string declarationLabel(const VarDecl& declaration) {
    string label = "Variable " + declaration.name + " : " +
                   declaration.type.name();
    if (declaration.arraySize) {
        label += "[" + std::to_string(*declaration.arraySize) + "]";
    }
    return label;
}

static void appendStatementTree(std::ostringstream& out,
                                const Stmt* statement, int depth);

static void appendBlockTree(std::ostringstream& out, const BlockStmt* block,
                            int depth) {
    appendTreeLine(out, depth, "Block", block->loc);
    for (const auto& statement : block->statements) {
        appendStatementTree(out, statement.get(), depth + 1);
    }
}

static void appendStatementTree(std::ostringstream& out,
                                const Stmt* statement, int depth) {
    if (const auto* block = dynamic_cast<const BlockStmt*>(statement)) {
        appendBlockTree(out, block, depth);
    } else if (const auto* declaration =
                   dynamic_cast<const DeclStmt*>(statement)) {
        appendTreeLine(out, depth, "Declaration", statement->loc);
        for (const auto& item : declaration->declarations) {
            appendTreeLine(out, depth + 1, declarationLabel(item), item.loc);
            if (item.initializer) {
                appendTreeLine(out, depth + 2, "Initializer", item.loc);
                appendExpressionTree(out, item.initializer.get(), depth + 3);
            }
        }
    } else if (const auto* expression =
                   dynamic_cast<const ExprStmt*>(statement)) {
        appendTreeLine(out, depth, "Expression statement", statement->loc);
        if (expression->expression) {
            appendExpressionTree(out, expression->expression.get(), depth + 1);
        }
    } else if (const auto* ifStatement =
                   dynamic_cast<const IfStmt*>(statement)) {
        appendTreeLine(out, depth, "If statement", statement->loc);
        appendTreeLine(out, depth + 1, "Condition", statement->loc);
        appendExpressionTree(out, ifStatement->condition.get(), depth + 2);
        appendTreeLine(out, depth + 1, "Then", ifStatement->thenBranch->loc);
        appendStatementTree(out, ifStatement->thenBranch.get(), depth + 2);
        if (ifStatement->elseBranch) {
            appendTreeLine(out, depth + 1, "Else",
                           ifStatement->elseBranch->loc);
            appendStatementTree(out, ifStatement->elseBranch.get(), depth + 2);
        }
    } else if (const auto* whileStatement =
                   dynamic_cast<const WhileStmt*>(statement)) {
        appendTreeLine(out, depth, "While loop", statement->loc);
        appendExpressionTree(out, whileStatement->condition.get(), depth + 1);
        appendStatementTree(out, whileStatement->body.get(), depth + 1);
    } else if (const auto* doStatement =
                   dynamic_cast<const DoWhileStmt*>(statement)) {
        appendTreeLine(out, depth, "Do-while loop", statement->loc);
        appendStatementTree(out, doStatement->body.get(), depth + 1);
        appendTreeLine(out, depth + 1, "Condition",
                       doStatement->condition->loc);
        appendExpressionTree(out, doStatement->condition.get(), depth + 2);
    } else if (const auto* forStatement =
                   dynamic_cast<const ForStmt*>(statement)) {
        appendTreeLine(out, depth, "For loop", statement->loc);
        if (!forStatement->initDeclarations.empty()) {
            appendTreeLine(out, depth + 1, "Initializer declarations",
                           statement->loc);
            for (const auto& declaration :
                 forStatement->initDeclarations) {
                appendTreeLine(out, depth + 2, declarationLabel(declaration),
                               declaration.loc);
                if (declaration.initializer) {
                    appendExpressionTree(out, declaration.initializer.get(),
                                         depth + 3);
                }
            }
        } else if (forStatement->initializer) {
            appendTreeLine(out, depth + 1, "Initializer",
                           forStatement->initializer->loc);
            appendExpressionTree(out, forStatement->initializer.get(),
                                 depth + 2);
        }
        if (forStatement->condition) {
            appendTreeLine(out, depth + 1, "Condition",
                           forStatement->condition->loc);
            appendExpressionTree(out, forStatement->condition.get(), depth + 2);
        }
        if (forStatement->update) {
            appendTreeLine(out, depth + 1, "Update",
                           forStatement->update->loc);
            appendExpressionTree(out, forStatement->update.get(), depth + 2);
        }
        appendTreeLine(out, depth + 1, "Body", forStatement->body->loc);
        appendStatementTree(out, forStatement->body.get(), depth + 2);
    } else if (const auto* returnStatement =
                   dynamic_cast<const ReturnStmt*>(statement)) {
        appendTreeLine(out, depth, "Return statement", statement->loc);
        if (returnStatement->value) {
            appendExpressionTree(out, returnStatement->value.get(), depth + 1);
        }
    } else if (dynamic_cast<const BreakStmt*>(statement)) {
        appendTreeLine(out, depth, "Break statement", statement->loc);
    } else if (dynamic_cast<const ContinueStmt*>(statement)) {
        appendTreeLine(out, depth, "Continue statement", statement->loc);
    } else if (const auto* print = dynamic_cast<const PrintStmt*>(statement)) {
        appendTreeLine(out, depth, "Print statement", statement->loc);
        appendExpressionTree(out, print->value.get(), depth + 1);
    } else if (const auto* switchStatement =
                   dynamic_cast<const SwitchStmt*>(statement)) {
        appendTreeLine(out, depth, "Switch statement", statement->loc);
        appendExpressionTree(out, switchStatement->value.get(), depth + 1);
        for (const auto& section : switchStatement->sections) {
            appendTreeLine(out, depth + 1,
                           section.isDefault ? "Default"
                                             : "Case label",
                           section.loc);
            if (section.label) {
                appendExpressionTree(out, section.label.get(), depth + 2);
            }
            for (const auto& child : section.statements) {
                appendStatementTree(out, child.get(), depth + 2);
            }
        }
    }
}

static string buildAstTree(const Program& program) {
    std::ostringstream out;
    appendTreeLine(out, 0, "Program", {1, 1});
    if (!program.globals.empty()) {
        appendTreeLine(out, 1, "Global declarations", {1, 1});
        for (const auto& global : program.globals) {
            appendTreeLine(out, 2, declarationLabel(global), global.loc);
            if (global.initializer) {
                appendTreeLine(out, 3, "Initializer", global.loc);
                appendExpressionTree(out, global.initializer.get(), 4);
            }
        }
    }
    if (!program.functions.empty()) {
        appendTreeLine(out, 1, "Functions", {1, 1});
        for (const auto& function : program.functions) {
            string signature = "Function " + function.name + " -> " +
                               function.returnType.name();
            signature += function.body ? " [definition]" : " [declaration]";
            appendTreeLine(out, 2, signature, function.loc);
            if (!function.parameters.empty()) {
                appendTreeLine(out, 3, "Parameters", function.loc);
                for (const auto& parameter : function.parameters) {
                    appendTreeLine(out, 4,
                                   parameter.name + " : " +
                                       parameter.type.name(),
                                   parameter.loc);
                }
            }
            if (function.body) {
                appendBlockTree(out, function.body.get(), 3);
            }
        }
    }
    return out.str();
}

struct SymbolRow {
    string scope;
    string kind;
    string name;
    string type;
    string detail;
    int line;
};

static void collectStatementSymbols(const Stmt* statement,
                                    const string& scope,
                                    vector<SymbolRow>& symbols,
                                    int& scopeCounter);

static void collectBlockSymbols(const BlockStmt* block, const string& scope,
                                vector<SymbolRow>& symbols,
                                int& scopeCounter, bool nested) {
    string blockScope = scope;
    if (nested) {
        blockScope += " / block " + std::to_string(++scopeCounter);
    }
    for (const auto& statement : block->statements) {
        collectStatementSymbols(statement.get(), blockScope, symbols,
                                scopeCounter);
    }
}

static void collectStatementSymbols(const Stmt* statement,
                                    const string& scope,
                                    vector<SymbolRow>& symbols,
                                    int& scopeCounter) {
    if (const auto* block = dynamic_cast<const BlockStmt*>(statement)) {
        collectBlockSymbols(block, scope, symbols, scopeCounter, true);
    } else if (const auto* declaration =
                   dynamic_cast<const DeclStmt*>(statement)) {
        for (const auto& item : declaration->declarations) {
            symbols.push_back(
                {scope, item.arraySize ? "array" : "variable", item.name,
                 item.type.name(),
                 item.arraySize
                     ? "length " + std::to_string(*item.arraySize)
                     : "local declaration",
                 item.loc.line});
        }
    } else if (const auto* ifStatement =
                   dynamic_cast<const IfStmt*>(statement)) {
        collectStatementSymbols(ifStatement->thenBranch.get(), scope, symbols,
                                scopeCounter);
        if (ifStatement->elseBranch) {
            collectStatementSymbols(ifStatement->elseBranch.get(), scope,
                                    symbols, scopeCounter);
        }
    } else if (const auto* whileStatement =
                   dynamic_cast<const WhileStmt*>(statement)) {
        collectStatementSymbols(whileStatement->body.get(), scope, symbols,
                                scopeCounter);
    } else if (const auto* doStatement =
                   dynamic_cast<const DoWhileStmt*>(statement)) {
        collectStatementSymbols(doStatement->body.get(), scope, symbols,
                                scopeCounter);
    } else if (const auto* forStatement =
                   dynamic_cast<const ForStmt*>(statement)) {
        const string forScope =
            scope + " / for " + std::to_string(++scopeCounter);
        for (const auto& item : forStatement->initDeclarations) {
            symbols.push_back({forScope,
                               item.arraySize ? "array" : "variable",
                               item.name,
                               item.type.name(),
                               item.arraySize
                                   ? "length " +
                                         std::to_string(*item.arraySize)
                                   : "loop initializer",
                               item.loc.line});
        }
        collectStatementSymbols(forStatement->body.get(), forScope, symbols,
                                scopeCounter);
    } else if (const auto* switchStatement =
                   dynamic_cast<const SwitchStmt*>(statement)) {
        for (const auto& section : switchStatement->sections) {
            const string caseScope =
                scope + " / case " + std::to_string(++scopeCounter);
            for (const auto& child : section.statements) {
                collectStatementSymbols(child.get(), caseScope, symbols,
                                        scopeCounter);
            }
        }
    }
}

static vector<SymbolRow> collectSymbols(const Program& program) {
    vector<SymbolRow> symbols;
    for (const auto& global : program.globals) {
        symbols.push_back(
            {"global", global.arraySize ? "array" : "variable", global.name,
             global.type.name(),
             global.arraySize
                 ? "length " + std::to_string(*global.arraySize)
                 : "global declaration",
             global.loc.line});
    }
    for (const auto& function : program.functions) {
        string parameters;
        for (std::size_t i = 0; i < function.parameters.size(); ++i) {
            if (i != 0) parameters += ", ";
            parameters += function.parameters[i].type.name();
        }
        symbols.push_back(
            {"global", "function", function.name, function.returnType.name(),
             "(" + parameters + ") " +
                 (function.body ? "defined" : "declared"),
             function.loc.line});
        if (!function.body) continue;
        const string functionScope = "function " + function.name;
        for (const auto& parameter : function.parameters) {
            symbols.push_back({functionScope, "parameter", parameter.name,
                               parameter.type.name(), "function parameter",
                               parameter.loc.line});
        }
        int scopeCounter = 0;
        collectBlockSymbols(function.body.get(), functionScope, symbols,
                            scopeCounter, false);
    }
    return symbols;
}

class ParseFailure {};

class Parser {
    Lexer lexer_;
    Diagnostics& diagnostics_;
    Token current_;

    void advance() { current_ = lexer_.next(); }

    bool check(TokenKind kind) const { return current_.kind == kind; }

    bool match(TokenKind kind) {
        if (!check(kind)) return false;
        advance();
        return true;
    }

    Token expect(TokenKind kind, const string& expectation) {
        if (!check(kind)) {
            diagnostics_.error(current_.loc,
                               "expected " + expectation + ", found '" +
                                   (current_.text.empty() ? "end of file"
                                                          : current_.text) +
                                   "'");
            throw ParseFailure{};
        }
        Token token = current_;
        advance();
        return token;
    }

    bool isTypeToken(TokenKind kind) const {
        return kind == TokenKind::KwChar || kind == TokenKind::KwInt ||
               kind == TokenKind::KwFloat || kind == TokenKind::KwDouble ||
               kind == TokenKind::KwVoid;
    }

    Type parseType() {
        const Token token = current_;
        advance();
        switch (token.kind) {
            case TokenKind::KwChar: return {BaseType::Char};
            case TokenKind::KwInt: return {BaseType::Int};
            case TokenKind::KwFloat: return {BaseType::Float};
            case TokenKind::KwDouble: return {BaseType::Double};
            case TokenKind::KwVoid: return {BaseType::Void};
            default:
                diagnostics_.error(token.loc, "expected a type specifier");
                throw ParseFailure{};
        }
    }

    VarDecl parseDeclarator(Type type, Token name, bool allowInitializer) {
        VarDecl decl{name.loc, type, name.text, std::nullopt, nullptr};
        if (match(TokenKind::LBracket)) {
            Token size = expect(TokenKind::IntLiteral, "an integer array size");
            try {
                const long long parsed = std::stoll(size.text);
                if (parsed <= 0 || parsed > 2147483647LL) {
                    diagnostics_.error(size.loc,
                                       "array size must be between 1 and 2147483647");
                } else {
                    decl.arraySize = static_cast<int>(parsed);
                }
            } catch (...) {
                diagnostics_.error(size.loc, "invalid array size");
            }
            expect(TokenKind::RBracket, "']'");
        }
        if (allowInitializer && match(TokenKind::Assign)) {
            if (decl.arraySize) {
                diagnostics_.error(name.loc,
                                   "array initializers are not supported");
            }
            decl.initializer = parseExpression();
        }
        return decl;
    }

    vector<VarDecl> parseDeclarationTail(Type type, Token firstName,
                                         bool allowInitializer) {
        vector<VarDecl> declarations;
        declarations.push_back(
            parseDeclarator(type, std::move(firstName), allowInitializer));
        while (match(TokenKind::Comma)) {
            Token name = expect(TokenKind::Identifier, "an identifier");
            declarations.push_back(
                parseDeclarator(type, std::move(name), allowInitializer));
        }
        return declarations;
    }

    vector<Parameter> parseParameters() {
        vector<Parameter> parameters;
        if (check(TokenKind::RParen)) return parameters;

        if (check(TokenKind::KwVoid)) {
            const Token voidToken = current_;
            advance();
            if (check(TokenKind::RParen)) return parameters;
            diagnostics_.error(voidToken.loc,
                               "'void' must be the only item in a parameter list");
            throw ParseFailure{};
        }

        for (;;) {
            if (!isTypeToken(current_.kind)) {
                diagnostics_.error(current_.loc,
                                   "expected a parameter type");
                throw ParseFailure{};
            }
            Type type = parseType();
            Token name = expect(TokenKind::Identifier, "a parameter name");
            if (match(TokenKind::LBracket)) {
                diagnostics_.error(name.loc,
                                   "array parameters are not supported");
                if (!check(TokenKind::RBracket)) advance();
                expect(TokenKind::RBracket, "']'");
            }
            parameters.push_back({name.loc, type, name.text});
            if (!match(TokenKind::Comma)) break;
        }
        return parameters;
    }

    unique_ptr<BlockStmt> parseBlock() {
        Token open = expect(TokenKind::LBrace, "'{'");
        auto block = make_unique<BlockStmt>(open.loc);
        while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
            block->statements.push_back(parseStatement());
        }
        expect(TokenKind::RBrace, "'}'");
        return block;
    }

    StmtPtr parseLocalDeclaration() {
        const SourceLoc loc = current_.loc;
        Type type = parseType();
        Token name = expect(TokenKind::Identifier, "an identifier");
        auto declarations =
            parseDeclarationTail(type, std::move(name), true);
        expect(TokenKind::Semicolon, "';'");
        return make_unique<DeclStmt>(loc, std::move(declarations));
    }

    StmtPtr parseIf() {
        Token keyword = expect(TokenKind::KwIf, "'if'");
        expect(TokenKind::LParen, "'('");
        ExprPtr condition = parseExpression();
        expect(TokenKind::RParen, "')'");
        StmtPtr thenBranch = parseStatement();
        StmtPtr elseBranch;
        if (match(TokenKind::KwElse)) {
            elseBranch = parseStatement();
        }
        return make_unique<IfStmt>(keyword.loc, std::move(condition),
                                   std::move(thenBranch), std::move(elseBranch));
    }

    StmtPtr parseWhile() {
        Token keyword = expect(TokenKind::KwWhile, "'while'");
        expect(TokenKind::LParen, "'('");
        ExprPtr condition = parseExpression();
        expect(TokenKind::RParen, "')'");
        return make_unique<WhileStmt>(keyword.loc, std::move(condition),
                                      parseStatement());
    }

    StmtPtr parseDoWhile() {
        Token keyword = expect(TokenKind::KwDo, "'do'");
        StmtPtr body = parseStatement();
        expect(TokenKind::KwWhile, "'while'");
        expect(TokenKind::LParen, "'('");
        ExprPtr condition = parseExpression();
        expect(TokenKind::RParen, "')'");
        expect(TokenKind::Semicolon, "';'");
        return make_unique<DoWhileStmt>(keyword.loc, std::move(body),
                                        std::move(condition));
    }

    StmtPtr parseFor() {
        Token keyword = expect(TokenKind::KwFor, "'for'");
        expect(TokenKind::LParen, "'('");
        auto result = make_unique<ForStmt>(keyword.loc);

        if (isTypeToken(current_.kind)) {
            Type type = parseType();
            Token name = expect(TokenKind::Identifier, "an identifier");
            result->initDeclarations =
                parseDeclarationTail(type, std::move(name), true);
            expect(TokenKind::Semicolon, "';'");
        } else {
            if (!check(TokenKind::Semicolon)) {
                result->initializer = parseExpression();
            }
            expect(TokenKind::Semicolon, "';'");
        }

        if (!check(TokenKind::Semicolon)) {
            result->condition = parseExpression();
        }
        expect(TokenKind::Semicolon, "';'");
        if (!check(TokenKind::RParen)) {
            result->update = parseExpression();
        }
        expect(TokenKind::RParen, "')'");
        result->body = parseStatement();
        return result;
    }

    StmtPtr parseReturn() {
        Token keyword = expect(TokenKind::KwReturn, "'return'");
        ExprPtr value;
        if (!check(TokenKind::Semicolon)) {
            value = parseExpression();
        }
        expect(TokenKind::Semicolon, "';'");
        return make_unique<ReturnStmt>(keyword.loc, std::move(value));
    }

    StmtPtr parsePrint() {
        Token keyword = expect(TokenKind::KwPrint, "'printf' or 'println'");
        expect(TokenKind::LParen, "'('");
        ExprPtr value = parseExpression();
        expect(TokenKind::RParen, "')'");
        expect(TokenKind::Semicolon, "';'");
        return make_unique<PrintStmt>(keyword.loc, std::move(value));
    }

    StmtPtr parseSwitch() {
        Token keyword = expect(TokenKind::KwSwitch, "'switch'");
        expect(TokenKind::LParen, "'('");
        ExprPtr value = parseExpression();
        expect(TokenKind::RParen, "')'");
        expect(TokenKind::LBrace, "'{'");
        auto result = make_unique<SwitchStmt>(keyword.loc, std::move(value));
        bool sawDefault = false;

        while (!check(TokenKind::RBrace) && !check(TokenKind::End)) {
            SwitchSection section;
            section.loc = current_.loc;
            if (match(TokenKind::KwCase)) {
                section.label = parseExpression();
                expect(TokenKind::Colon, "':'");
            } else if (match(TokenKind::KwDefault)) {
                if (sawDefault) {
                    diagnostics_.error(section.loc,
                                       "duplicate default label");
                }
                sawDefault = true;
                section.isDefault = true;
                expect(TokenKind::Colon, "':'");
            } else {
                diagnostics_.error(current_.loc,
                                   "expected 'case', 'default', or '}'");
                throw ParseFailure{};
            }

            while (!check(TokenKind::KwCase) &&
                   !check(TokenKind::KwDefault) &&
                   !check(TokenKind::RBrace) && !check(TokenKind::End)) {
                section.statements.push_back(parseStatement());
            }
            result->sections.push_back(std::move(section));
        }
        expect(TokenKind::RBrace, "'}'");
        return result;
    }

    StmtPtr parseStatement() {
        if (check(TokenKind::LBrace)) return parseBlock();
        if (isTypeToken(current_.kind)) return parseLocalDeclaration();
        if (check(TokenKind::KwIf)) return parseIf();
        if (check(TokenKind::KwWhile)) return parseWhile();
        if (check(TokenKind::KwDo)) return parseDoWhile();
        if (check(TokenKind::KwFor)) return parseFor();
        if (check(TokenKind::KwSwitch)) return parseSwitch();
        if (check(TokenKind::KwReturn)) return parseReturn();
        if (check(TokenKind::KwPrint)) return parsePrint();

        if (check(TokenKind::KwBreak)) {
            Token token = current_;
            advance();
            expect(TokenKind::Semicolon, "';'");
            return make_unique<BreakStmt>(token.loc);
        }
        if (check(TokenKind::KwContinue)) {
            Token token = current_;
            advance();
            expect(TokenKind::Semicolon, "';'");
            return make_unique<ContinueStmt>(token.loc);
        }

        const SourceLoc loc = current_.loc;
        ExprPtr expression;
        if (!check(TokenKind::Semicolon)) {
            expression = parseExpression();
        }
        expect(TokenKind::Semicolon, "';'");
        return make_unique<ExprStmt>(loc, std::move(expression));
    }

    ExprPtr parseExpression() { return parseAssignment(); }

    ExprPtr parseAssignment() {
        ExprPtr left = parseLogicalOr();
        if (match(TokenKind::Assign)) {
            SourceLoc loc = left->loc;
            return make_unique<AssignExpr>(loc, std::move(left),
                                           parseAssignment());
        }
        return left;
    }

    ExprPtr parseLogicalOr() {
        ExprPtr expression = parseLogicalAnd();
        while (check(TokenKind::OrOr)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseLogicalAnd());
        }
        return expression;
    }

    ExprPtr parseLogicalAnd() {
        ExprPtr expression = parseEquality();
        while (check(TokenKind::AndAnd)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseEquality());
        }
        return expression;
    }

    ExprPtr parseEquality() {
        ExprPtr expression = parseRelational();
        while (check(TokenKind::Equal) || check(TokenKind::NotEqual)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseRelational());
        }
        return expression;
    }

    ExprPtr parseRelational() {
        ExprPtr expression = parseAdditive();
        while (check(TokenKind::Less) || check(TokenKind::LessEqual) ||
               check(TokenKind::Greater) || check(TokenKind::GreaterEqual)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseAdditive());
        }
        return expression;
    }

    ExprPtr parseAdditive() {
        ExprPtr expression = parseMultiplicative();
        while (check(TokenKind::Plus) || check(TokenKind::Minus)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseMultiplicative());
        }
        return expression;
    }

    ExprPtr parseMultiplicative() {
        ExprPtr expression = parseUnary();
        while (check(TokenKind::Star) || check(TokenKind::Slash) ||
               check(TokenKind::Percent)) {
            Token op = current_;
            advance();
            expression = make_unique<BinaryExpr>(
                op.loc, op.text, std::move(expression), parseUnary());
        }
        return expression;
    }

    ExprPtr parseUnary() {
        if (check(TokenKind::Plus) || check(TokenKind::Minus) ||
            check(TokenKind::Bang) || check(TokenKind::PlusPlus) ||
            check(TokenKind::MinusMinus)) {
            Token op = current_;
            advance();
            return make_unique<UnaryExpr>(op.loc, op.text, parseUnary());
        }
        return parsePostfix();
    }

    ExprPtr parsePostfix() {
        ExprPtr expression = parsePrimary();
        for (;;) {
            if (match(TokenKind::LBracket)) {
                const SourceLoc loc = expression->loc;
                ExprPtr index = parseExpression();
                expect(TokenKind::RBracket, "']'");
                expression = make_unique<IndexExpr>(
                    loc, std::move(expression), std::move(index));
                continue;
            }
            if (match(TokenKind::LParen)) {
                auto* name = dynamic_cast<NameExpr*>(expression.get());
                if (!name) {
                    diagnostics_.error(expression->loc,
                                       "only named functions can be called");
                    throw ParseFailure{};
                }
                string callee = name->name;
                const SourceLoc loc = name->loc;
                vector<ExprPtr> arguments;
                if (!check(TokenKind::RParen)) {
                    do {
                        arguments.push_back(parseExpression());
                    } while (match(TokenKind::Comma));
                }
                expect(TokenKind::RParen, "')'");
                expression = make_unique<CallExpr>(
                    loc, std::move(callee), std::move(arguments));
                continue;
            }
            if (check(TokenKind::PlusPlus) ||
                check(TokenKind::MinusMinus)) {
                Token op = current_;
                advance();
                expression = make_unique<UnaryExpr>(
                    op.loc, op.text, std::move(expression), true);
                continue;
            }
            return expression;
        }
    }

    ExprPtr parsePrimary() {
        Token token = current_;
        switch (token.kind) {
            case TokenKind::Identifier:
                advance();
                return make_unique<NameExpr>(token.loc, token.text);
            case TokenKind::IntLiteral:
            case TokenKind::FloatLiteral:
            case TokenKind::CharLiteral:
                advance();
                return make_unique<LiteralExpr>(token.loc, token.text);
            case TokenKind::LParen: {
                advance();
                ExprPtr expression = parseExpression();
                expect(TokenKind::RParen, "')'");
                return expression;
            }
            default:
                diagnostics_.error(token.loc,
                                   "expected an expression, found '" +
                                       (token.text.empty() ? "end of file"
                                                           : token.text) +
                                       "'");
                throw ParseFailure{};
        }
    }

public:
    Parser(const string& source, Diagnostics& diagnostics)
        : lexer_(source, diagnostics), diagnostics_(diagnostics) {
        advance();
    }

    Program parse() {
        Program program;
        try {
            while (!check(TokenKind::End)) {
                if (!isTypeToken(current_.kind)) {
                    diagnostics_.error(current_.loc,
                                       "expected a global declaration or function");
                    throw ParseFailure{};
                }
                Type type = parseType();
                Token name = expect(TokenKind::Identifier, "an identifier");
                if (match(TokenKind::LParen)) {
                    Function function;
                    function.loc = name.loc;
                    function.returnType = type;
                    function.name = name.text;
                    function.parameters = parseParameters();
                    expect(TokenKind::RParen, "')'");
                    if (match(TokenKind::Semicolon)) {
                        function.body = nullptr;
                    } else {
                        function.body = parseBlock();
                    }
                    program.functions.push_back(std::move(function));
                } else {
                    auto declarations =
                        parseDeclarationTail(type, std::move(name), true);
                    expect(TokenKind::Semicolon, "';'");
                    for (auto& declaration : declarations) {
                        program.globals.push_back(std::move(declaration));
                    }
                }
            }
        } catch (const ParseFailure&) {
            // The first syntax error is usually the most actionable. Semantic
            // analysis is skipped when parsing cannot produce a complete AST.
        }
        return program;
    }
};

enum class SymbolKind { Variable, Function };

struct Symbol {
    SymbolKind kind = SymbolKind::Variable;
    Type type;
    optional<int> arraySize;
    vector<Type> parameterTypes;
    bool defined = false;
    SourceLoc loc;
};

class SemanticAnalyzer {
    Diagnostics& diagnostics_;
    std::unordered_map<string, Symbol> globals_;
    std::unordered_map<string, SourceLoc> calledFunctions_;
    vector<std::unordered_map<string, Symbol>> scopes_;
    Type currentReturnType_;
    string currentFunction_;
    int loopDepth_ = 0;
    int switchDepth_ = 0;

    static int rank(Type type) {
        switch (type.base) {
            case BaseType::Char: return 0;
            case BaseType::Int: return 1;
            case BaseType::Float: return 2;
            case BaseType::Double: return 3;
            default: return -1;
        }
    }

    static Type commonNumeric(Type left, Type right) {
        return rank(left) >= rank(right) ? left : right;
    }

    Symbol* lookup(const string& name) {
        for (auto it = scopes_.rbegin(); it != scopes_.rend(); ++it) {
            const auto found = it->find(name);
            if (found != it->end()) return &found->second;
        }
        const auto found = globals_.find(name);
        return found == globals_.end() ? nullptr : &found->second;
    }

    void declareLocal(const VarDecl& declaration) {
        if (declaration.type.isVoid()) {
            diagnostics_.error(declaration.loc,
                               "variable '" + declaration.name +
                                   "' cannot have type void");
        }
        auto& scope = scopes_.back();
        if (scope.count(declaration.name) != 0) {
            diagnostics_.error(declaration.loc,
                               "redeclaration of '" + declaration.name + "'");
            return;
        }
        scope.emplace(declaration.name,
                      Symbol{SymbolKind::Variable, declaration.type,
                             declaration.arraySize, {}, true, declaration.loc});
    }

    void checkAssignment(Type target, Type value, SourceLoc loc,
                         const string& context) {
        if (target.isError() || value.isError()) return;
        if (!target.isNumeric() || !value.isNumeric()) {
            diagnostics_.error(loc, "incompatible types in " + context);
            return;
        }
        if (rank(value) > rank(target)) {
            diagnostics_.warning(loc,
                                 "conversion from '" + value.name() + "' to '" +
                                     target.name() + "' in " + context);
        }
    }

    Type analyzeExpression(Expr* expression) {
        if (!expression) return {BaseType::Void};

        if (auto* literal = dynamic_cast<LiteralExpr*>(expression)) {
            if (!literal->text.empty() && literal->text.front() == '\'') {
                literal->type = {BaseType::Char};
            } else if (literal->text.find_first_of(".eE") != string::npos) {
                literal->type = {BaseType::Double};
            } else {
                literal->type = {BaseType::Int};
            }
            return literal->type;
        }

        if (auto* name = dynamic_cast<NameExpr*>(expression)) {
            Symbol* symbol = lookup(name->name);
            if (!symbol) {
                diagnostics_.error(name->loc,
                                   "use of undeclared identifier '" +
                                       name->name + "'");
                name->type = {BaseType::Error};
                return name->type;
            }
            if (symbol->kind == SymbolKind::Function) {
                diagnostics_.error(name->loc,
                                   "function '" + name->name +
                                       "' used without a call");
                name->type = {BaseType::Error};
                return name->type;
            }
            name->type = symbol->type;
            name->lvalue = !symbol->arraySize;
            name->arrayValue = symbol->arraySize.has_value();
            return name->type;
        }

        if (auto* index = dynamic_cast<IndexExpr*>(expression)) {
            Type baseType = analyzeExpression(index->base.get());
            Type indexType = analyzeExpression(index->index.get());
            if (!index->base->arrayValue) {
                diagnostics_.error(index->base->loc,
                                   "subscripted expression is not an array");
                index->type = {BaseType::Error};
            } else {
                index->type = baseType;
                index->lvalue = true;
            }
            if (!indexType.isError() && !indexType.isIntegral()) {
                diagnostics_.error(index->index->loc,
                                   "array index must have integer type");
            }
            return index->type;
        }

        if (auto* unary = dynamic_cast<UnaryExpr*>(expression)) {
            Type operand = analyzeExpression(unary->operand.get());
            if (unary->op == "++" || unary->op == "--") {
                if (!unary->operand->lvalue) {
                    diagnostics_.error(unary->loc,
                                       "increment/decrement requires a modifiable lvalue");
                }
                if (!operand.isError() && !operand.isNumeric()) {
                    diagnostics_.error(unary->loc,
                                       "increment/decrement requires a numeric operand");
                }
                unary->type = operand;
            } else if (unary->op == "!") {
                if (!operand.isError() && !operand.isNumeric()) {
                    diagnostics_.error(unary->loc,
                                       "logical negation requires a scalar operand");
                }
                unary->type = {BaseType::Int};
            } else {
                if (!operand.isError() && !operand.isNumeric()) {
                    diagnostics_.error(unary->loc,
                                       "unary operator requires a numeric operand");
                }
                unary->type =
                    operand.base == BaseType::Char ? Type{BaseType::Int} : operand;
            }
            return unary->type;
        }

        if (auto* binary = dynamic_cast<BinaryExpr*>(expression)) {
            Type left = analyzeExpression(binary->left.get());
            Type right = analyzeExpression(binary->right.get());
            if (binary->left->arrayValue || binary->right->arrayValue) {
                diagnostics_.error(binary->loc,
                                   "an array cannot be used as a scalar value");
                binary->type = {BaseType::Error};
                return binary->type;
            }
            if (left.isError() || right.isError()) {
                binary->type = {BaseType::Error};
                return binary->type;
            }

            if (binary->op == "&&" || binary->op == "||") {
                if (!left.isNumeric() || !right.isNumeric()) {
                    diagnostics_.error(binary->loc,
                                       "logical operands must be scalar");
                }
                binary->type = {BaseType::Int};
            } else if (binary->op == "==" || binary->op == "!=" ||
                       binary->op == "<" || binary->op == "<=" ||
                       binary->op == ">" || binary->op == ">=") {
                if (!left.isNumeric() || !right.isNumeric()) {
                    diagnostics_.error(binary->loc,
                                       "comparison operands must be numeric");
                }
                binary->type = {BaseType::Int};
            } else if (binary->op == "%") {
                if (!left.isIntegral() || !right.isIntegral()) {
                    diagnostics_.error(binary->loc,
                                       "operator '%' requires integer operands");
                    binary->type = {BaseType::Error};
                } else {
                    binary->type = {BaseType::Int};
                }
                if (auto* literal =
                        dynamic_cast<LiteralExpr*>(binary->right.get());
                    literal && literal->text == "0") {
                    diagnostics_.error(binary->right->loc, "modulo by zero");
                }
            } else {
                if (!left.isNumeric() || !right.isNumeric()) {
                    diagnostics_.error(binary->loc,
                                       "arithmetic operands must be numeric");
                    binary->type = {BaseType::Error};
                } else {
                    binary->type = commonNumeric(left, right);
                    if (binary->type.base == BaseType::Char) {
                        binary->type = {BaseType::Int};
                    }
                }
                if (binary->op == "/") {
                    if (auto* literal =
                            dynamic_cast<LiteralExpr*>(binary->right.get());
                        literal) {
                        try {
                            if (std::stod(literal->text) == 0.0) {
                                diagnostics_.error(binary->right->loc,
                                                   "division by zero");
                            }
                        } catch (...) {
                        }
                    }
                }
            }
            return binary->type;
        }

        if (auto* assignment = dynamic_cast<AssignExpr*>(expression)) {
            Type target = analyzeExpression(assignment->target.get());
            Type value = analyzeExpression(assignment->value.get());
            if (!assignment->target->lvalue) {
                diagnostics_.error(assignment->target->loc,
                                   "left side of assignment is not a modifiable lvalue");
            }
            if (assignment->value->arrayValue) {
                diagnostics_.error(assignment->value->loc,
                                   "an array cannot be assigned as a scalar value");
            }
            checkAssignment(target, value, assignment->loc, "assignment");
            assignment->type = target;
            return assignment->type;
        }

        if (auto* call = dynamic_cast<CallExpr*>(expression)) {
            Symbol* symbol = lookup(call->callee);
            if (!symbol) {
                diagnostics_.error(call->loc,
                                   "call to undeclared function '" +
                                       call->callee + "'");
                call->type = {BaseType::Error};
            } else if (symbol->kind != SymbolKind::Function) {
                diagnostics_.error(call->loc,
                                   "'" + call->callee + "' is not a function");
                call->type = {BaseType::Error};
            } else {
                call->type = symbol->type;
                calledFunctions_.emplace(call->callee, call->loc);
                if (call->arguments.size() != symbol->parameterTypes.size()) {
                    diagnostics_.error(
                        call->loc,
                        "function '" + call->callee + "' expects " +
                            std::to_string(symbol->parameterTypes.size()) +
                            " argument(s), got " +
                            std::to_string(call->arguments.size()));
                }
            }

            for (std::size_t i = 0; i < call->arguments.size(); ++i) {
                Type argument = analyzeExpression(call->arguments[i].get());
                if (call->arguments[i]->arrayValue) {
                    diagnostics_.error(call->arguments[i]->loc,
                                       "array arguments are not supported");
                }
                if (symbol && symbol->kind == SymbolKind::Function &&
                    i < symbol->parameterTypes.size()) {
                    checkAssignment(symbol->parameterTypes[i], argument,
                                    call->arguments[i]->loc,
                                    "argument " + std::to_string(i + 1) +
                                        " of '" + call->callee + "'");
                }
            }
            return call->type;
        }

        expression->type = {BaseType::Error};
        return expression->type;
    }

    void requireCondition(Expr* expression) {
        Type type = analyzeExpression(expression);
        if (!type.isError() && !type.isNumeric()) {
            diagnostics_.error(expression->loc,
                               "condition must have scalar type");
        }
        if (expression->arrayValue) {
            diagnostics_.error(expression->loc,
                               "array cannot be used as a condition");
        }
    }

    static optional<long long> constantInteger(const Expr* expression) {
        if (const auto* literal = dynamic_cast<const LiteralExpr*>(expression)) {
            try {
                if (!literal->text.empty() && literal->text.front() == '\'') {
                    if (literal->text.size() == 3) return literal->text[1];
                    if (literal->text.size() == 4 && literal->text[1] == '\\') {
                        switch (literal->text[2]) {
                            case 'n': return '\n';
                            case 't': return '\t';
                            case 'r': return '\r';
                            case '0': return '\0';
                            default: return literal->text[2];
                        }
                    }
                    return std::nullopt;
                }
                if (literal->text.find_first_of(".eE") != string::npos) {
                    return std::nullopt;
                }
                return std::stoll(literal->text);
            } catch (...) {
                return std::nullopt;
            }
        }
        if (const auto* unary = dynamic_cast<const UnaryExpr*>(expression);
            unary && !unary->postfix &&
            (unary->op == "+" || unary->op == "-")) {
            optional<long long> value = constantInteger(unary->operand.get());
            if (value) return unary->op == "-" ? -*value : *value;
        }
        return std::nullopt;
    }

    static bool isConstantExpression(const Expr* expression) {
        if (dynamic_cast<const LiteralExpr*>(expression)) return true;
        if (const auto* unary = dynamic_cast<const UnaryExpr*>(expression)) {
            return !unary->postfix &&
                   (unary->op == "+" || unary->op == "-" ||
                    unary->op == "!") &&
                   isConstantExpression(unary->operand.get());
        }
        if (const auto* binary = dynamic_cast<const BinaryExpr*>(expression)) {
            return isConstantExpression(binary->left.get()) &&
                   isConstantExpression(binary->right.get());
        }
        return false;
    }

    void analyzeDeclaration(VarDecl& declaration, bool local) {
        if (local) declareLocal(declaration);
        if (declaration.initializer) {
            Type value = analyzeExpression(declaration.initializer.get());
            if (declaration.initializer->arrayValue) {
                diagnostics_.error(declaration.initializer->loc,
                                   "an array cannot be used as an initializer");
            }
            checkAssignment(declaration.type, value, declaration.loc,
                            "initializer of '" + declaration.name + "'");
        }
    }

    void analyzeBlock(BlockStmt* block, bool createScope) {
        if (createScope) scopes_.emplace_back();
        for (auto& statement : block->statements) {
            analyzeStatement(statement.get());
        }
        if (createScope) scopes_.pop_back();
    }

    void analyzeControlledStatement(Stmt* statement) {
        if (dynamic_cast<BlockStmt*>(statement)) {
            analyzeStatement(statement);
            return;
        }
        scopes_.emplace_back();
        analyzeStatement(statement);
        scopes_.pop_back();
    }

    void analyzeStatement(Stmt* statement) {
        if (auto* block = dynamic_cast<BlockStmt*>(statement)) {
            analyzeBlock(block, true);
            return;
        }
        if (auto* declaration = dynamic_cast<DeclStmt*>(statement)) {
            for (auto& item : declaration->declarations) {
                analyzeDeclaration(item, true);
            }
            return;
        }
        if (auto* expression = dynamic_cast<ExprStmt*>(statement)) {
            analyzeExpression(expression->expression.get());
            return;
        }
        if (auto* ifStatement = dynamic_cast<IfStmt*>(statement)) {
            requireCondition(ifStatement->condition.get());
            analyzeControlledStatement(ifStatement->thenBranch.get());
            if (ifStatement->elseBranch) {
                analyzeControlledStatement(ifStatement->elseBranch.get());
            }
            return;
        }
        if (auto* whileStatement = dynamic_cast<WhileStmt*>(statement)) {
            requireCondition(whileStatement->condition.get());
            ++loopDepth_;
            analyzeControlledStatement(whileStatement->body.get());
            --loopDepth_;
            return;
        }
        if (auto* doStatement = dynamic_cast<DoWhileStmt*>(statement)) {
            ++loopDepth_;
            analyzeControlledStatement(doStatement->body.get());
            --loopDepth_;
            requireCondition(doStatement->condition.get());
            return;
        }
        if (auto* forStatement = dynamic_cast<ForStmt*>(statement)) {
            scopes_.emplace_back();
            for (auto& declaration : forStatement->initDeclarations) {
                analyzeDeclaration(declaration, true);
            }
            analyzeExpression(forStatement->initializer.get());
            if (forStatement->condition) {
                requireCondition(forStatement->condition.get());
            }
            analyzeExpression(forStatement->update.get());
            ++loopDepth_;
            analyzeControlledStatement(forStatement->body.get());
            --loopDepth_;
            scopes_.pop_back();
            return;
        }
        if (auto* returnStatement = dynamic_cast<ReturnStmt*>(statement)) {
            if (currentReturnType_.isVoid()) {
                if (returnStatement->value) {
                    analyzeExpression(returnStatement->value.get());
                    diagnostics_.error(returnStatement->loc,
                                       "void function '" + currentFunction_ +
                                           "' cannot return a value");
                }
            } else if (!returnStatement->value) {
                diagnostics_.error(returnStatement->loc,
                                   "non-void function '" + currentFunction_ +
                                       "' must return a value");
            } else {
                Type value = analyzeExpression(returnStatement->value.get());
                if (returnStatement->value->arrayValue) {
                    diagnostics_.error(returnStatement->value->loc,
                                       "an array cannot be returned as a scalar value");
                }
                checkAssignment(currentReturnType_, value,
                                returnStatement->loc, "return statement");
            }
            return;
        }
        if (dynamic_cast<BreakStmt*>(statement)) {
            if (loopDepth_ == 0 && switchDepth_ == 0) {
                diagnostics_.error(statement->loc,
                                   "'break' is only valid in a loop or switch");
            }
            return;
        }
        if (dynamic_cast<ContinueStmt*>(statement)) {
            if (loopDepth_ == 0) {
                diagnostics_.error(statement->loc,
                                   "'continue' is only valid in a loop");
            }
            return;
        }
        if (auto* print = dynamic_cast<PrintStmt*>(statement)) {
            Type value = analyzeExpression(print->value.get());
            if (!value.isError() && !value.isNumeric()) {
                diagnostics_.error(print->loc,
                                   "printed expression must be numeric");
            }
            if (print->value->arrayValue) {
                diagnostics_.error(print->loc,
                                   "an array cannot be printed directly");
            }
            return;
        }
        if (auto* switchStatement = dynamic_cast<SwitchStmt*>(statement)) {
            Type value = analyzeExpression(switchStatement->value.get());
            if (!value.isError() && !value.isIntegral()) {
                diagnostics_.error(switchStatement->value->loc,
                                   "switch expression must have integer type");
            }
            std::unordered_set<long long> labels;
            ++switchDepth_;
            for (auto& section : switchStatement->sections) {
                scopes_.emplace_back();
                if (!section.isDefault) {
                    Type labelType = analyzeExpression(section.label.get());
                    if (!labelType.isError() && !labelType.isIntegral()) {
                        diagnostics_.error(section.label->loc,
                                           "case label must have integer type");
                    }
                    optional<long long> value =
                        constantInteger(section.label.get());
                    if (!value) {
                        diagnostics_.error(section.label->loc,
                                           "case label must be an integer constant");
                    } else if (!labels.insert(*value).second) {
                        diagnostics_.error(section.label->loc,
                                           "duplicate case label");
                    }
                }
                for (auto& child : section.statements) {
                    analyzeStatement(child.get());
                }
                scopes_.pop_back();
            }
            --switchDepth_;
        }
    }

    bool definitelyReturns(const Stmt* statement) const {
        if (dynamic_cast<const ReturnStmt*>(statement)) return true;
        if (const auto* block = dynamic_cast<const BlockStmt*>(statement)) {
            for (const auto& child : block->statements) {
                if (definitelyReturns(child.get())) return true;
            }
            return false;
        }
        if (const auto* ifStatement =
                dynamic_cast<const IfStmt*>(statement)) {
            return ifStatement->elseBranch &&
                   definitelyReturns(ifStatement->thenBranch.get()) &&
                   definitelyReturns(ifStatement->elseBranch.get());
        }
        if (const auto* switchStatement =
                dynamic_cast<const SwitchStmt*>(statement)) {
            bool hasDefault = false;
            if (switchStatement->sections.empty()) return false;
            for (const auto& section : switchStatement->sections) {
                hasDefault = hasDefault || section.isDefault;
                bool sectionReturns = false;
                for (const auto& child : section.statements) {
                    if (definitelyReturns(child.get())) {
                        sectionReturns = true;
                        break;
                    }
                }
                if (!sectionReturns) return false;
            }
            return hasDefault;
        }
        return false;
    }

    static vector<Type> parameterTypes(const Function& function) {
        vector<Type> types;
        for (const auto& parameter : function.parameters) {
            types.push_back(parameter.type);
        }
        return types;
    }

    static bool sameSignature(const Symbol& symbol,
                              const Function& function) {
        return symbol.type == function.returnType &&
               symbol.parameterTypes == parameterTypes(function);
    }

public:
    explicit SemanticAnalyzer(Diagnostics& diagnostics)
        : diagnostics_(diagnostics) {}

    void analyze(Program& program) {
        for (const auto& global : program.globals) {
            if (global.type.isVoid()) {
                diagnostics_.error(global.loc,
                                   "variable '" + global.name +
                                       "' cannot have type void");
            }
            const auto [it, inserted] = globals_.emplace(
                global.name,
                Symbol{SymbolKind::Variable, global.type, global.arraySize,
                       {}, true, global.loc});
            if (!inserted) {
                diagnostics_.error(global.loc,
                                   "redeclaration of global '" + global.name +
                                       "'");
            }
        }

        for (const auto& function : program.functions) {
            for (const auto& parameter : function.parameters) {
                if (parameter.type.isVoid()) {
                    diagnostics_.error(
                        parameter.loc,
                        "parameter '" + parameter.name +
                            "' cannot have type void");
                }
            }
            auto found = globals_.find(function.name);
            if (found == globals_.end()) {
                globals_.emplace(
                    function.name,
                    Symbol{SymbolKind::Function, function.returnType,
                           std::nullopt, parameterTypes(function),
                           function.body != nullptr, function.loc});
            } else if (found->second.kind != SymbolKind::Function) {
                diagnostics_.error(function.loc,
                                   "'" + function.name +
                                       "' was previously declared as a variable");
            } else if (!sameSignature(found->second, function)) {
                diagnostics_.error(function.loc,
                                   "conflicting declaration of function '" +
                                       function.name + "'");
            } else if (function.body && found->second.defined) {
                diagnostics_.error(function.loc,
                                   "redefinition of function '" +
                                       function.name + "'");
            } else if (function.body) {
                found->second.defined = true;
            }
        }

        scopes_.emplace_back();
        for (auto& global : program.globals) {
            if (global.initializer) {
                Type value = analyzeExpression(global.initializer.get());
                if (!isConstantExpression(global.initializer.get())) {
                    diagnostics_.error(
                        global.initializer->loc,
                        "global initializer for '" + global.name +
                            "' must be a constant expression");
                }
                checkAssignment(global.type, value, global.loc,
                                "initializer of '" + global.name + "'");
            }
        }
        scopes_.pop_back();

        for (auto& function : program.functions) {
            if (!function.body) continue;
            currentReturnType_ = function.returnType;
            currentFunction_ = function.name;
            scopes_.emplace_back();
            for (const auto& parameter : function.parameters) {
                auto& scope = scopes_.back();
                if (scope.count(parameter.name) != 0) {
                    diagnostics_.error(
                        parameter.loc,
                        "duplicate parameter '" + parameter.name +
                            "' in function '" + function.name + "'");
                } else {
                    scope.emplace(
                        parameter.name,
                        Symbol{SymbolKind::Variable, parameter.type,
                               std::nullopt, {}, true, parameter.loc});
                }
            }
            analyzeBlock(function.body.get(), false);
            if (!function.returnType.isVoid() &&
                !definitelyReturns(function.body.get())) {
                diagnostics_.warning(
                    function.loc,
                    "control may reach the end of non-void function '" +
                        function.name + "'");
            }
            scopes_.pop_back();
        }

        for (const auto& [name, loc] : calledFunctions_) {
            const auto function = globals_.find(name);
            if (function != globals_.end() &&
                function->second.kind == SymbolKind::Function &&
                !function->second.defined) {
                diagnostics_.error(loc,
                                   "function '" + name +
                                       "' is declared but never defined");
            }
        }

        const auto main = globals_.find("main");
        if (main == globals_.end() ||
            main->second.kind != SymbolKind::Function ||
            !main->second.defined) {
            diagnostics_.error({1, 1},
                               "program must define function 'main'");
        } else if (main->second.type.base != BaseType::Int ||
                   !main->second.parameterTypes.empty()) {
            diagnostics_.error(main->second.loc,
                               "'main' must have signature int main()");
        }
    }
};

class CEmitter {
    static void emitParameterList(std::ostream& out,
                                  const vector<Parameter>& parameters) {
        if (parameters.empty()) {
            out << "void";
            return;
        }
        for (std::size_t i = 0; i < parameters.size(); ++i) {
            if (i != 0) out << ", ";
            out << parameters[i].type.name() << ' '
                << backendName(parameters[i].name);
        }
    }

public:
    static string emit(const Program& program) {
        std::ostringstream out;
        out << "/* Generated by the teaching-language compiler. */\n"
            << "extern int printf(const char *, ...);\n\n";

        std::unordered_set<string> prototypes;
        for (const auto& function : program.functions) {
            if (!prototypes.insert(function.name).second) continue;
            out << function.returnType.name() << ' '
                << backendName(function.name) << '(';
            emitParameterList(out, function.parameters);
            out << ");\n";
        }
        if (!program.functions.empty()) out << '\n';

        for (const auto& global : program.globals) {
            emitVarDecl(out, global);
            out << ";\n";
        }
        if (!program.globals.empty()) out << '\n';

        std::unordered_set<string> definitions;
        for (const auto& function : program.functions) {
            if (!function.body ||
                !definitions.insert(function.name).second) {
                continue;
            }
            out << function.returnType.name() << ' '
                << backendName(function.name) << '(';
            emitParameterList(out, function.parameters);
            out << ") ";
            function.body->emit(out, 0);
            out << '\n';
        }
        return out.str();
    }
};

static string jsonEscape(const string& value) {
    static const char* hex = "0123456789abcdef";
    string escaped;
    escaped.reserve(value.size() + 16);
    for (const unsigned char c : value) {
        switch (c) {
            case '"': escaped += "\\\""; break;
            case '\\': escaped += "\\\\"; break;
            case '\b': escaped += "\\b"; break;
            case '\f': escaped += "\\f"; break;
            case '\n': escaped += "\\n"; break;
            case '\r': escaped += "\\r"; break;
            case '\t': escaped += "\\t"; break;
            default:
                if (c < 0x20) {
                    escaped += "\\u00";
                    escaped += hex[(c >> 4) & 0x0f];
                    escaped += hex[c & 0x0f];
                } else {
                    escaped.push_back(static_cast<char>(c));
                }
        }
    }
    return escaped;
}

static int sourceLineCount(const string& source) {
    if (source.empty()) return 0;
    return 1 + static_cast<int>(
                   std::count(source.begin(), source.end(), '\n'));
}

static void emitInspectionJson(const Program& program,
                               const vector<Token>& tokens,
                               const Diagnostics& diagnostics,
                               const string& source) {
    const vector<SymbolRow> symbols = collectSymbols(program);
    const bool ok = diagnostics.errors() == 0;
    std::cout << "{\n";
    std::cout << "  \"ok\": " << (ok ? "true" : "false") << ",\n";
    std::cout << "  \"stats\": {\"lines\": " << sourceLineCount(source)
              << ", \"tokens\": " << tokens.size()
              << ", \"symbols\": " << symbols.size()
              << ", \"errors\": " << diagnostics.errors()
              << ", \"warnings\": " << diagnostics.warnings() << "},\n";
    std::cout << "  \"tokens\": [\n";
    for (std::size_t i = 0; i < tokens.size(); ++i) {
        const Token& token = tokens[i];
        std::cout << "    {\"kind\": \"" << tokenKindName(token.kind)
                  << "\", \"category\": \"" << tokenCategory(token.kind)
                  << "\", \"lexeme\": \"" << jsonEscape(token.text)
                  << "\", \"line\": " << token.loc.line
                  << ", \"column\": " << token.loc.column << "}";
        std::cout << (i + 1 == tokens.size() ? "\n" : ",\n");
    }
    std::cout << "  ],\n";
    std::cout << "  \"ast\": \"" << jsonEscape(buildAstTree(program))
              << "\",\n";
    std::cout << "  \"symbols\": [\n";
    for (std::size_t i = 0; i < symbols.size(); ++i) {
        const SymbolRow& symbol = symbols[i];
        std::cout << "    {\"scope\": \"" << jsonEscape(symbol.scope)
                  << "\", \"kind\": \"" << jsonEscape(symbol.kind)
                  << "\", \"name\": \"" << jsonEscape(symbol.name)
                  << "\", \"type\": \"" << jsonEscape(symbol.type)
                  << "\", \"detail\": \"" << jsonEscape(symbol.detail)
                  << "\", \"line\": " << symbol.line << "}";
        std::cout << (i + 1 == symbols.size() ? "\n" : ",\n");
    }
    std::cout << "  ],\n";
    std::cout << "  \"diagnostics\": [\n";
    const auto& entries = diagnostics.entries();
    for (std::size_t i = 0; i < entries.size(); ++i) {
        const DiagnosticEntry& entry = entries[i];
        std::cout << "    {\"severity\": \"" << entry.severity
                  << "\", \"message\": \"" << jsonEscape(entry.message)
                  << "\", \"line\": " << entry.loc.line
                  << ", \"column\": " << entry.loc.column << "}";
        std::cout << (i + 1 == entries.size() ? "\n" : ",\n");
    }
    std::cout << "  ],\n";
    const string generated = ok ? CEmitter::emit(program) : "";
    std::cout << "  \"generatedC\": \"" << jsonEscape(generated) << "\"\n";
    std::cout << "}\n";
}

struct Options {
    string input;
    string output = "a.out";
    optional<string> emitC;
    bool assemblyOnly = false;
    bool checkOnly = false;
    bool inspectJson = false;
    bool showHelp = false;
};

static void printUsage(std::ostream& out) {
    out << "Usage: compiler [options] <source-file>\n"
        << "Options:\n"
        << "  -o <path>          Set executable or assembly output path\n"
        << "  -S                 Emit assembly instead of an executable\n"
        << "  --emit-c <path>    Keep the generated C backend input\n"
        << "  --check            Parse and type-check without code generation\n"
        << "  --inspect-json     Emit compiler stages as machine-readable JSON\n"
        << "  -h, --help         Show this help\n";
}

static optional<Options> parseOptions(int argc, char** argv) {
    Options options;
    for (int i = 1; i < argc; ++i) {
        const string argument = argv[i];
        if (argument == "-h" || argument == "--help") {
            options.showHelp = true;
        } else if (argument == "-S") {
            options.assemblyOnly = true;
        } else if (argument == "--check") {
            options.checkOnly = true;
        } else if (argument == "--inspect-json") {
            options.inspectJson = true;
        } else if (argument == "-o" || argument == "--emit-c") {
            if (++i >= argc) {
                std::cerr << "compiler: missing value after " << argument << '\n';
                return std::nullopt;
            }
            if (argument == "-o") {
                options.output = argv[i];
            } else {
                options.emitC = argv[i];
            }
        } else if (!argument.empty() && argument[0] == '-') {
            std::cerr << "compiler: unknown option '" << argument << "'\n";
            return std::nullopt;
        } else if (!options.input.empty()) {
            std::cerr << "compiler: only one source file is supported\n";
            return std::nullopt;
        } else {
            options.input = argument;
        }
    }
    if (options.assemblyOnly && options.output == "a.out" &&
        !options.input.empty()) {
        const std::size_t slash = options.input.find_last_of('/');
        const std::size_t dot = options.input.find_last_of('.');
        const std::size_t begin = slash == string::npos ? 0 : slash + 1;
        const std::size_t end =
            dot == string::npos || dot < begin ? options.input.size() : dot;
        options.output = options.input.substr(begin, end - begin) + ".s";
    }
    return options;
}

static optional<string> readFile(const string& path) {
    std::ifstream input(path, std::ios::binary);
    if (!input) return std::nullopt;
    std::ostringstream contents;
    contents << input.rdbuf();
    return contents.str();
}

static bool writeFile(const string& path, const string& contents) {
    std::ofstream output(path, std::ios::binary | std::ios::trunc);
    if (!output) return false;
    output << contents;
    return output.good();
}

static bool samePath(const string& left, const string& right) {
    std::error_code error;
    if (std::filesystem::exists(left, error) &&
        std::filesystem::exists(right, error)) {
        const bool equivalent = std::filesystem::equivalent(left, right, error);
        if (!error) return equivalent;
    }
    error.clear();
    const auto absoluteLeft =
        std::filesystem::absolute(left, error).lexically_normal();
    if (error) return left == right;
    const auto absoluteRight =
        std::filesystem::absolute(right, error).lexically_normal();
    return error ? left == right : absoluteLeft == absoluteRight;
}

static int runProcess(const vector<string>& arguments) {
    vector<char*> argv;
    argv.reserve(arguments.size() + 1);
    for (const auto& argument : arguments) {
        argv.push_back(const_cast<char*>(argument.c_str()));
    }
    argv.push_back(nullptr);

    const pid_t child = fork();
    if (child < 0) {
        std::cerr << "compiler: fork failed: " << std::strerror(errno) << '\n';
        return 1;
    }
    if (child == 0) {
        execvp(argv[0], argv.data());
        std::cerr << "compiler: cannot run " << arguments[0] << ": "
                  << std::strerror(errno) << '\n';
        _exit(127);
    }

    int status = 0;
    if (waitpid(child, &status, 0) < 0) {
        std::cerr << "compiler: waitpid failed: " << std::strerror(errno)
                  << '\n';
        return 1;
    }
    if (WIFEXITED(status)) return WEXITSTATUS(status);
    if (WIFSIGNALED(status)) {
        std::cerr << "compiler: backend terminated by signal "
                  << WTERMSIG(status) << '\n';
    }
    return 1;
}

int main(int argc, char** argv) {
    optional<Options> parsedOptions = parseOptions(argc, argv);
    if (!parsedOptions) {
        printUsage(std::cerr);
        return 2;
    }
    Options options = std::move(*parsedOptions);
    if (options.showHelp) {
        printUsage(std::cout);
        return 0;
    }
    if (options.input.empty()) {
        std::cerr << "compiler: no source file provided\n";
        printUsage(std::cerr);
        return 2;
    }

    optional<string> source = readFile(options.input);
    if (!source) {
        std::cerr << "compiler: cannot read '" << options.input << "'\n";
        return 2;
    }

    Diagnostics diagnostics(options.input, !options.inspectJson);
    vector<Token> inspectionTokens;
    if (options.inspectJson) {
        Lexer inspectionLexer(*source, diagnostics);
        for (;;) {
            Token token = inspectionLexer.next();
            if (token.kind == TokenKind::End) break;
            inspectionTokens.push_back(std::move(token));
        }
    }
    Parser parser(*source, diagnostics);
    Program program = parser.parse();
    if (diagnostics.errors() == 0) {
        SemanticAnalyzer analyzer(diagnostics);
        analyzer.analyze(program);
    }
    if (options.inspectJson) {
        emitInspectionJson(program, inspectionTokens, diagnostics, *source);
        return diagnostics.errors() == 0 ? 0 : 1;
    }
    if (diagnostics.errors() != 0) {
        std::cerr << "compiler: failed with " << diagnostics.errors()
                  << " error(s) and " << diagnostics.warnings()
                  << " warning(s)\n";
        return 1;
    }
    if (options.checkOnly) {
        std::cout << options.input << ": semantic check passed";
        if (diagnostics.warnings() != 0) {
            std::cout << " with " << diagnostics.warnings() << " warning(s)";
        }
        std::cout << '\n';
        return 0;
    }

    if (samePath(options.input, options.output)) {
        std::cerr << "compiler: output path must not overwrite the source file\n";
        return 2;
    }
    if (options.emitC && samePath(options.input, *options.emitC)) {
        std::cerr << "compiler: generated C path must not overwrite the source file\n";
        return 2;
    }
    if (options.emitC && samePath(options.output, *options.emitC)) {
        std::cerr << "compiler: output and generated C paths must be different\n";
        return 2;
    }

    const string generated = CEmitter::emit(program);
    string backendInput;
    bool removeBackendInput = false;
    if (options.emitC) {
        backendInput = *options.emitC;
        if (!writeFile(backendInput, generated)) {
            std::cerr << "compiler: cannot write generated C file '"
                      << backendInput << "'\n";
            return 2;
        }
    } else {
        vector<char> pattern;
        const string name = "/tmp/compiler-XXXXXX.c";
        pattern.assign(name.begin(), name.end());
        pattern.push_back('\0');
        const int fd = mkstemps(pattern.data(), 2);
        if (fd < 0) {
            std::cerr << "compiler: cannot create temporary file: "
                      << std::strerror(errno) << '\n';
            return 2;
        }
        close(fd);
        backendInput = pattern.data();
        removeBackendInput = true;
        if (!writeFile(backendInput, generated)) {
            std::cerr << "compiler: cannot write temporary backend input\n";
            std::remove(backendInput.c_str());
            return 2;
        }
    }

    vector<string> command = {"gcc", "-x", "c", "-std=c11", "-Wall",
                              "-Wextra", "-pedantic"};
    if (options.assemblyOnly) {
        command.push_back("-S");
        command.push_back("-O0");
    }
    command.push_back(backendInput);
    command.push_back("-o");
    command.push_back(options.output);
    const int backendStatus = runProcess(command);
    if (removeBackendInput) {
        std::remove(backendInput.c_str());
    }
    if (backendStatus != 0) {
        std::cerr << "compiler: native backend failed\n";
        return backendStatus;
    }

    std::cout << "compiled " << options.input << " -> " << options.output;
    if (diagnostics.warnings() != 0) {
        std::cout << " (" << diagnostics.warnings() << " warning(s))";
    }
    std::cout << '\n';
    return 0;
}
