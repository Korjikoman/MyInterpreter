#include "SemanticTree.h"

#include <ostream>
#include <stdexcept>
#include <utility>

Operand Operand::immediate(const Tlex& lex, bool isConst) {
    return {false, isConst, -1, lex};
}

Operand Operand::link(int number) {
    return {true, false, number, {}};
}

Syntax SemanticTree::makeSyntax(SyntaxKind kind, const Tlex& lex, ValueType type,
                                std::vector<Syntax> children) {
    return std::make_shared<SyntaxNode>(SyntaxNode{kind, lex, type, std::move(children), {}});
}

void SemanticTree::beginSyntax(SyntaxKind kind, const Tlex& lex, ValueType type) {
    Syntax node = makeSyntax(kind, lex, type);
    if (syntaxStack.empty()) syntaxRoot = node;
    else appendSyntax(node);
    syntaxStack.push_back(node);
}

void SemanticTree::endSyntax() {
    syntaxStack.pop_back();
}

void SemanticTree::appendSyntax(const Syntax& node) {
    if (node) syntaxStack.back()->children.push_back(node);
}

void SemanticTree::nameSymbol(Node* node, const std::string& owner) {
    if (!node) return;
    const std::string base = owner.empty() ? node->id : owner + "." + node->id;
    const int occurrence = symbolCounts[base]++;
    node->codeName = base + (occurrence == 0 ? "" : "$" + std::to_string(occurrence));
}

Syntax SemanticTree::reduce(Syntax node) {
    if (!node) return {};
    for (Syntax& child : node->children) child = reduce(child);
    if (node->kind != SyntaxKind::Grammar) return node;

    // Знак операции становится корнем вместо нетерминала грамматики.
    Syntax operation;
    std::vector<Syntax> operands;
    for (const Syntax& child : node->children) {
        if (child->kind == SyntaxKind::Token) {
            if (child->lex != "(" && child->lex != ")") operation = child;
        } else {
            operands.push_back(child);
        }
    }
    if (operation) {
        operation->kind = SyntaxKind::Operation;
        operation->type = node->type;
        operation->children = std::move(operands);
        return operation;
    }
    // Скобки и промежуточные вершины с одним потомком больше не нужны.
    if (operands.size() == 1) return operands.front();
    throw std::logic_error("Некорректное синтаксическое дерево выражения");
}

void SemanticTree::reduceSyntaxTree() {
    syntaxRoot = reduce(syntaxRoot);
}

void SemanticTree::printSyntax(std::ostream& out, const Syntax& node, int depth) {
    if (!node) return;
    out << std::string(depth * 2, ' ');
    switch (node->kind) {
        case SyntaxKind::Class: out << "class "; break;
        case SyntaxKind::Function: out << "function "; break;
        case SyntaxKind::Declaration: out << "decl "; break;
        case SyntaxKind::Call: out << "call "; break;
        default: break;
    }
    out << node->lex;
    if (!node->receiver.empty()) out << " [объект: " << node->receiver << ']';
    if (node->type.kind != DataType::Unknown) out << " : " << typeName(node->type);
    out << '\n';
    for (const Syntax& child : node->children) printSyntax(out, child, depth + 1);
}

void SemanticTree::printReducedTree(std::ostream& out) const {
    printSyntax(out, syntaxRoot, 0);
}

std::string SemanticTree::prefix(DataType type) {
    switch (type) {
        case DataType::Int: return "int32";
        case DataType::Bool: return "bool";
        case DataType::Double: return "real64";
        case DataType::Class: return "object";
        default: throw std::logic_error("Неизвестный тип при генерации кода");
    }
}

int SemanticTree::emit(const Tlex& operation, Operand first, Operand second) {
    if (nextCode >= MAXCODE) throw std::runtime_error("Переполнение массива триад MAXCODE");
    const int index = nextCode++;
    code[index] = {operation, std::move(first), std::move(second)};
    return index;
}

Operand SemanticTree::convert(Operand operand, ValueType from, ValueType to) {
    if (from.kind == to.kind) return operand;
    const auto shortType = [](DataType type) -> std::string {
        switch (type) {
            case DataType::Int: return "i";
            case DataType::Bool: return "b";
            case DataType::Double: return "d";
            default: throw std::logic_error("Нельзя преобразовать нескалярный тип");
        }
    };
    return Operand::link(emit(shortType(from.kind) + "->" + shortType(to.kind), operand));
}

bool SemanticTree::containsCall(const Syntax& node) {
    if (node->kind == SyntaxKind::Call) return true;
    for (const Syntax& child : node->children) if (containsCall(child)) return true;
    return false;
}

Operand SemanticTree::generateLogical(const Syntax& node) {
    const bool conjunction = node->lex == "&&";
    const Syntax& left = node->children[0];
    const Syntax& right = node->children[1];
    const Operand temporary = Operand::immediate("@t" + std::to_string(nextTemporary++));
    const Operand first = convert(generateExpression(left), left->type, {DataType::Bool});
    emit("bool=", temporary, first);
    emit("test", temporary);
    const int branch = emit("if");
    const int rightStart = nextCode;
    const Operand second = convert(generateExpression(right), right->type, {DataType::Bool});
    emit("bool=", temporary, second);
    const int end = emit("nop");
    code[branch].operand1 = Operand::link(conjunction ? rightStart : end);
    code[branch].operand2 = Operand::link(conjunction ? end : rightStart);
    return temporary;
}

Operand SemanticTree::generateExpression(const Syntax& node) {
    if (node->kind == SyntaxKind::Constant) return Operand::immediate(node->lex, true);
    if (node->kind == SyntaxKind::Name) return Operand::immediate(node->lex);
    if (node->kind == SyntaxKind::Call) {
        return Operand::link(emit("call", Operand::immediate(node->lex),
                                  Operand::immediate(node->receiver)));
    }
    if (node->kind != SyntaxKind::Operation)
        throw std::logic_error("Вместо выражения получен служебный узел");
    if (node->lex == "&&" || node->lex == "||") return generateLogical(node);

    const Syntax& left = node->children[0];
    Operand first = generateExpression(left);
    if (node->children.size() == 1) {
        const ValueType operandType = node->lex == "!" ? ValueType{DataType::Bool} : node->type;
        first = convert(first, left->type, operandType);
        return Operand::link(emit(prefix(operandType.kind) +
                                 (node->lex == "!" ? "!" : "u" + node->lex), first));
    }
    const Syntax& right = node->children[1];
    const ValueType commonType = {
        left->type.kind == DataType::Double || right->type.kind == DataType::Double
            ? DataType::Double : DataType::Int
    };
    // Значение левого операнда читается до побочных эффектов правого вызова.
    if (!first.isLink && !first.isConst && containsCall(right))
        first = Operand::link(emit(prefix(left->type.kind) + "load", first));
    first = convert(first, left->type, commonType);
    const Operand second = convert(generateExpression(right), right->type, commonType);
    return Operand::link(emit(prefix(commonType.kind) + node->lex, first, second));
}

void SemanticTree::generateFunction(const Syntax& node) {
    emit("proc", Operand::immediate(node->lex), Operand::immediate(typeName(node->type)));
    emit("prolog");
    returnJumps.clear();
    for (const Syntax& child : node->children) generateStatement(child);
    // В main достижение конца тела эквивалентно return 0.
    if (node->lex == "main") emit("return", Operand::immediate("0", true));
    const int epilog = emit("epilog");
    for (int jump : returnJumps) code[jump].operand1 = Operand::link(epilog);
    emit("ret");
    emit("endp", Operand::immediate(node->lex));
}

void SemanticTree::generateStatement(const Syntax& node) {
    switch (node->kind) {
        case SyntaxKind::Program:
        case SyntaxKind::Block:
            for (const Syntax& child : node->children) generateStatement(child);
            break;
        case SyntaxKind::Class:
            emit("class", Operand::immediate(node->lex));
            for (const Syntax& child : node->children) generateStatement(child);
            emit("endclass", Operand::immediate(node->lex));
            break;
        case SyntaxKind::Function:
            generateFunction(node);
            break;
        case SyntaxKind::Declaration:
            emit(node->type.kind == DataType::Class ? "object" : "decl",
                 Operand::immediate(node->lex), Operand::immediate(typeName(node->type)));
            break;
        case SyntaxKind::Assignment: {
            const Syntax& value = node->children[1];
            const Operand result = convert(generateExpression(value), value->type, node->type);
            emit(prefix(node->type.kind) + "=", Operand::immediate(node->children[0]->lex), result);
            break;
        }
        case SyntaxKind::Call:
            generateExpression(node);
            break;
        case SyntaxKind::Return: {
            const Syntax& value = node->children[0];
            emit("return", convert(generateExpression(value), value->type, node->type));
            returnJumps.push_back(emit("go"));
            break;
        }
        case SyntaxKind::If: {
            const Syntax& condition = node->children[0];
            emit("test", convert(generateExpression(condition), condition->type, {DataType::Bool}));
            const int branch = emit("if");
            code[branch].operand1 = Operand::link(nextCode);
            generateStatement(node->children[1]);
            if (node->children.size() == 3) {
                const int skipElse = emit("go");
                code[branch].operand2 = Operand::link(nextCode);
                generateStatement(node->children[2]);
                const int end = emit("nop");
                code[skipElse].operand1 = Operand::link(end);
            } else {
                code[branch].operand2 = Operand::link(emit("nop"));
            }
            break;
        }
        case SyntaxKind::For: {
            generateStatement(node->children[0]); // инициализация
            const int conditionStart = nextCode;
            const Syntax& condition = node->children[1];
            emit("test", convert(generateExpression(condition), condition->type, {DataType::Bool}));
            const int branch = emit("if");
            code[branch].operand1 = Operand::link(nextCode);
            generateStatement(node->children[3]); // тело
            generateStatement(node->children[2]); // шаг после тела
            emit("go", Operand::link(conditionStart));
            code[branch].operand2 = Operand::link(emit("nop"));
            break;
        }
        default:
            throw std::logic_error("Неизвестный оператор при генерации триад");
    }
}

void SemanticTree::generateCode() {
    nextCode = 0;
    nextTemporary = 0;
    returnJumps.clear();
    if (syntaxRoot) generateStatement(syntaxRoot);
}

void SemanticTree::printCode(std::ostream& out) const {
    const auto printOperand = [&out](const Operand& operand) {
        if (operand.isLink) out << '(' << operand.number << ')';
        else out << (operand.lex.empty() ? "_" : operand.lex);
    };
    for (int index = 0; index < nextCode; ++index) {
        const Triada& triada = code[index];
        out << index << ") " << triada.oper << "  ";
        printOperand(triada.operand1);
        out << ", ";
        printOperand(triada.operand2);
        out << '\n';
    }
}
