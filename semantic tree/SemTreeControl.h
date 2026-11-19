#ifndef SEM_TREE_CONTROL_H
#define SEM_TREE_CONTROL_H

#include "SemTreeBase.h"
#include "../LexicalAnalyzer/Scaner.h"

class SemTreeControl : public SemTreeBase {
private:
    TScaner* sc;
    bool checkVariableName(const std::string& id) const;
    static bool isScalar(ValueType type);
    static const int ONE = 1;
    static const int NIL = 0;

public:
    explicit SemTreeControl(TScaner* scanner) : sc(scanner) {}

    Node* declareClass(const std::string& id);
    Node* declareVariable(const std::string& id, ValueType type);
    Node* declareFunction(const std::string& id, ValueType resultType);
    ValueType namedType(const std::string& id) const;
    Node* requireName(const std::string& id) const;
    Node* requireMember(Node* object, const std::string& id) const;
    ValueType variableType(Node* node) const;
    ValueType callType(Node* node) const;

    ValueType unaryType(int operation, ValueType operand) const;
    ValueType binaryType(int operation, ValueType left, ValueType right) const;

    TData* getDataBinary(TData* t1, TData* t2, int oper);
    TData* getDataUnary(TData* t1, int oper);


    void checkAssignment(ValueType target, ValueType source) const;
    void checkCondition(ValueType type) const;
    void checkReturn(Node* function, ValueType type) const;
    void checkFunctionEnd(Node* function, bool returnsValue) const;
};

#endif
