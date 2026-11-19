#include "TDiagram.h"

#include <iostream>
#include <queue>
#include <sstream>
#include <stdexcept>

bool isTypeStart(const int token) {
    return token == TInt || token == TBool || token == TDouble || token == TIdent;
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
    externalDescriptions();

    if (lookForward() == TInt && lookForward(1) == TMain)
    {
        mainProgram();
    } else {
        unexpected(sc, "обязательная главная программа int main()");
    }
    expect(TEnd);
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
    expect(TInt);
    expect(TMain);
    expect(TLParen);
    expect(TRParen);

    Node* mainNode = semanticTree.declareFunction("main", {DataType::Int});
    semanticTree.enterScope(mainNode);
    currentFunction = mainNode;
    currentFunctionHasReturn = false;
    block(mainNode);
    semanticTree.checkFunctionEnd(mainNode, currentFunctionHasReturn);
    currentFunction = nullptr;
    semanticTree.SetCurrentTree(mainNode);
}

// После class ident { многократно разбирает членов до закрывающей }.
// Конец файла внутри класса -- ошибка; после } обязательна точка с запятой.
void TDiagram::classDescription() {
    expect(TClass);
    const std::string className = consume(TIdent);
    Node* classNode = semanticTree.declareClass(className);
    semanticTree.enterScope(classNode);
    expect(TLBrace);

    const TScaner::Position bodyStart = sc->getPosition();
    predeclareClassMembers();
    classNode->complete = true;
    sc->setPosition(bodyStart);

    // Порядок объявлений связывает каждое тело с его узлом даже при повторе имени.
    Node* member = classNode->right->left;
    while (member != nullptr) {
        member = classMember(member);
    }
    expect(TRBrace);
    expect(TSemicolon);
    semanticTree.SetCurrentTree(classNode);
}


void TDiagram::predeclareClassMembers() {
    while (lookForward() != TRBrace) {
        if (lookForward() == TEnd) unexpected(sc, "член класса или }");

        const ValueType memberType = type();
        std::string memberName = consume(TIdent);
        if (lookForward() == TLParen) {
            semanticTree.declareFunction(memberName, memberType);
            expect(TLParen);
            expect(TRParen);
            skipClassMethodBody();
            continue;
        }

        while (true) {
            semanticTree.declareVariable(memberName, memberType);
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
        semanticTree.enterScope(member);
        currentFunction = member;
        currentFunctionHasReturn = false;
        block(member);
        semanticTree.checkFunctionEnd(member, currentFunctionHasReturn);
        currentFunction = nullptr;
        semanticTree.SetCurrentTree(member);
        return member->left;
    }

    while (true) {
        semanticTree.SetCurrentTree(member);
        if (lookForward() == TAssign) {
            expect(TAssign);
            TData res = expression();
            assignValue(member, res);
        }
        member = member->left;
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
    if (lookForward() == TAssign) {
        expect(TAssign);
        TData result = expression();
        assignValue(variable, result);

    }
}


void TDiagram::assignValue(Node* variable, const TData& result) {
    const ValueType targetType = semanticTree.variableType(variable);
    if (targetType.kind == DataType::Unknown || result.type.kind == DataType::Unknown) return;
    semanticTree.checkAssignment(targetType, result.type);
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

int treeMemoryConsumption(Node * root) {
    int totalBytes = 0;
    std::queue<std::pair<const Node*, bool>> pending;
    pending.emplace(root, false);

    while (!pending.empty()) {
        const auto [node, inClassDefinition] = pending.front();
        pending.pop();

        if (!inClassDefinition && node->objectType == ObjectType::Variable) {
            switch (node->data.type.kind) {
                case DataType::Int: {
                    totalBytes += sizeof(int);
                    break;
                }
                case DataType::Bool: {
                    totalBytes += sizeof(bool);
                    break;
                }
                case DataType::Double: {
                    totalBytes += sizeof(double);
                    break;
                }
                default:
                    break;
            }
        }


        if (node->left != nullptr) {
            pending.emplace(node->left, inClassDefinition);
        }

        if (node->right != nullptr) {
            const bool childInClassDefinition = node->objectType == ObjectType::ClassType
            || (inClassDefinition && node->objectType != ObjectType::Function);
            pending.emplace(node->right,childInClassDefinition);
        }
    }

    return totalBytes;
}

void TDiagram::printSnapshot() {
    Node* root = semanticTree.getRoot();
    semanticTree.printTree(std::cout);
    int bytes = treeMemoryConsumption(root);
    std::cout << "Memory consumption: " << bytes << " bytes" << std::endl;
}

void TDiagram::block(Node * member) {
    expect(TLBrace);
    printSnapshot();
    while (lookForward() != TRBrace) {
        if (lookForward() == TEnd) {
            unexpected(sc, "описание, оператор или }");
        }
        blockElement();
    }
    printSnapshot();
    expect(TRBrace);
    semanticTree.leaveScope(member);
    printSnapshot();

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
        case TFor: forStatement(); break;
        case TReturn: returnStatement(); break;
        case TIdent: identifierStatement(); break;
        default: unexpected(sc, "оператор ;, блок, for, return или ident");
    }
}

// присваивание
void TDiagram::assignment() {
    Node* variable = identifierPath();
    expect(TAssign);
    TData result = expression();
    assignValue(variable, result);
}


void TDiagram::forStatement() {
    expect(TFor); // 'for'
    expect(TLParen);  // '('
    if (lookForward() != TSemicolon) {  // not ';'
        assignment();
    }
    expect(TSemicolon);
    if (lookForward() != TSemicolon) {
        semanticTree.checkCondition(expression().type);
    }
    expect(TSemicolon);
    if (lookForward() != TRParen) {
        assignment();
    }
    expect(TRParen);
    statement();
}

// После return обязательно идёт выражение, затем ';'.
void TDiagram::returnStatement() {
    expect(TReturn);
    semanticTree.checkReturn(currentFunction, expression().type);
    currentFunctionHasReturn = true;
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
    semanticTree.callType(method);
}

// x = 5;
// car.speed = 100;
// car.getSpeed();
// car.engine.getPower();
void TDiagram::identifierStatement() {
    Node* node = identifierPath();
    if (lookForward() == TAssign) {
        expect(TAssign);
        TData result = expression();
        assignValue(node, result);
        expect(TSemicolon);
    } else if (lookForward() == TLParen) {
        semanticTree.callType(node);
        expect(TLParen);
        expect(TRParen);
        expect(TSemicolon);
    } else {
        unexpected(sc, "= или () после имени");
    }
}

Node* TDiagram::identifierPath() {
    Node* node = semanticTree.requireName(consume(TIdent));
    while (lookForward() == TDot) {
        expect(TDot);
        node = semanticTree.requireMember(node, consume(TIdent));
    }
    return node;
}

// Вход в иерархию приоритетов. Самый внешний уровень -- логическое ИЛИ.
TData TDiagram::expression() {
    return logicalOr();
}

// Сначала разбирает левое логическое И, затем повторяет пары «|| И».
// Цикл заменяет левую рекурсию исходной КС-грамматики.
TData TDiagram::logicalOr() {
    TData result = logicalAnd();
    while (lookForward() == TOr) {
        const int operation = lookForward();
        expect(operation);
        TData right = logicalAnd();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Аналогично соединяет выражения равенства оператором &&.
TData TDiagram::logicalAnd() {
    TData result = equality();
    while (lookForward() == TAnd) {
        const int operation = lookForward();
        expect(operation);
        TData right = equality();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Разбирает последовательность сравнений на равенство == и !=.
// Операнды передаются уровню relation(), у которого приоритет выше.
TData TDiagram::equality() {
    TData result = relation();
    while (lookForward() == TEq || lookForward() == TNeq) {
        const int operation = lookForward();
        expect(operation);
        TData right = relation();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Повторяет операторы <, <=, >, >= между арифметическими суммами.
TData TDiagram::relation() {
    TData result = addition();
    while (lookForward() == TLt || lookForward() == TLe ||
           lookForward() == TGt || lookForward() == TGe) {
        const int operation = lookForward();
        expect(operation);
        TData right = addition();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Разбирает + и - после каждого произведения, соблюдая приоритет умножения.
TData TDiagram::addition() {
    TData result = multiplication();
    while (lookForward() == TPlus || lookForward() == TMinus) {
        const int operation = lookForward();
        expect(operation);
        TData right = multiplication();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Разбирает *, /, % между унарными выражениями.
TData TDiagram::multiplication() {
    TData result = unary();
    while (lookForward() == TMult || lookForward() == TDiv ||
           lookForward() == TMod) {
        const int operation = lookForward();
        expect(operation); // продвигаем сканер дальше
        TData right = unary();
        if (result.type.kind == DataType::Unknown ||
            right.type.kind == DataType::Unknown ||
            semanticTree.getDataBinary(&result, &right, operation) == nullptr) {
            result = {};
        }
    }
    return result;
}

// Поглощает все префиксы !, +, - перед первичным выражением.
// Например, в !-x цикл прочитает ! и -, а primary() -- x.
TData TDiagram::unary() {
    if (lookForward() == TNot || lookForward() == TPlus ||
        lookForward() == TMinus) {
        const int operation = lookForward();
        expect(operation);
        TData operand = unary();
        if (operand.type.kind == DataType::Unknown ||
            semanticTree.getDataUnary(&operand, operation) == nullptr) {
            return {};
        }
        return operand;
    }
    return primary();
}

// Развилка для константы, выражения в скобках и операнда-идентификатора.
// Скобки вызывают expression() рекурсивно и завершаются обязательной ')'.
TData TDiagram::primary() {
    TData result{};

    const int first = lookForward();
    if (first == TConsInt) {
        result.type.kind = DataType::Int;
        result.value.DataAsInt = std::stoi(consume(TConsInt));
        return result;
    } else if (first == TConsDouble) {
        result.type.kind = DataType::Double;
        result.value.DataAsDouble = std::stod(consume(TConsDouble));
        return result;
    } else if (first == TConsBool) {
        result.type.kind = DataType::Bool;
        result.value.DataAsBool = consume(TConsBool) == "true";
        return result;
    } else if (first == TLParen) {
        expect(TLParen);
        result = expression();
        expect(TRParen);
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

        if (semanticTree.callType(node).kind != DataType::Unknown) {
            sc->semanticError("вычисление результата вызова метода ещё не реализовано");
        }
        return {};
    }

    if (node == nullptr ||
        semanticTree.variableType(node).kind == DataType::Unknown) {
        return {};
        }

    if (!node->initialized) {
        sc->semanticError("переменная '" + node->id + "' не инициализирована");
        return {};
    }

    return node->data;
}


void TDiagram::printSemanticTree(std::ostream& out) const {
    semanticTree.printTree(out);
}
