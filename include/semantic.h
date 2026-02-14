#ifndef KOMIR_SEMANTIC_H
#define KOMIR_SEMANTIC_H

#include "ast.h"

/* ===== Символ (переменная/функция) ===== */
typedef struct Symbol {
    char *name;
    KomirType type;
    int is_param;
    ParamMode param_mode;
    struct Symbol *next;
} Symbol;

/* ===== Область видимости ===== */
typedef struct Scope {
    Symbol *symbols;
    struct Scope *parent;
} Scope;

/* ===== Семантический анализатор ===== */
typedef struct {
    Scope *current_scope;
    int error_count;
    const char *filename;
    KomirType current_return_type;   /* тип возврата текущего алгоритма */
} SemanticAnalyzer;

/* Инициализация */
void semantic_init(SemanticAnalyzer *analyzer, const char *filename);

/* Анализ всего AST */
int semantic_analyze(SemanticAnalyzer *analyzer, ASTNode *program);

/* Освобождение ресурсов */
void semantic_free(SemanticAnalyzer *analyzer);

/* Количество ошибок */
int semantic_error_count(SemanticAnalyzer *analyzer);

#endif /* KOMIR_SEMANTIC_H */
