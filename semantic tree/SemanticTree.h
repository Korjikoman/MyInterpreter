#ifndef SEMANTIC_TREE_H
#define SEMANTIC_TREE_H

#include "SemTreeControl.h"

#include <array>
#include <map>
#include <vector>

using Tlex = std::string;
constexpr int MAXCODE = 10000;

struct Operand {
    bool isLink = false;
    bool isConst = false;
    int number = -1;
    Tlex lex;

    static Operand immediate(const Tlex& lex, bool isConst = false);
    static Operand link(int number);
};

struct Triada {
    Tlex oper;
    Operand operand1, operand2;
};

enum class SyntaxKind {
    Grammar, Token, Operation, Constant, Name, Program, Class, Function,
    Block, Declaration, Assignment, If, For, Return, Call
};

struct SyntaxNode {
    SyntaxKind kind;
    Tlex lex;
    ValueType type;
    std::vector<std::shared_ptr<SyntaxNode>> children;
    Tlex receiver; // объект для call; "this" для неявного вызова метода
};
using Syntax = std::shared_ptr<SyntaxNode>;

// Таблица объявлений и проверки наследуются от SemTreeControl.
// Сокращение синтаксического дерева и генерация кода выполняются после разбора.
class SemanticTree : public SemTreeControl {
    Syntax syntaxRoot;
    std::vector<Syntax> syntaxStack;
    std::map<std::string, int> symbolCounts;
    std::vector<int> returnJumps;
    int nextTemporary = 0;

    static Syntax reduce(Syntax node);
    static void printSyntax(std::ostream& out, const Syntax& node, int depth);
    static std::string prefix(DataType type);
    int emit(const Tlex& operation, Operand first = {}, Operand second = {});
    Operand convert(Operand operand, ValueType from, ValueType to);
    Operand generateExpression(const Syntax& node);
    Operand generateLogical(const Syntax& node);
    void generateStatement(const Syntax& node);
    void generateFunction(const Syntax& node);
    static bool containsCall(const Syntax& node);

public:
    explicit SemanticTree(TScaner* scanner) : SemTreeControl(scanner) {}

    std::array<Triada, MAXCODE> code{};
    int nextCode = 0; // первый свободный элемент code; индексы начинаются с нуля

    static Syntax makeSyntax(SyntaxKind kind, const Tlex& lex = {}, ValueType type = {},
                             std::vector<Syntax> children = {});
    void beginSyntax(SyntaxKind kind, const Tlex& lex = {}, ValueType type = {});
    void endSyntax();
    void appendSyntax(const Syntax& node);
    void nameSymbol(Node* node, const std::string& owner = {});
    void reduceSyntaxTree();
    void generateCode();
    const Syntax& getSyntaxTree() const { return syntaxRoot; }
    void printReducedTree(std::ostream& out) const;
    void printCode(std::ostream& out) const;
};

#endif
