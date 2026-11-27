#include "SemTreeBase.h"

#include <ostream>

#include "../LexicalAnalyzer/defs.h"

SemTreeBase::SemTreeBase() : root(new Node), current(root) {}

SemTreeBase::~SemTreeBase() {
    deleteTree(root);
}

void SemTreeBase::deleteTree(Node* node) {
    if (node == nullptr) return;
    deleteTree(node->left);
    deleteTree(node->right);
    // up и type.classType -- ссылки, а не отдельные принадлежащие узлу объекты.
    delete node;
}

Node* SemTreeBase::SetLeft(const std::string& id, ObjectType objectType,
                           ValueType type) {
    if (!FlInt) return nullptr;
    Node* node = new Node;
    node->id = id;
    node->objectType = objectType;
    node->data.type = type;
    node->up = current;
    current->left = node;
    current = node;
    return node;
}

Node* SemTreeBase::SetBlackLeft() {
    return SetLeft("", ObjectType::Empty, {});
}

Node* SemTreeBase::SetBlackRight() {
    if (!FlInt) return nullptr;
    Node* node = new Node;
    node->up = current;
    current->right = node;
    current = node;
    return node;
}

void SemTreeBase::enterScope(Node* owner) {
    if (!FlInt || owner == nullptr) return;
    current = owner;
    SetBlackRight();
}

void SemTreeBase::leaveScope(Node * owner) {
    if (!FlInt || owner == nullptr) return;
    // Поиск имён идёт вверх от current, поэтому закрытый блок больше не виден.
    // Его узлы сохраняются для итогового вывода и удаляются деструктором дерева.
    current = owner;
}


Node* SemTreeBase::enterBlock() {
    if (!FlInt) return nullptr;
    Node* boundary = SetBlackLeft();
    SetBlackRight();
    return boundary;
}

Node* SemTreeBase::FindRightDown(Node* owner, const std::string& id) const {
    if (!FlInt || owner == nullptr) return nullptr;
    // Идём только по цепочке членов. В локальные данные методов не заходим.
    for (Node* node = owner->right; node != nullptr; node = node->left) {
        if (node->visible && node->objectType != ObjectType::Empty && node->id == id) return node;
    }
    return nullptr;
}

Node* SemTreeBase::FindUp(const std::string& id) const {
    if (!FlInt) return nullptr;
    for (Node* node = current; node != nullptr;) {
        // Тела методов разбираются после всех заголовков класса.
        // Поэтому внутри метода видны и поля/методы, записанные ниже него.
        if (node->objectType == ObjectType::Empty && node->up != nullptr &&
            ((node->up->objectType == ObjectType::ClassType && node->up->complete) ||
             node->up->objectType == ObjectType::ClassData)) {
            Node* member = FindRightDown(node->up, id);
            if (member != nullptr) return member;
            if (node->up->objectType == ObjectType::ClassData) {
                // После полей объекта виден контекст описания класса, а не локальные
                // переменные места вызова метода.
                node = node->up->data.type.classType->up;
                continue;
            }
        }
        if (node->visible && node->objectType != ObjectType::Empty && node->id == id) return node;
        node = node->up;
    }
    return nullptr;
}

void SemTreeBase::copyMembers(const Node* source, Node* object) {
    if (!FlInt) return;
    object->right = new Node;
    object->right->up = object;
    Node* tail = object->right;
    for (const Node* member = source->right; member != nullptr; member = member->left) {
        if (!member->visible || member->objectType == ObjectType::Empty) continue;
        Node* copy = new Node;
        copy->id = member->id;
        copy->codeName = member->codeName;
        copy->objectType = member->objectType;
        copy->data = member->data;
        copy->initialized = member->objectType != ObjectType::Function && member->initialized;
        copy->bodyPosition = member->bodyPosition;
        copy->methodOwner = member->objectType == ObjectType::Function ? object : nullptr;
        copy->up = tail;
        tail->left = copy;
        tail = copy;
        if (member->objectType == ObjectType::ClassData) copyMembers(member, copy);
        // Тело метода хранится у объявления класса, копируется только заголовок.
    }
}

void SemTreeBase::clearScope(Node* owner) {
    if (owner == nullptr) return;
    deleteTree(owner->right);
    owner->right = nullptr;
}

void SemTreeBase::discardAfter(Node* anchor) {
    if (anchor == nullptr) return;
    deleteTree(anchor->left);
    anchor->left = nullptr;
    current = anchor;
}

std::string SemTreeBase::typeName(ValueType type) {
    switch (type.kind) {
        case DataType::Int: return "int";
        case DataType::Bool: return "bool";
        case DataType::Double: return "double";
        case DataType::Class: return type.classType == nullptr ? "class<?>" : type.classType->id;
        default: return "unknown";
    }
}



void SemTreeBase::printLevel(std::ostream& out, const Node* node, int depth) {
    for (; node != nullptr; node = node->left) {
        out << std::string(depth * 2, ' ');
        switch (node->objectType) {
            case ObjectType::Empty:
                if (node->up == nullptr) {
                    out << "[глобальная область]";
                } else if (node->up->right == node) {
                    if (node->up->objectType == ObjectType::ClassType) {
                        out << "[члены класса " << node->up->id << ']';
                    } else if (node->up->objectType == ObjectType::ClassData) {
                        out << "[члены объекта " << node->up->id << ']';
                    } else if (node->up->objectType == ObjectType::Function) {
                        out << "[тело " << node->up->id << "()]";
                    } else {
                        out << "[локальная область]";
                    }
                } else if (node->right != nullptr) {
                    out << "[вложенный блок]";
                } else {
                    out << "[граница области]";
                }
                break;
            case ObjectType::ClassType: out << "class " << node->id; break;
            case ObjectType::Function:
                out << "метод/функция " << node->id << "() : " << typeName(node->data.type);
                break;
            default: out << node->id << " : " << typeName(node->data.type); break;
        }
        if ((node->objectType == ObjectType::Variable || node->objectType == ObjectType::Function)
            && node->initialized) {
            switch (node->data.type.kind) {
                case DataType::Int:
                    out << " = " << node->data.value.DataAsInt;
                    break;
                case DataType::Bool:
                    out << " = " << (node->data.value.DataAsBool ? "true" : "false");
                    break;
                case DataType::Double:
                    out << " = " << node->data.value.DataAsDouble;
                    break;
                default:
                    break;
            }
        }
        out << '\n';
        if (node->right != nullptr) printLevel(out, node->right, depth + 1);
    }
}

Node * SemTreeBase::getRoot() const {
    return this->root;
}

void SemTreeBase::printTree(std::ostream& out) const {
    printLevel(out, root, 0);
}
