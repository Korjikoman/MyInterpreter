#ifndef SEM_TREE_BASE_H
#define SEM_TREE_BASE_H

#include <iosfwd>
#include <memory>
#include <string>
#include "../LexicalAnalyzer/Scaner.h"

struct Node;
struct SyntaxNode;

enum class ObjectType { Empty, Variable, Function, ClassType, ClassData };
enum class DataType { Unknown, Int, Bool, Double, Class };

union TDataValue {
    int DataAsInt;
    bool DataAsBool;
    double DataAsDouble;

};


struct ValueType {
    DataType kind = DataType::Unknown;
    Node *classType = nullptr; // ссылка на объявление конкретного класса
};

struct TData {
    ValueType type;
    TDataValue value{};
    std::shared_ptr<SyntaxNode> syntax; // выражение при компиляции; значение при интерпретации
};

struct Node {
    std::string id;
    std::string codeName; // уникальное имя объявления в промежуточном коде
    ObjectType objectType = ObjectType::Empty;
    TData data;

    bool complete = false; // все поля и заголовки методов класса уже прочитаны
    bool visible = true;   // повторное объявление не участвует в поиске имени
    bool initialized = false; // позволяет отличить инициализированное значение от неинициализированного

    TScaner::Position bodyPosition{}; // начало тела метода в исходном тексте
    Node* methodOwner = nullptr;     // класс или конкретный объект для вызова

    Node* up = nullptr;    // родитель
    Node* left = nullptr;  // следующее объявление В ТОЙ ЖЕ области
    Node* right = nullptr; // начало ВЛОЖЕННОЙ области
};

// Здесь нет проверок присваивания, операций и других правил языка.
class SemTreeBase {
protected:
    Node* root;
    Node* current;

    static void deleteTree(Node* node);
    static void printLevel(std::ostream& out, const Node* node, int depth);

public:
    bool FlInt = true;

    Node* getRoot() const;
    SemTreeBase();
    virtual ~SemTreeBase();
    SemTreeBase(const SemTreeBase&) = delete;
    SemTreeBase& operator=(const SemTreeBase&) = delete;

    Node* GetCurrentTree() const { return current; }
    void SetCurrentTree(Node* node) { current = node; }

    Node* SetLeft(const std::string& id, ObjectType objectType, ValueType type);
    Node* SetBlackLeft();  // пустой служебный узел -- граница блока
    Node* SetBlackRight(); // пустой служебный узел -- вход в область

    Node* FindUp(const std::string& id) const;
    Node* FindRightDown(Node* owner, const std::string& id) const;

    // Сохранить возвращённый узел; при выходе восстановить current на него.
    Node* enterBlock();
    void enterScope(Node* owner);
    void leaveScope(Node * owner);
    void copyMembers(const Node* source, Node* object);
    // Освобождение временных областей требуется и после return (FlInt == false).
    void clearScope(Node* owner);
    void discardAfter(Node* anchor);
    void printTree(std::ostream& out) const;
    static std::string typeName(ValueType type);

    ValueType binaryType();

    TData* getDataBinary(TData* t, TData* t1, int oper);
    TData getDataUnary();
};

#endif
