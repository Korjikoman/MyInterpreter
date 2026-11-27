#ifndef TDIAGRAM_H
#define TDIAGRAM_H

#include "../LexicalAnalyzer/Scaner.h"
#include "../semantic tree/SemanticTree.h"

#include <iosfwd>
#include <string>
#include <vector>

enum class InterpretationMode { Manual, Automatic, Compilation };

class TDiagram {
private:
    TScaner* sc; // сканер, из которого получаем очередные лексемы
    SemanticTree semanticTree;
    bool& FlInt;
    InterpretationMode mode;
    Node* currentFunction = nullptr;
    bool currentFunctionHasReturn = false;
    std::vector<std::size_t> activeManualMethods;
    std::string identifierName;
    std::string identifierReceiver;
    bool compiling() const { return mode == InterpretationMode::Compilation; }
    std::string declarationOwner() const;
    void declareSyntax(Node* node);
    TData binaryResult(TData left, TData right, int operation);
    TData grammarResult(TData value, const std::string& grammar);
    static std::string operationText(int operation);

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
    void ifStatement();
    void forStatement();
    void returnStatement();
    ValueType leftValue();
    void methodCall();
    void identifierStatement();
    Node* identifierPath();
    TData callMethod(Node* method);
    static bool asBool(const TData& value);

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

    void assignValue(Node* variable, const TData& result, bool checkType = true,
                     const std::string& target = {});
    int lookForward(int offset = 0);

public:
    explicit TDiagram(TScaner* scanner, bool interpret = true,
                      InterpretationMode interpretationMode = InterpretationMode::Automatic)
        : sc(scanner), semanticTree(scanner), FlInt(semanticTree.FlInt), mode(interpretationMode) {
        FlInt = interpret;
    }
    void setInterpretationFlag(bool enabled) { FlInt = enabled; }
    bool getInterpretationFlag() const { return FlInt; }

    // Начальная диаграмма <Программа>. С неё начинается разбор текста.
    void S_progr();
    void printSemanticTree(std::ostream& out) const;
    void printIntermediateCode(std::ostream& out) const;
    const SemanticTree& getSemanticTree() const { return semanticTree; }
};

#endif // TDIAGRAM_H
