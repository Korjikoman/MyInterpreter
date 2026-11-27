#include <iostream>
#include <stdexcept>
#include <string>

#include "LexicalAnalyzer/Scaner.h"
#include "LexicalAnalyzer/defs.h"
#include "SyntaxAnalyzer/TDiagram.h"

#ifndef DEFAULT_INPUT_PATH
#define DEFAULT_INPUT_PATH "input.txt"
#endif

int main(int argc, char* argv[]) {
    const char* fileName = DEFAULT_INPUT_PATH;
    std::string selectedMode = "on";
    bool fileSelected = false;
    for (int i = 1; i < argc; ++i) {
        const std::string argument = argv[i];

        if (argument == "--mode" && i + 1 < argc) {
            selectedMode = argv[++i];
        } else if (argument.compare(0, 7, "--mode=") == 0) {
            selectedMode = argument.substr(7);
        } else if (argument == "--interpret") {
            selectedMode = "auto";
        } else if (argument == "--compile") {
            selectedMode = "compile";
        } else if (argument == "--help" || argument == "-h") {
            std::cout << "Использование: lab4 [файл] [--compile | --mode compile|auto|on|off]\n"
                      << "По умолчанию: on, ручной режим с постоянным FlInt = true.\n"
                      << "auto управляет FlInt при выполнении программы, off фиксирует FlInt = false,\n"
                      << "compile выводит сокращённое дерево и триады.\n";
            return 0;
        } else if (argument == "--no-interpret") {
            selectedMode = "off";
        } else if (!argument.empty() && argument[0] != '-' && !fileSelected) {
            fileName = argv[i];
            fileSelected = true;
        } else {
            std::cerr << "Неизвестный аргумент: " << argument << ". Используйте --mode compile|auto|on|off.\n";
            return 1;
        }
    }
    if (selectedMode != "compile" && selectedMode != "auto" && selectedMode != "on" && selectedMode != "off") {
        std::cerr << "Неизвестный режим: " << selectedMode << ". Допустимы compile, auto, on, off.\n";
        return 1;
    }

    try {
        TScaner scanner(fileName);
        LEX lexeme{};
        int type = TErr;
        int errorCount = 0;

        std::cout << "Файл: " << fileName << '\n'
                  << "Режим: " << selectedMode << '\n';

        do {
            type = scanner.Scaner(lexeme);
            if (type == TErr) {
                ++errorCount;
            }
        } while (type != TEnd);

        std::cout << "\nЛексический анализ завершён. Ошибок: " << errorCount << '\n';
        if (errorCount != 0) {
            std::cout << "Синтаксический анализ пропущен: сначала нужно исправить лексические ошибки.\n";
            return 1;
        }
        std::cout << "\nСинтаксический анализ...\n" << std::flush;
        TScaner syntaxScanner(fileName);
        TDiagram diagram(&syntaxScanner, selectedMode != "off",
                         selectedMode == "compile" ? InterpretationMode::Compilation :
                         selectedMode == "auto" ? InterpretationMode::Automatic : InterpretationMode::Manual);
        diagram.S_progr();
        const int semanticErrors = syntaxScanner.getSemanticErrorCount();
        if (semanticErrors != 0) {
            std::cout << "\nСемантический анализ завершён. Ошибок: " << semanticErrors << '\n';
            return 2;
        }
        if (selectedMode == "off") {
            std::cout << "Синтаксический анализ завершён: ошибок нет.\n"
                      << "FlInt = false: семантические операции и вычисления отключены.\n";
        } else if (selectedMode == "compile") {
            std::cout << "Синтаксический и семантический анализ завершён: ошибок нет.\n\n"
                      << "Сокращённое дерево операций:\n";
            diagram.printSemanticTree(std::cout);
            std::cout << "\nПромежуточный код (триады):\n";
            diagram.printIntermediateCode(std::cout);
        } else {
            std::cout << "Синтаксический и семантический анализ завершён: ошибок нет.\n\n"
                      << "Семантическое дерево:\n";
            diagram.printSemanticTree(std::cout);
        }
        return 0;
    } catch (const std::exception& error) {
        std::cerr << "Ошибка анализа: " << error.what() << '\n';
        return 2;
    }
}
