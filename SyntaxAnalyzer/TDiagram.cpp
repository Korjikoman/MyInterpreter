#include "TDiagram.h"

#include <algorithm>
#include <sstream>
#include <stdexcept>

namespace {
// Локальная копия FlInt: вложенная конструкция не может включить внешний пропуск.
class FlagGuard {
    bool& flag;
    bool saved;
    const bool* returned;
public:
    explicit FlagGuard(bool& value, const bool* hasReturned = nullptr)
        : flag(value), saved(value), returned(hasReturned) {}
    ~FlagGuard() { flag = saved && (returned == nullptr || !*returned); }
};

// При фиксированном FlInt условия и return не могут остановить рекурсию.
// Сравниваем позиции тел, чтобы распознавать метод и у разных копий объекта.
class ManualCallGuard {
    std::vector<std::size_t>* active;
public:
    ManualCallGuard(std::vector<std::size_t>* methods, const Node* method)
        : active(method == nullptr ? nullptr : methods) {
        if (active == nullptr) return;
        const std::size_t position = method->bodyPosition.uk;
        if (std::find(active->begin(), active->end(), position) != active->end()) {
            throw std::runtime_error("ручной режим FlInt = true: рекурсивный вызов метода '" +
                method->id + "'. При фиксированном флаге условия не останавливают рекурсию; "
                "для выполнения программы используйте --mode auto");
        }
        active->push_back(position);
    }
    ~ManualCallGuard() {
        if (active != nullptr) active->pop_back();
    }
};
}

bool isTypeStart(const int token) {
    return token == TInt || token == TBool || token == TDouble || token == TIdent;
}

std::string TDiagram::operationText(int operation) {
    switch (operation) {
        case TPlus: return "+";
        case TMinus: return "-";
        case TMult: return "*";
        case TDiv: return "/";
        case TMod: return "%";
        case TNot: return "!";
        case TAnd: return "&&";
        case TOr: return "||";
        case TEq: return "==";
        case TNeq: return "!=";
        case TLt: return "<";
        case TLe: return "<=";
        case TGt: return ">";
        case TGe: return ">=";
        default: throw std::logic_error("Неизвестная операция выражения");
    }
}

TData TDiagram::grammarResult(TData value, const std::string& grammar) {
    if (compiling() && value.syntax)
        value.syntax = SemanticTree::makeSyntax(SyntaxKind::Grammar, grammar, value.type, {value.syntax});
    return value;
}

TData TDiagram::binaryResult(TData left, TData right, int operation) {
    if (compiling()) {
        TData result;
        result.type = semanticTree.binaryType(operation, left.type, right.type);
        if (left.syntax && right.syntax) {
            const Syntax sign = SemanticTree::makeSyntax(SyntaxKind::Token, operationText(operation));
            result.syntax = SemanticTree::makeSyntax(SyntaxKind::Grammar, "binary", result.type,
                                                     {left.syntax, sign, right.syntax});
        }
        return result;
    }
    if (left.type.kind == DataType::Unknown || right.type.kind == DataType::Unknown ||
        semanticTree.getDataBinary(&left, &right, operation) == nullptr) return {};
    return left;
}

std::string TDiagram::declarationOwner() const {
    if (currentFunction != nullptr) return currentFunction->codeName;
    for (Node* node = semanticTree.GetCurrentTree(); node != nullptr; node = node->up) {
        if (node->up != nullptr && node->up->right == node)
            return node->up->objectType == ObjectType::ClassType ? node->up->codeName : "";
    }
    return {};
}

void TDiagram::declareSyntax(Node* node) {
    if (node) semanticTree.appendSyntax(SemanticTree::makeSyntax(SyntaxKind::Declaration,
                                                               node->codeName, node->data.type));
}


[[noreturn]] void fail(TScaner* sc, const char* expected,
                       const int actual, const char* lexeme) {
    std::ostringstream message;
    message << "синтаксическая ошибка (строка " << sc->getTokenLine()
            << ", столбец " << sc->getTokenColumn() << "): ожидалось "
            << expected << ", получено " << tokenTypeName(actual)
            << " [" << lexeme << ']';
    throw std::runtime_error(message.str());
}


[[noreturn]] void unexpected(TScaner* sc, const char* expected) {
    LEX lexeme{};
    const int actual = sc->Scaner(lexeme);
    if (actual == TErr) {
        throw std::runtime_error("синтаксический разбор остановлен из-за лексической ошибки");
    }
    fail(sc, expected, actual, lexeme);
}

// Заглядывает на offset лексем вперёд, не меняя положение сканера.
int TDiagram::lookForward(const int offset) {

    const TScaner::Position saved = sc->getPosition();
    LEX lexeme{};
    int token = TEnd;
    for (int i = 0; i <= offset; ++i) {
        token = sc->Scaner(lexeme);
        if (token == TEnd || token == TErr) {
            break;
        }
    }
    sc->setPosition(saved);
    if (token == TErr) {
        throw std::runtime_error("синтаксический разбор остановлен из-за лексической ошибки");
    }
    return token;
}


void TDiagram::expect(const int expectedType) {
    consume(expectedType);
}


std::string TDiagram::consume(const int expectedType) {
    LEX lexeme{};
    const int actual = sc->Scaner(lexeme);
    if (actual == TErr) {
        throw std::runtime_error("синтаксический разбор остановлен из-за лексической ошибки");
    }
    if (actual != expectedType) {
        fail(sc, tokenTypeName(expectedType), actual, lexeme);
    }
    return lexeme;
}


void TDiagram::S_progr() {
    if (compiling()) semanticTree.beginSyntax(SyntaxKind::Program, "program");
    externalDescriptions();

    if (lookForward() == TInt && lookForward(1) == TMain)
    {
        mainProgram();
    } else {
        unexpected(sc, "обязательная главная программа int main()");
    }
    expect(TEnd);
    if (compiling()) {
        semanticTree.endSyntax();
        if (sc->getSemanticErrorCount() == 0) {
            semanticTree.reduceSyntaxTree();
            semanticTree.generateCode();
        }
    }
}


void TDiagram::externalDescriptions() {
    while (true) {
        const int first = lookForward();
        if (first == TEnd || (first == TInt && lookForward(1) == TMain)) {
            return;
        }
        externalDescription();
    }
}


void TDiagram::externalDescription() {
    if (lookForward() == TClass) {
        classDescription();
    } else if (isTypeStart(lookForward())) {
        dataDescription();
    } else {
        unexpected(sc, "описание класса, данных или int main()");
    }
}


void TDiagram::mainProgram() {
    FlagGuard flagGuard(FlInt);
    expect(TInt);
    expect(TMain);
    expect(TLParen);
    expect(TRParen);

    Node* mainNode = semanticTree.declareFunction("main", {DataType::Int});
    if (compiling()) {
        semanticTree.nameSymbol(mainNode);
        semanticTree.beginSyntax(SyntaxKind::Function, "main", {DataType::Int});
    }
    semanticTree.enterScope(mainNode);
    currentFunction = mainNode;
    currentFunctionHasReturn = false;
    block(mainNode);
    if (compiling()) semanticTree.endSyntax();
    // return отключает остаток тела, но не проверку результата и выход из области.
    if (mainNode != nullptr) FlInt = true;
    semanticTree.checkFunctionEnd(mainNode, currentFunctionHasReturn);
    if (mainNode != nullptr && !currentFunctionHasReturn) {
        mainNode->data.value.DataAsInt = 0;
        mainNode->initialized = true;
    }
    currentFunction = nullptr;
    if (mainNode != nullptr) semanticTree.SetCurrentTree(mainNode);
}

// После class ident { многократно разбирает членов до закрывающей }.
// Конец файла внутри класса -- ошибка; после } обязательна точка с запятой.
void TDiagram::classDescription() {
    expect(TClass);
    const std::string className = consume(TIdent);
    Node* classNode = semanticTree.declareClass(className);
    if (compiling()) {
        semanticTree.nameSymbol(classNode);
        semanticTree.beginSyntax(SyntaxKind::Class, className);
    }
    semanticTree.enterScope(classNode);
    expect(TLBrace);

    const TScaner::Position bodyStart = sc->getPosition();
    if (FlInt) {
        predeclareClassMembers();
        classNode->complete = true;
        sc->setPosition(bodyStart);
    }

    // Порядок объявлений связывает каждое тело с его узлом даже при повторе имени.
    Node* member = classNode == nullptr ? nullptr : classNode->right->left;
    while (lookForward() != TRBrace) {
        if (lookForward() == TEnd) unexpected(sc, "член класса или }");
        member = classMember(member);
    }
    expect(TRBrace);
    expect(TSemicolon);
    if (compiling()) semanticTree.endSyntax();
    if (classNode != nullptr) semanticTree.SetCurrentTree(classNode);
}


void TDiagram::predeclareClassMembers() {
    while (lookForward() != TRBrace) {
        if (lookForward() == TEnd) unexpected(sc, "член класса или }");

        const ValueType memberType = type();
        std::string memberName = consume(TIdent);
        if (lookForward() == TLParen) {
            Node* method = semanticTree.declareFunction(memberName, memberType);
            if (compiling()) semanticTree.nameSymbol(method, declarationOwner());
            expect(TLParen);
            expect(TRParen);
            method->bodyPosition = sc->getPosition();
            // Узел границы области класса находится на пути вверх от метода.
            Node* owner = method->up;
            while (owner != nullptr && owner->objectType != ObjectType::ClassType) owner = owner->up;
            method->methodOwner = owner;
            skipClassMethodBody();
            continue;
        }

        while (true) {
            Node* field = semanticTree.declareVariable(memberName, memberType);
            if (compiling()) semanticTree.nameSymbol(field, declarationOwner());
            if (lookForward() == TAssign) {
                expect(TAssign);
                skipFieldInitializer();
            }
            if (lookForward() != TComma) break;
            expect(TComma);
            memberName = consume(TIdent);
        }
        expect(TSemicolon);
    }
}


void TDiagram::skipClassMethodBody() {
    expect(TLBrace);
    int depth = 1;
    while (depth != 0) {
        LEX lexeme{};
        const int token = sc->Scaner(lexeme);
        if (token == TEnd || token == TErr) {
            fail(sc, "закрывающая } тела метода", token, lexeme);
        }
        if (token == TLBrace) ++depth;
        if (token == TRBrace) --depth;
    }
}


void TDiagram::skipFieldInitializer() {
    int parentheses = 0;
    while (true) {
        const int token = lookForward();
        if (parentheses == 0 && (token == TComma || token == TSemicolon)) return;
        if (token == TEnd || token == TRBrace) {
            unexpected(sc, "продолжение выражения, ',' или ';'");
        }
        LEX lexeme{};
        const int consumed = sc->Scaner(lexeme);
        if (consumed == TLParen) ++parentheses;
        if (consumed == TRParen) --parentheses;
        if (parentheses < 0) fail(sc, "выражение без лишней )", consumed, lexeme);
    }
}

// После заголовка проверяем тело метода или инициализаторы полей.
Node* TDiagram::classMember(Node* member) {
    type(false);
    expect(TIdent);

    if (lookForward() == TLParen) {
        expect(TLParen);
        expect(TRParen);
        FlagGuard flagGuard(FlInt);
        if (mode == InterpretationMode::Automatic) FlInt = false;
        ManualCallGuard manualCall(mode == InterpretationMode::Manual && FlInt
                                       ? &activeManualMethods : nullptr, member);
        Node* savedFunction = currentFunction;
        const bool savedReturn = currentFunctionHasReturn;
        currentFunction = member;
        currentFunctionHasReturn = false;
        if (compiling()) semanticTree.beginSyntax(SyntaxKind::Function, member->codeName, member->data.type);
        semanticTree.enterScope(member);
        block(member);
        semanticTree.checkFunctionEnd(member, currentFunctionHasReturn);
        if (compiling()) semanticTree.endSyntax();
        currentFunction = savedFunction;
        currentFunctionHasReturn = savedReturn;
        if (member != nullptr) semanticTree.SetCurrentTree(member);
        return member == nullptr ? nullptr : member->left;
    }

    while (true) {
        if (member != nullptr) semanticTree.SetCurrentTree(member);
        if (compiling()) declareSyntax(member);
        if (lookForward() == TAssign) {
            expect(TAssign);
            TData res = expression();
            assignValue(member, res);
        }
        member = member == nullptr ? nullptr : member->left;
        if (lookForward() != TComma) break;
        expect(TComma);
        expect(TIdent);
    }
    expect(TSemicolon);
    return member;
}


ValueType TDiagram::type(const bool resolveNamedType) {
    const int token = lookForward();
    switch (token) {
        case TInt: expect(TInt); return {DataType::Int};
        case TBool: expect(TBool); return {DataType::Bool};
        case TDouble: expect(TDouble); return {DataType::Double};
        case TIdent: {
            const std::string name = consume(TIdent);
            return resolveNamedType ? semanticTree.namedType(name) : ValueType{};
        }
        default: unexpected(sc, "тип int, bool, double или имя класса");
    }
}

// Описание данных: тип, хотя бы один объявитель, затем ноль или более
// объявителей через запятую и обязательная ';'.
void TDiagram::dataDescription() {
    const ValueType declaredType = type();
    declarator(declaredType);
    while (lookForward() == TComma) {
        expect(TComma);
        declarator(declaredType);
    }
    expect(TSemicolon);
}

// Один объявитель: имя переменной и необязательная инициализация '= выражение'.
void TDiagram::declarator(const ValueType declaredType) {
    const std::string name = consume(TIdent);
    Node* variable = semanticTree.declareVariable(name, declaredType);
    if (compiling()) {
        semanticTree.nameSymbol(variable, declarationOwner());
        declareSyntax(variable);
    }
    if (lookForward() == TAssign) {
        expect(TAssign);
        TData result = expression();
        assignValue(variable, result);

    }
}


void TDiagram::assignValue(Node* variable, const TData& result, const bool checkType,
                           const std::string& target) {
    if (!FlInt) return;
    const ValueType targetType = semanticTree.variableType(variable);
    if (targetType.kind == DataType::Unknown || result.type.kind == DataType::Unknown) return;
    if (checkType) semanticTree.checkAssignment(targetType, result.type);
    if (compiling()) {
        const Syntax name = SemanticTree::makeSyntax(SyntaxKind::Name,
            target.empty() ? variable->codeName : target, targetType);
        semanticTree.appendSyntax(SemanticTree::makeSyntax(SyntaxKind::Assignment, "=",
                                                          targetType, {name, result.syntax}));
        return;
    }
    switch (variable->data.type.kind) {
            case DataType::Int: {
                if (result.type.kind == DataType::Int) {
                    variable->data.value.DataAsInt = result.value.DataAsInt;
                }
                else if (result.type.kind == DataType::Double) {
                    variable->data.value.DataAsInt = static_cast<int>( result.value.DataAsDouble);
                }
                else if (result.type.kind == DataType::Bool) {
                    variable->data.value.DataAsInt = static_cast<int>( result.value.DataAsBool);
                } else {
                    return;
                }
                break;
            }
            case DataType::Double: {
                if (result.type.kind == DataType::Int) {
                    variable->data.value.DataAsDouble = static_cast<double>( result.value.DataAsInt);
                }
                else if (result.type.kind == DataType::Double) {
                    variable->data.value.DataAsDouble =  result.value.DataAsDouble;
                }
                else if (result.type.kind == DataType::Bool) {
                    variable->data.value.DataAsDouble = static_cast<double>( result.value.DataAsBool);
                } else {
                    return;
                }
                break;
            }

            case DataType::Bool: {
                if (result.type.kind == DataType::Int) {
                    variable->data.value.DataAsBool =  result.value.DataAsInt != 0;
                }
                else if (result.type.kind == DataType::Double) {
                    variable->data.value.DataAsBool =  result.value.DataAsDouble != 0.0;
                }
                else if (result.type.kind == DataType::Bool) {
                    variable->data.value.DataAsBool =  result.value.DataAsBool;
                } else {
                    return;
                }
                break;
            }
            default: {
                return;
            }
        }

        variable->initialized = true;
}

void TDiagram::block(Node * member) {
    expect(TLBrace);
    if (compiling()) semanticTree.beginSyntax(SyntaxKind::Block, "block");
    while (lookForward() != TRBrace) {
        if (lookForward() == TEnd) {
            unexpected(sc, "описание, оператор или }");
        }
        blockElement();
    }
    expect(TRBrace);
    if (compiling()) semanticTree.endSyntax();
    semanticTree.leaveScope(member);
}


void TDiagram::blockElement() {
    const int first = lookForward();
    if (first == TInt || first == TBool || first == TDouble ||
        (first == TIdent && lookForward(1) == TIdent)) {
        dataDescription();
    } else {
        statement();
    }
}


void TDiagram::statement() {
    switch (lookForward()) {
        case TSemicolon: expect(TSemicolon); break; // пустой оператор
        case TLBrace: block(semanticTree.enterBlock()); break;
        case TIf: ifStatement(); break;
        case TFor: forStatement(); break;
        case TReturn: returnStatement(); break;
        case TIdent: identifierStatement(); break;
        default: unexpected(sc, "оператор ;, блок, if, for, return или ident");
    }
}

// присваивание
void TDiagram::assignment() {
    Node* variable = identifierPath();
    const std::string target = identifierName;
    expect(TAssign);
    TData result = expression();
    assignValue(variable, result, true, target);
}


bool TDiagram::asBool(const TData& value) {
    switch (value.type.kind) {
        case DataType::Int: return value.value.DataAsInt != 0;
        case DataType::Bool: return value.value.DataAsBool;
        case DataType::Double: return value.value.DataAsDouble != 0.0;
        default: return false;
    }
}

void TDiagram::ifStatement() {
    const bool localFlInt = FlInt;
    FlagGuard flagGuard(FlInt, mode == InterpretationMode::Automatic ? &currentFunctionHasReturn : nullptr);
    expect(TIf);
    if (compiling()) semanticTree.beginSyntax(SyntaxKind::If, "if");
    expect(TLParen);
    const TData condition = expression();
    semanticTree.checkCondition(condition.type);
    expect(TRParen);
    if (compiling()) {
        semanticTree.appendSyntax(condition.syntax);
        semanticTree.beginSyntax(SyntaxKind::Block, "then");
    }
    const bool selected = !compiling() && asBool(condition);
    if (mode == InterpretationMode::Automatic) FlInt = localFlInt && selected;
    statement();
    if (compiling()) semanticTree.endSyntax();
    if (lookForward() == TElse) {
        expect(TElse);
        if (compiling()) semanticTree.beginSyntax(SyntaxKind::Block, "else");
        if (mode == InterpretationMode::Automatic)
            FlInt = localFlInt && !selected && !currentFunctionHasReturn;
        statement();
        if (compiling()) semanticTree.endSyntax();
    }
    if (compiling()) semanticTree.endSyntax();
}

void TDiagram::forStatement() {
    const bool localFlInt = FlInt;
    FlagGuard flagGuard(FlInt, mode == InterpretationMode::Automatic ? &currentFunctionHasReturn : nullptr);
    expect(TFor); // 'for'
    expect(TLParen);  // '('
    if (compiling()) {
        semanticTree.beginSyntax(SyntaxKind::For, "for");
        semanticTree.beginSyntax(SyntaxKind::Block, "init");
    }
    if (lookForward() != TSemicolon) {  // not ';'
        assignment();
    }
    expect(TSemicolon);
    if (compiling()) semanticTree.endSyntax();
    const TScaner::Position conditionStart = sc->getPosition();
    bool selected = true;
    if (lookForward() != TSemicolon) {
        const TData condition = expression();
        semanticTree.checkCondition(condition.type);
        selected = !compiling() && asBool(condition);
        if (compiling()) semanticTree.appendSyntax(condition.syntax);
    } else if (compiling()) {
        semanticTree.appendSyntax(SemanticTree::makeSyntax(SyntaxKind::Constant, "true", {DataType::Bool}));
    }
    expect(TSemicolon);
    const TScaner::Position stepStart = sc->getPosition();
    if (compiling()) semanticTree.beginSyntax(SyntaxKind::Block, "step");
    // В auto шаг выполняется после тела, поэтому сначала проверяем только синтаксис.
    if (mode == InterpretationMode::Automatic) FlInt = false;
    if (lookForward() != TRParen) {
        assignment();
    }
    expect(TRParen);
    if (compiling()) {
        semanticTree.endSyntax();
        semanticTree.beginSyntax(SyntaxKind::Block, "body");
        statement();
        semanticTree.endSyntax();
        semanticTree.endSyntax();
        return;
    }
    // Ручной режим: один проход заголовка и тела, без изменения FlInt и повтора.
    if (mode == InterpretationMode::Manual) {
        statement();
        return;
    }
    const TScaner::Position bodyStart = sc->getPosition();
    Node* loopContext = semanticTree.GetCurrentTree();
    TScaner::Position bodyEnd = bodyStart;
    const int errorsBefore = sc->getSemanticErrorCount();
    while (true) {
        FlInt = localFlInt && selected && !currentFunctionHasReturn;
        const bool executeBody = FlInt;
        sc->setPosition(bodyStart);
        statement();
        bodyEnd = sc->getPosition();
        if (executeBody) semanticTree.discardAfter(loopContext);
        if (!executeBody || currentFunctionHasReturn || sc->getSemanticErrorCount() != errorsBefore) break;

        FlInt = localFlInt;
        sc->setPosition(stepStart);
        if (lookForward() != TRParen) assignment();
        expect(TRParen);
        sc->setPosition(conditionStart);
        selected = true;
        if (lookForward() != TSemicolon) {
            const TData condition = expression();
            semanticTree.checkCondition(condition.type);
            selected = !compiling() && asBool(condition);
        }
        expect(TSemicolon);
        if (!selected || sc->getSemanticErrorCount() != errorsBefore) break;
    }
    sc->setPosition(bodyEnd);
}

// После return обязательно идёт выражение, затем ';'.
void TDiagram::returnStatement() {
    expect(TReturn);
    const TData result = expression();
    if (compiling()) {
        semanticTree.checkReturn(currentFunction, result.type);
        semanticTree.appendSyntax(SemanticTree::makeSyntax(SyntaxKind::Return, "return",
            currentFunction == nullptr ? ValueType{} : currentFunction->data.type, {result.syntax}));
        currentFunctionHasReturn = true;
        expect(TSemicolon);
        return;
    }
    if (FlInt) {
        semanticTree.checkReturn(currentFunction, result.type);
        if (currentFunction != nullptr) {
            Node returned;
            returned.objectType = ObjectType::Variable;
            returned.data.type = currentFunction->data.type;
            assignValue(&returned, result, false);
            if (returned.initialized) {
                currentFunction->data = returned.data;
                currentFunction->initialized = true;
            }
        }
        currentFunctionHasReturn = true;
        if (mode == InterpretationMode::Automatic) FlInt = false;
    }
    expect(TSemicolon);
}


// car.speed = 60;
// обрабатываем car.speed
ValueType TDiagram::leftValue() {
    return semanticTree.variableType(identifierPath());
}

// car.getSpeed()
// car.engine.getPower()
void TDiagram::methodCall() {
    Node* method = identifierPath();
    expect(TLParen);
    expect(TRParen);
    callMethod(method);
}

// x = 5;
// car.speed = 100;
// car.getSpeed();
// car.engine.getPower();
void TDiagram::identifierStatement() {
    Node* node = identifierPath();
    const std::string target = identifierName;
    if (lookForward() == TAssign) {
        expect(TAssign);
        TData result = expression();
        assignValue(node, result, true, target);
        expect(TSemicolon);
    } else if (lookForward() == TLParen) {
        expect(TLParen);
        expect(TRParen);
        const TData result = callMethod(node);
        if (compiling()) semanticTree.appendSyntax(result.syntax);
        expect(TSemicolon);
    } else {
        unexpected(sc, "= или () после имени");
    }
}

Node* TDiagram::identifierPath() {
    const std::string name = consume(TIdent);
    Node* node = semanticTree.requireName(name);
    if (compiling()) {
        identifierReceiver.clear();
        identifierName = node == nullptr ? name : node->codeName;
        // Первое имя может быть неявным членом текущего объекта.
        if (node != nullptr) {
            Node* owner = node->up;
            while (owner != nullptr && !(owner->up != nullptr && owner->up->right == owner))
                owner = owner->up;
            if (owner != nullptr) owner = owner->up;
            if (owner != nullptr && owner->objectType == ObjectType::ClassType) {
                identifierName = "this." + name;
                identifierReceiver = "this";
            }
        }
    }
    while (lookForward() == TDot) {
        expect(TDot);
        const std::string member = consume(TIdent);
        if (compiling()) {
            identifierReceiver = identifierName;
            identifierName += "." + member;
        }
        node = semanticTree.requireMember(node, member);
    }
    return node;
}

TData TDiagram::callMethod(Node* method) {
    if (!FlInt) return {};
    const ValueType resultType = semanticTree.callType(method);
    if (resultType.kind == DataType::Unknown) return {};
    if (compiling()) {
        TData result;
        result.type = resultType;
        result.syntax = SemanticTree::makeSyntax(SyntaxKind::Call, method->codeName, resultType);
        result.syntax->receiver = identifierReceiver;
        return result;
    }
    if (method->methodOwner == nullptr) {
        sc->semanticError("не найден контекст метода '" + method->id + "'");
        return {};
    }
    ManualCallGuard manualCall(mode == InterpretationMode::Manual ? &activeManualMethods : nullptr, method);

    const TScaner::Position callerPosition = sc->getPosition();
    Node* callerContext = semanticTree.GetCurrentTree();
    Node* callerFunction = currentFunction;
    const bool callerReturned = currentFunctionHasReturn;
    const bool callerFlInt = FlInt;
    Node frame;
    frame.id = method->id;
    frame.objectType = ObjectType::Function;
    frame.visible = false;
    frame.data.type = resultType;
    frame.up = method->methodOwner->right;

    const auto restoreContext = [&]() {
        semanticTree.clearScope(&frame);
        semanticTree.SetCurrentTree(callerContext);
        sc->setPosition(callerPosition);
        currentFunction = callerFunction;
        currentFunctionHasReturn = callerReturned;
        FlInt = callerFlInt;
    };
    try {
        sc->setPosition(method->bodyPosition);
        semanticTree.enterScope(&frame);
        currentFunction = &frame;
        currentFunctionHasReturn = false;
        block(&frame);
        FlInt = callerFlInt;
        semanticTree.checkFunctionEnd(&frame, currentFunctionHasReturn);
        const TData result = frame.initialized ? frame.data : TData{};
        restoreContext();
        return result;
    } catch (...) {
        restoreContext();
        throw;
    }
}

// Вход в иерархию приоритетов. Самый внешний уровень -- логическое ИЛИ.
TData TDiagram::expression() {
    return grammarResult(logicalOr(), "expression");
}

// Сначала разбирает левое логическое И, затем повторяет пары «|| И».
// Цикл заменяет левую рекурсию исходной КС-грамматики.
TData TDiagram::logicalOr() {
    TData result = logicalAnd();
    while (lookForward() == TOr) {
        const int operation = lookForward();
        expect(operation);
        const bool savedFlInt = FlInt;
        const bool shortCircuit = mode == InterpretationMode::Automatic && FlInt && asBool(result);
        if (shortCircuit) FlInt = false;
        TData right = logicalAnd();
        FlInt = savedFlInt;
        if (shortCircuit) {
            result.type = {DataType::Bool};
            result.value.DataAsBool = true;
            continue;
        }
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "logicalOr");
}

// Аналогично соединяет выражения равенства оператором &&.
TData TDiagram::logicalAnd() {
    TData result = equality();
    while (lookForward() == TAnd) {
        const int operation = lookForward();
        expect(operation);
        const bool savedFlInt = FlInt;
        const bool scalar = result.type.kind == DataType::Int || result.type.kind == DataType::Double ||
                            result.type.kind == DataType::Bool;
        const bool shortCircuit = mode == InterpretationMode::Automatic && FlInt && scalar && !asBool(result);
        if (shortCircuit) FlInt = false;
        TData right = equality();
        FlInt = savedFlInt;
        if (shortCircuit) {
            result.type = {DataType::Bool};
            result.value.DataAsBool = false;
            continue;
        }
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "logicalAnd");
}

// Разбирает последовательность сравнений на равенство == и !=.
// Операнды передаются уровню relation(), у которого приоритет выше.
TData TDiagram::equality() {
    TData result = relation();
    while (lookForward() == TEq || lookForward() == TNeq) {
        const int operation = lookForward();
        expect(operation);
        TData right = relation();
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "equality");
}

// Повторяет операторы <, <=, >, >= между арифметическими суммами.
TData TDiagram::relation() {
    TData result = addition();
    while (lookForward() == TLt || lookForward() == TLe ||
           lookForward() == TGt || lookForward() == TGe) {
        const int operation = lookForward();
        expect(operation);
        TData right = addition();
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "relation");
}

// Разбирает + и - после каждого произведения, соблюдая приоритет умножения.
TData TDiagram::addition() {
    TData result = multiplication();
    while (lookForward() == TPlus || lookForward() == TMinus) {
        const int operation = lookForward();
        expect(operation);
        TData right = multiplication();
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "addition");
}

// Разбирает *, /, % между унарными выражениями.
TData TDiagram::multiplication() {
    TData result = unary();
    while (lookForward() == TMult || lookForward() == TDiv ||
           lookForward() == TMod) {
        const int operation = lookForward();
        expect(operation); // продвигаем сканер дальше
        TData right = unary();
        result = binaryResult(result, right, operation);
    }
    return grammarResult(result, "multiplication");
}

// Поглощает все префиксы !, +, - перед первичным выражением.
// Например, в !-x цикл прочитает ! и -, а primary() -- x.
TData TDiagram::unary() {
    if (lookForward() == TNot || lookForward() == TPlus ||
        lookForward() == TMinus) {
        const int operation = lookForward();
        expect(operation);
        TData operand = unary();
        if (compiling()) {
            TData result;
            result.type = semanticTree.unaryType(operation, operand.type);
            if (operand.syntax)
                result.syntax = SemanticTree::makeSyntax(SyntaxKind::Grammar, "unary", result.type,
                    {SemanticTree::makeSyntax(SyntaxKind::Token, operationText(operation)), operand.syntax});
            return result;
        }
        if (operand.type.kind == DataType::Unknown ||
            semanticTree.getDataUnary(&operand, operation) == nullptr) {
            return {};
        }
        return operand;
    }
    return grammarResult(primary(), "unary");
}

// Развилка для константы, выражения в скобках и операнда-идентификатора.
// Скобки вызывают expression() рекурсивно и завершаются обязательной ')'.
TData TDiagram::primary() {
    TData result{};

    const int first = lookForward();
    if (first == TConsInt) {
        const std::string literal = consume(TConsInt);
        if (!FlInt) return {};
        result.type.kind = DataType::Int;
        if (compiling()) result.syntax = SemanticTree::makeSyntax(SyntaxKind::Constant, literal, result.type);
        else result.value.DataAsInt = std::stoi(literal);
        return result;
    } else if (first == TConsDouble) {
        const std::string literal = consume(TConsDouble);
        if (!FlInt) return {};
        result.type.kind = DataType::Double;
        if (compiling()) result.syntax = SemanticTree::makeSyntax(SyntaxKind::Constant, literal, result.type);
        else result.value.DataAsDouble = std::stod(literal);
        return result;
    } else if (first == TConsBool) {
        const std::string literal = consume(TConsBool);
        if (!FlInt) return {};
        result.type.kind = DataType::Bool;
        if (compiling()) result.syntax = SemanticTree::makeSyntax(SyntaxKind::Constant, literal, result.type);
        else result.value.DataAsBool = literal == "true";
        return result;
    } else if (first == TLParen) {
        expect(TLParen);
        result = expression();
        expect(TRParen);
        if (compiling() && result.syntax)
            result.syntax = SemanticTree::makeSyntax(SyntaxKind::Grammar, "parentheses", result.type,
                {SemanticTree::makeSyntax(SyntaxKind::Token, "("), result.syntax,
                 SemanticTree::makeSyntax(SyntaxKind::Token, ")")});
        return result;
    } else if (first == TIdent) {
        return operand();
    } else {
        unexpected(sc, "числовая/логическая константа, ident или (выражение)");
    }
}

TData TDiagram::operand() {
    Node* node = identifierPath();

    if (lookForward() == TLParen) {
        expect(TLParen);
        expect(TRParen);

        return callMethod(node);
    }

    if (node == nullptr ||
        semanticTree.variableType(node).kind == DataType::Unknown) {
        return {};
        }

    if (compiling()) {
        TData result;
        result.type = node->data.type;
        result.syntax = SemanticTree::makeSyntax(SyntaxKind::Name, identifierName, result.type);
        return result;
    }

    if (!node->initialized) {
        sc->semanticError("переменная '" + node->id + "' не инициализирована");
        return {};
    }

    return node->data;
}


void TDiagram::printSemanticTree(std::ostream& out) const {
    if (compiling()) semanticTree.printReducedTree(out);
    else semanticTree.printTree(out);
}

void TDiagram::printIntermediateCode(std::ostream& out) const {
    semanticTree.printCode(out);
}
