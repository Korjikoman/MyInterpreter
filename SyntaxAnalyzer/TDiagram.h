#ifndef TDIAGRAM_H
#define TDIAGRAM_H

#include "../LexicalAnalyzer/Scaner.h"
#include "../semantic tree/SemTreeControl.h"

#include <iosfwd>
#include <string>

class TDiagram {
private:
    TScaner* sc; // сканер, из которого получаем очередные лексемы
    SemTreeControl semanticTree;
    Node* currentFunction = nullptr;
    bool currentFunctionHasReturn = false;

    // Программа, описания классов и переменных, функция main.
    void externalDescriptions();
    void externalDescription();
    void mainProgram();
    void classDescription();
    Node* classMember(Node* member);
    void predeclareClassMembers();
    void skipClassMethodBody();
    void skipFieldInitializer();
    ValueType type(bool resolveNamedType = true);
    void dataDescription();
    void declarator(ValueType declaredType);

    // Составной оператор, его элементы и отдельные операторы.
    void block(Node * member);
    void blockElement();
    void statement();
    void assignment();
    void forStatement();
    void returnStatement();
    ValueType leftValue();
    void methodCall();
    void identifierStatement();
    Node* identifierPath();

    // Выражение с уровнями приоритета операций.
    TData expression();
    TData logicalOr();
    TData logicalAnd();
    TData equality();
    TData relation();
    TData addition();
    TData multiplication();
    TData unary();
    TData primary();
    TData operand();

    void expect(int expectedType);
    std::string consume(int expectedType);

    void printSnapshot();
    void assignValue(Node* variable, const TData& result);
    int lookForward(int offset = 0);

public:
    explicit TDiagram(TScaner* scanner) : sc(scanner), semanticTree(scanner) {}

    // Начальная диаграмма <Программа>. С неё начинается разбор текста.
    void S_progr();
    void printSemanticTree(std::ostream& out) const;
};

#endif // TDIAGRAM_H
