#include "SemTreeControl.h"


bool SemTreeControl::checkVariableName(const std::string& id) const {
    if (!FlInt) return false;
    bool border = false;
    for (const Node* node = current; node != nullptr; node = node->up) {
        // Классы объявляются на внешнем уровне и лежат на пути к корню.
        if (node->visible && node->objectType == ObjectType::ClassType && node->id == id) {
            sc->semanticError("имя '" + id + "' уже занято классом и недопустимо для переменной или поля");
            return false;
        }
        if (node->up != nullptr && node->up->right == node) border = true;

        if (!border && node->visible && node->objectType != ObjectType::Empty && node->id == id) {
            sc->semanticError("повторное объявление имени '" + id + "'");
            return false;
        }

    }
    return true;
}

Node* SemTreeControl::declareClass(const std::string& id) {
    if (!FlInt) return nullptr;
    const bool visible = checkVariableName(id);
    Node* node = SetLeft(id, ObjectType::ClassType, {DataType::Class});
    node->visible = visible;
    node->data.type.classType = node;
    return node;
}

Node* SemTreeControl::declareVariable(const std::string& id, ValueType type) {
    if (!FlInt) return nullptr;
    const bool visible = checkVariableName(id);
    if (type.kind == DataType::Class && !type.classType->complete) {
        sc->semanticError("нельзя создать объект незавершённого класса '" + type.classType->id + "'");
        type = {};
    }
    const ObjectType kind = type.kind == DataType::Class
        ? ObjectType::ClassData : ObjectType::Variable;
    Node* node = SetLeft(id, kind, type);
    node->visible = visible;
    if (kind == ObjectType::ClassData) copyMembers(type.classType, node);
    return node;
}

Node* SemTreeControl::declareFunction(const std::string& id, ValueType resultType) {
    if (!FlInt) return nullptr;
    const bool visible = checkVariableName(id);
    Node* node = SetLeft(id, ObjectType::Function, resultType);
    node->visible = visible;
    return node;
}

Node* SemTreeControl::requireName(const std::string& id) const {
    if (!FlInt) return nullptr;
    Node* node = FindUp(id);
    if (node == nullptr) sc->semanticError("имя '" + id + "' не объявлено или недоступно");
    return node;
}

ValueType SemTreeControl::namedType(const std::string& id) const {
    if (!FlInt) return {};
    Node* node = requireName(id);
    if (node == nullptr) return {};
    if (node->objectType != ObjectType::ClassType) {
        sc->semanticError("'" + id + "' не является именем класса");
        return {};
    }
    return node->data.type;
}

Node* SemTreeControl::requireMember(Node* object, const std::string& id) const {
    if (!FlInt) return nullptr;
    if (object == nullptr || object->data.type.kind == DataType::Unknown) return nullptr;
    if (object->objectType != ObjectType::ClassData) {
        sc->semanticError("слева от точки требуется объект класса: '" + object->id + "'");
        return nullptr;
    }
    Node* member = FindRightDown(object, id);
    if (member == nullptr)
        sc->semanticError("в классе '" + object->data.type.classType->id + "' нет члена '" + id + "'");
    return member;
}

ValueType SemTreeControl::variableType(Node* node) const {
    if (!FlInt) return {};
    if (node == nullptr) return {};
    if (node->objectType != ObjectType::Variable && node->objectType != ObjectType::ClassData) {
        sc->semanticError("'" + node->id + "' не является переменной или полем");
        return {};
    }
    return node->data.type;
}

ValueType SemTreeControl::callType(Node* node) const {
    if (!FlInt) return {};
    if (node == nullptr) return {};
    if (node->objectType != ObjectType::Function) {
        sc->semanticError("'" + node->id + "' не является методом");
        return {};
    }
    return node->data.type;
}

bool SemTreeControl::isScalar(ValueType type) {
    return type.kind == DataType::Int || type.kind == DataType::Bool ||
           type.kind == DataType::Double;
}

ValueType SemTreeControl::unaryType(int operation, ValueType operand) const {
    if (!FlInt) return {};
    if (operand.kind == DataType::Unknown) return {};
    if (!isScalar(operand)) {
        sc->semanticError("унарная операция недопустима для класса");
        return {};
    }
    if (operation == TNot) return {DataType::Bool};
    // В C++ унарные + и - преобразуют bool в int.
    return {operand.kind == DataType::Double ? DataType::Double : DataType::Int};
}

ValueType SemTreeControl::binaryType(int operation, ValueType left, ValueType right) const {
    if (!FlInt) return {};
    if (left.kind == DataType::Unknown || right.kind == DataType::Unknown) return {};
    if (!isScalar(left) || !isScalar(right)) {
        sc->semanticError("операция " + std::string(tokenTypeName(operation)) +
                          " недопустима для " + typeName(left) + " и " + typeName(right));
        return {};
    }

    // логика/сравнение -> bool; арифметика -> double при наличии double,
    // иначе -> int (в том числе bool + bool). % допускает только целые типы.
    if (operation == TAnd || operation == TOr || operation == TEq || operation == TNeq ||
        operation == TLt || operation == TLe || operation == TGt || operation == TGe)
        return {DataType::Bool};
    if (operation == TMod && (left.kind == DataType::Double || right.kind == DataType::Double)) {
        sc->semanticError("операция % не допускает double");
        return {};
    }
    if (left.kind == DataType::Double || right.kind == DataType::Double)
        return {DataType::Double};
    return {DataType::Int};
}

TData * SemTreeControl::getDataUnary(TData* t1, int oper) {
    if (!FlInt) return nullptr;
    ValueType resultType = unaryType(oper, t1->type);
    if (resultType.kind == DataType::Unknown) return nullptr;

    int resultInt = 0;
    bool resultBool = true;
    double resultDouble = 0.0;


    switch (t1->type.kind) {
        case DataType::Int : {
            resultInt = t1->value.DataAsInt;
            resultDouble = static_cast<double>(t1->value.DataAsInt);
            resultBool = static_cast<bool>(t1->value.DataAsInt);
            break;
        }
        case DataType::Bool : {
            resultInt = static_cast<int>(t1->value.DataAsBool);
            resultDouble = static_cast<double>(t1->value.DataAsBool);
            resultBool = t1->value.DataAsBool;
            break;
        }
        case DataType::Double: {
            resultDouble = static_cast<double>(t1->value.DataAsDouble);
            resultBool = resultDouble != 0.0;
            break;
        }
        default: return nullptr;
    }

    switch (oper) {
        case TMinus : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = -resultInt;
                    break;
                }
                case DataType::Double: {
                    resultDouble = -resultDouble;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }
        case TNot : {
            switch (resultType.kind) {
                case DataType::Bool: {
                    resultBool = !resultBool;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }
        case TPlus: {
            break;
        }


    }

    switch (resultType.kind) {
        case DataType::Int:
            t1->value.DataAsInt = resultInt;
            break;
        case DataType::Bool:
            t1->value.DataAsBool = resultBool;
            break;
        case DataType::Double:
            t1->value.DataAsDouble = resultDouble;
            break;
        default:
            return nullptr;
    }

    t1->type = resultType;
    return t1;

}

TData * SemTreeControl::getDataBinary(TData* t1, TData* t2, int oper) {
    if (!FlInt) return nullptr;
    ValueType resultType = binaryType(oper, t1->type, t2->type);
    if (resultType.kind == DataType::Unknown) return nullptr;
    int resultInt = 0;
    double resultDouble = 0.0f;
    bool resultBool = true;

    int rightInt = 0;
    double rightDouble= 0.0f;
    bool rightBool = true;

    int leftInt = 0;
    double leftDouble= 0.0f;
    bool leftBool = true;

    // заполняем right

    switch (t1->type.kind) {
        case DataType::Int : {
            leftInt = t1->value.DataAsInt;
            leftDouble = static_cast<double>(t1->value.DataAsInt);
            leftBool = static_cast<bool>(t1->value.DataAsInt);
            break;
        }
        case DataType::Bool : {
            leftInt = static_cast<int>(t1->value.DataAsBool);
            leftDouble = static_cast<double>(t1->value.DataAsBool);
            leftBool = t1->value.DataAsBool;
            break;
        }
        case DataType::Double: {
            leftDouble = static_cast<double>(t1->value.DataAsDouble);
            leftBool = leftDouble != 0.0;
            break;
        }
        default: return nullptr;
    }

    switch (t2->type.kind) {
        case DataType::Int : {
            rightInt = t2->value.DataAsInt;
            rightDouble = static_cast<double>(t2->value.DataAsInt);
            rightBool = static_cast<bool>(t2->value.DataAsInt);
            break;
        }
        case DataType::Bool : {
            rightInt = static_cast<int>(t2->value.DataAsBool);
            rightDouble = static_cast<double>(t2->value.DataAsBool);
            rightBool = t2->value.DataAsBool;
            break;
        }
        case DataType::Double: {
            rightDouble = static_cast<double>(t2->value.DataAsDouble);
            rightBool = rightDouble != 0.0;
            break;
        }
        default: return nullptr;
    }

    if (oper == TDiv || oper == TMod) {
        if ( (resultType.kind == DataType::Double && rightDouble  == 0)
            || (resultType.kind == DataType::Int  && rightInt  == 0)
            || (resultType.kind == DataType::Bool)   ) {
            sc->semanticError("Деление на нуль");
            return nullptr;
        }
    }

    switch (oper) {
        case TPlus : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = leftInt + rightInt;
                    break;
                }
                case DataType::Bool: {
                    resultBool = leftBool + rightBool;
                    break;
                }
                case DataType::Double: {
                    resultDouble = leftDouble + rightDouble;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }
        case TMinus : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = leftInt - rightInt;
                    break;
                }
                case DataType::Bool: {
                    resultBool = leftBool - rightBool;
                    break;
                }
                case DataType::Double: {
                    resultDouble = leftDouble - rightDouble;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }

        case TMult : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = rightInt * leftInt;
                    break;
                }
                case DataType::Bool: {
                    resultBool = rightBool && leftBool;
                    break;
                }
                case DataType::Double: {
                    resultDouble = rightDouble * leftDouble;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }

        case TDiv : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = leftInt / rightInt;
                    break;
                }

                case DataType::Double: {
                    resultDouble = leftDouble / rightDouble;
                    break;
                }
                case DataType::Bool: {
                    resultBool = rightBool == leftBool;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }

        case TMod : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = leftInt % rightInt;
                    break;
                }

                case DataType::Double: {
                    resultDouble = rightInt % leftInt;
                    break;
                }
                case DataType::Bool: {
                    resultBool = rightInt % leftInt;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }

        case TEq : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble == rightDouble;
                } else {
                    resultBool = leftInt == rightInt;
                }
            break;
        }

        case TNeq : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble != rightDouble;
                } else {
                    resultBool = leftInt != rightInt;
                }
            break;
        }

        case TLt : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble < rightDouble;
                } else {
                    resultBool = leftInt < rightInt;
                }
            break;
        }

        case TLe : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble <= rightDouble;
                } else {
                    resultBool = leftInt <= rightInt;
                }
            break;
        }
        case TGt : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble > rightDouble;
                } else {
                    resultBool = leftInt > rightInt;
                }
            break;
        }

        case TGe : {
            if (t1->type.kind == DataType::Double ||
                t2->type.kind == DataType::Double) {
                resultBool = leftDouble >= rightDouble;
                } else {
                    resultBool = leftInt >= rightInt;
                }
            break;
        }
        case TAnd : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = rightInt && leftInt;
                    break;
                }

                case DataType::Double: {
                    resultDouble = rightDouble && leftDouble;
                    break;
                }
                case DataType::Bool: {
                    resultBool = rightBool && leftBool;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }

        case TOr : {
            switch (resultType.kind) {
                case DataType::Int: {
                    resultInt = rightInt || leftInt;
                    break;
                }

                case DataType::Double: {
                    resultDouble = rightDouble || leftDouble;
                    break;
                }
                case DataType::Bool: {
                    resultBool = rightBool || leftBool;
                    break;
                }
                default: {
                    sc->semanticError(std::string("Ошибка операции ") + tokenTypeName(oper));
                }

            }
            break;
        }
    }

    switch (resultType.kind) {
        case DataType::Int:
            t1->value.DataAsInt = resultInt;
            break;
        case DataType::Bool:
            t1->value.DataAsBool = resultBool;
            break;
        case DataType::Double:
            t1->value.DataAsDouble = resultDouble;
            break;
        default:
            return nullptr;
    }

    t1->type = resultType;
    return t1;
}

void SemTreeControl::checkAssignment(ValueType target, ValueType source) const {
    if (!FlInt) return;
    if (target.kind == DataType::Unknown || source.kind == DataType::Unknown) return;
    if (isScalar(target) && isScalar(source)) {
        if (target.kind == DataType::Int && source.kind == DataType::Double) {
            sc->semanticWarning("неявное преобразование double в int: дробная часть отбрасывается");
        }
        return;
    }
    if (target.kind == DataType::Class && source.kind == DataType::Class &&
        target.classType == source.classType) return;
    sc->semanticError("нельзя присвоить " + typeName(source) + " значению типа " + typeName(target));
}

void SemTreeControl::checkCondition(ValueType type) const {
    if (!FlInt) return;
    if (type.kind != DataType::Unknown && !isScalar(type))
        sc->semanticError("условие должно приводиться к bool, получено " + typeName(type));
}

void SemTreeControl::checkReturn(Node* function, ValueType type) const {
    if (!FlInt) return;
    if (function == nullptr) {
        sc->semanticError("return допустим только внутри метода или main");
        return;
    }
    checkAssignment(function->data.type, type);
}

void SemTreeControl::checkFunctionEnd(Node* function, bool returnsValue) const {
    if (!FlInt) return;
    // main в C++ может закончиться без return: подразумевается return 0.
    if (function != nullptr && function->id != "main" && !returnsValue)
        sc->semanticError("метод '" + function->id + "' должен возвращать значение через return");
}
