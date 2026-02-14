#include "semantic.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ===== Вспомогательные ===== */

static char *str_dup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    memcpy(copy, s, len + 1);
    return copy;
}

static void sem_error(SemanticAnalyzer *a, int line, int col, const char *msg) {
    fprintf(stderr, "%s:%d:%d: семантическая ошибка: %s\n", a->filename, line, col, msg);
    a->error_count++;
}

static void sem_error_fmt(SemanticAnalyzer *a, int line, int col, const char *fmt, const char *arg) {
    fprintf(stderr, "%s:%d:%d: семантическая ошибка: ", a->filename, line, col);
    fprintf(stderr, fmt, arg);
    fprintf(stderr, "\n");
    a->error_count++;
}

/* ===== Области видимости ===== */

static Scope *scope_new(Scope *parent) {
    Scope *s = calloc(1, sizeof(Scope));
    s->parent = parent;
    return s;
}

static void scope_free(Scope *scope) {
    Symbol *sym = scope->symbols;
    while (sym) {
        Symbol *next = sym->next;
        free(sym->name);
        free(sym);
        sym = next;
    }
    free(scope);
}

static Symbol *scope_lookup(Scope *scope, const char *name) {
    for (Scope *s = scope; s; s = s->parent) {
        for (Symbol *sym = s->symbols; sym; sym = sym->next) {
            if (strcmp(sym->name, name) == 0) return sym;
        }
    }
    return NULL;
}

static Symbol *scope_lookup_local(Scope *scope, const char *name) {
    for (Symbol *sym = scope->symbols; sym; sym = sym->next) {
        if (strcmp(sym->name, name) == 0) return sym;
    }
    return NULL;
}

static Symbol *scope_define(Scope *scope, const char *name, KomirType type) {
    Symbol *sym = calloc(1, sizeof(Symbol));
    sym->name = str_dup(name);
    sym->type = type;
    sym->next = scope->symbols;
    scope->symbols = sym;
    return sym;
}

/* ===== Таблица встроенных функций ===== */

typedef struct {
    const char *name;
    KomirType return_type;
    int param_count;
    KomirType param_types[4];
} BuiltinFunc;

static const BuiltinFunc builtins[] = {
    {"sqrt",   TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"abs",    TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"iabs",   TYPE_INT,   1, {TYPE_INT}},
    {"sin",    TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"cos",    TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"tg",     TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"ctg",    TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"arcsin", TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"arccos", TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"arctg",  TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"ln",     TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"lg",     TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"exp",    TYPE_FLOAT, 1, {TYPE_FLOAT}},
    {"int",    TYPE_INT,   1, {TYPE_FLOAT}},
    {"max",    TYPE_FLOAT, 2, {TYPE_FLOAT, TYPE_FLOAT}},
    {"min",    TYPE_FLOAT, 2, {TYPE_FLOAT, TYPE_FLOAT}},
    {NULL,     TYPE_VOID,  0, {TYPE_VOID}},
};

static const BuiltinFunc *lookup_builtin(const char *name) {
    for (int i = 0; builtins[i].name; i++) {
        if (strcmp(builtins[i].name, name) == 0) return &builtins[i];
    }
    return NULL;
}

/* ===== Прототипы ===== */
static KomirType analyze_expr(SemanticAnalyzer *a, ASTNode *node);
static void analyze_stmt(SemanticAnalyzer *a, ASTNode *node);

/* ===== Анализ выражений ===== */

static int types_compatible(KomirType a, KomirType b) {
    if (a == b) return 1;
    /* int можно использовать как float */
    if ((a == TYPE_INT && b == TYPE_FLOAT) ||
        (a == TYPE_FLOAT && b == TYPE_INT)) return 1;
    return 0;
}

static KomirType promote_type(KomirType a, KomirType b) {
    if (a == TYPE_FLOAT || b == TYPE_FLOAT) return TYPE_FLOAT;
    return a;
}

static KomirType analyze_expr(SemanticAnalyzer *a, ASTNode *node) {
    if (!node) return TYPE_VOID;

    switch (node->kind) {
        case NODE_INT_LIT:
            node->resolved_type = TYPE_INT;
            return TYPE_INT;

        case NODE_FLOAT_LIT:
            node->resolved_type = TYPE_FLOAT;
            return TYPE_FLOAT;

        case NODE_STRING_LIT:
            node->resolved_type = TYPE_STRING;
            return TYPE_STRING;

        case NODE_CHAR_LIT:
            node->resolved_type = TYPE_CHAR;
            return TYPE_CHAR;

        case NODE_BOOL_LIT:
            node->resolved_type = TYPE_BOOL;
            return TYPE_BOOL;

        case NODE_IDENT: {
            Symbol *sym = scope_lookup(a->current_scope, node->data.ident.name);
            if (!sym) {
                sem_error_fmt(a, node->line, node->col,
                             "неизвестная переменная '%s'", node->data.ident.name);
                node->resolved_type = TYPE_INT;
                return TYPE_INT;
            }
            node->resolved_type = sym->type;
            return sym->type;
        }

        case NODE_BINARY_OP: {
            KomirType lt = analyze_expr(a, node->data.binary.left);
            KomirType rt = analyze_expr(a, node->data.binary.right);

            switch (node->data.binary.op) {
                case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV: case OP_POWER:
                    if (!types_compatible(lt, rt)) {
                        sem_error(a, node->line, node->col,
                                 "несовместимые типы в арифметической операции");
                    }
                    node->resolved_type = promote_type(lt, rt);
                    if (node->data.binary.op == OP_DIV) node->resolved_type = TYPE_FLOAT;
                    return node->resolved_type;

                case OP_IDIV: case OP_MOD:
                    if (lt != TYPE_INT || rt != TYPE_INT) {
                        sem_error(a, node->line, node->col,
                                 "div/mod требуют целочисленные операнды");
                    }
                    node->resolved_type = TYPE_INT;
                    return TYPE_INT;

                case OP_EQ: case OP_NEQ: case OP_LT: case OP_GT: case OP_LE: case OP_GE:
                    if (!types_compatible(lt, rt)) {
                        sem_error(a, node->line, node->col,
                                 "несовместимые типы в сравнении");
                    }
                    node->resolved_type = TYPE_BOOL;
                    return TYPE_BOOL;

                case OP_AND: case OP_OR:
                    if (lt != TYPE_BOOL || rt != TYPE_BOOL) {
                        sem_error(a, node->line, node->col,
                                 "логические операции требуют тип лог");
                    }
                    node->resolved_type = TYPE_BOOL;
                    return TYPE_BOOL;
            }
            return TYPE_VOID;
        }

        case NODE_UNARY_OP: {
            KomirType ot = analyze_expr(a, node->data.unary.operand);
            if (node->data.unary.op == OP_NOT) {
                if (ot != TYPE_BOOL) {
                    sem_error(a, node->line, node->col, "оператор 'не' требует тип лог");
                }
                node->resolved_type = TYPE_BOOL;
            } else {
                node->resolved_type = ot;
            }
            return node->resolved_type;
        }

        case NODE_CALL: {
            const BuiltinFunc *bf = lookup_builtin(node->data.call.func_name);
            if (bf) {
                if (node->data.call.args.count != bf->param_count) {
                    sem_error_fmt(a, node->line, node->col,
                                 "функция '%s': неверное число аргументов",
                                 node->data.call.func_name);
                }
                for (int i = 0; i < node->data.call.args.count; i++) {
                    analyze_expr(a, node->data.call.args.items[i]);
                }
                node->resolved_type = bf->return_type;
                return bf->return_type;
            }

            /* Пользовательская функция */
            Symbol *sym = scope_lookup(a->current_scope, node->data.call.func_name);
            if (!sym) {
                sem_error_fmt(a, node->line, node->col,
                             "неизвестная функция '%s'", node->data.call.func_name);
                node->resolved_type = TYPE_INT;
                return TYPE_INT;
            }
            for (int i = 0; i < node->data.call.args.count; i++) {
                analyze_expr(a, node->data.call.args.items[i]);
            }
            node->resolved_type = sym->type;
            return sym->type;
        }

        case NODE_ARRAY_ACCESS: {
            Symbol *sym = scope_lookup(a->current_scope, node->data.array_access.array_name);
            if (!sym) {
                sem_error_fmt(a, node->line, node->col,
                             "неизвестный массив '%s'", node->data.array_access.array_name);
            }
            analyze_expr(a, node->data.array_access.index);
            node->resolved_type = sym ? sym->type : TYPE_INT;
            return node->resolved_type;
        }

        default:
            return TYPE_VOID;
    }
}

/* ===== Анализ операторов ===== */

static void analyze_stmt(SemanticAnalyzer *a, ASTNode *node) {
    if (!node) return;

    switch (node->kind) {
        case NODE_VAR_DECL:
            for (int i = 0; i < node->data.var_decl.name_count; i++) {
                if (scope_lookup_local(a->current_scope, node->data.var_decl.names[i])) {
                    sem_error_fmt(a, node->line, node->col,
                                 "повторное объявление переменной '%s'",
                                 node->data.var_decl.names[i]);
                } else {
                    scope_define(a->current_scope, node->data.var_decl.names[i],
                                node->data.var_decl.type);
                }
                if (node->data.var_decl.init_exprs && node->data.var_decl.init_exprs[i]) {
                    KomirType et = analyze_expr(a, node->data.var_decl.init_exprs[i]);
                    if (!types_compatible(node->data.var_decl.type, et)) {
                        sem_error(a, node->line, node->col,
                                 "несовместимый тип в инициализации переменной");
                    }
                }
            }
            break;

        case NODE_ASSIGN: {
            KomirType vt = analyze_expr(a, node->data.assign.value);
            KomirType tt;
            if (node->data.assign.target->kind == NODE_IDENT) {
                Symbol *sym = scope_lookup(a->current_scope, node->data.assign.target->data.ident.name);
                if (!sym) {
                    sem_error_fmt(a, node->line, node->col,
                                 "неизвестная переменная '%s'",
                                 node->data.assign.target->data.ident.name);
                    tt = TYPE_INT;
                } else {
                    tt = sym->type;
                }
                node->data.assign.target->resolved_type = tt;
            } else {
                tt = analyze_expr(a, node->data.assign.target);
            }
            if (!types_compatible(tt, vt)) {
                sem_error(a, node->line, node->col,
                         "несовместимые типы в присваивании");
            }
            break;
        }

        case NODE_IF:
            analyze_expr(a, node->data.if_stmt.condition);
            for (int i = 0; i < node->data.if_stmt.then_body.count; i++) {
                analyze_stmt(a, node->data.if_stmt.then_body.items[i]);
            }
            if (node->data.if_stmt.has_else) {
                for (int i = 0; i < node->data.if_stmt.else_body.count; i++) {
                    analyze_stmt(a, node->data.if_stmt.else_body.items[i]);
                }
            }
            break;

        case NODE_WHILE:
            analyze_expr(a, node->data.while_stmt.condition);
            for (int i = 0; i < node->data.while_stmt.body.count; i++) {
                analyze_stmt(a, node->data.while_stmt.body.items[i]);
            }
            break;

        case NODE_FOR: {
            /* Переменная цикла должна быть объявлена */
            Symbol *sym = scope_lookup(a->current_scope, node->data.for_stmt.var_name);
            if (!sym) {
                sem_error_fmt(a, node->line, node->col,
                             "переменная цикла '%s' не объявлена",
                             node->data.for_stmt.var_name);
            }
            analyze_expr(a, node->data.for_stmt.from);
            analyze_expr(a, node->data.for_stmt.to);
            if (node->data.for_stmt.step) {
                analyze_expr(a, node->data.for_stmt.step);
            }
            for (int i = 0; i < node->data.for_stmt.body.count; i++) {
                analyze_stmt(a, node->data.for_stmt.body.items[i]);
            }
            break;
        }

        case NODE_INPUT:
            for (int i = 0; i < node->data.input.var_count; i++) {
                Symbol *sym = scope_lookup(a->current_scope, node->data.input.var_names[i]);
                if (!sym) {
                    sem_error_fmt(a, node->line, node->col,
                                 "неизвестная переменная '%s' в ввод",
                                 node->data.input.var_names[i]);
                }
            }
            break;

        case NODE_OUTPUT:
            for (int i = 0; i < node->data.output.exprs.count; i++) {
                analyze_expr(a, node->data.output.exprs.items[i]);
            }
            break;

        case NODE_RETURN:
            if (a->current_return_type == TYPE_VOID) {
                sem_error(a, node->line, node->col,
                         "'знач' в алгоритме без возвращаемого типа");
            } else {
                KomirType rt = analyze_expr(a, node->data.return_stmt.value);
                if (!types_compatible(a->current_return_type, rt)) {
                    sem_error(a, node->line, node->col,
                             "несовместимый тип возвращаемого значения");
                }
            }
            break;

        case NODE_ASSERT:
            analyze_expr(a, node->data.assert_stmt.condition);
            break;

        case NODE_CALL:
            analyze_expr(a, node);
            break;

        default:
            break;
    }
}

/* ===== Анализ алгоритма ===== */

static void analyze_algorithm(SemanticAnalyzer *a, ASTNode *alg) {
    /* Зарегистрировать алгоритм в глобальной области */
    if (scope_lookup_local(a->current_scope, alg->data.algorithm.name)) {
        sem_error_fmt(a, alg->line, alg->col,
                     "повторное определение алгоритма '%s'", alg->data.algorithm.name);
    } else {
        scope_define(a->current_scope, alg->data.algorithm.name, alg->data.algorithm.return_type);
    }

    /* Новая область видимости для тела алгоритма */
    Scope *alg_scope = scope_new(a->current_scope);
    a->current_scope = alg_scope;
    a->current_return_type = alg->data.algorithm.return_type;

    /* Параметры */
    for (int i = 0; i < alg->data.algorithm.params.count; i++) {
        ASTNode *param = alg->data.algorithm.params.items[i];
        Symbol *sym = scope_define(alg_scope, param->data.param.name, param->data.param.type);
        sym->is_param = 1;
        sym->param_mode = param->data.param.mode;
    }

    /* Тело */
    for (int i = 0; i < alg->data.algorithm.body.count; i++) {
        analyze_stmt(a, alg->data.algorithm.body.items[i]);
    }

    /* Восстановить область видимости */
    a->current_scope = alg_scope->parent;
    scope_free(alg_scope);
}

/* ===== Публичные функции ===== */

void semantic_init(SemanticAnalyzer *analyzer, const char *filename) {
    analyzer->current_scope = scope_new(NULL);
    analyzer->error_count = 0;
    analyzer->filename = filename;
    analyzer->current_return_type = TYPE_VOID;
}

int semantic_analyze(SemanticAnalyzer *analyzer, ASTNode *program) {
    if (!program || program->kind != NODE_PROGRAM) return 0;

    for (int i = 0; i < program->data.program.algorithms.count; i++) {
        analyze_algorithm(analyzer, program->data.program.algorithms.items[i]);
    }

    return analyzer->error_count == 0;
}

void semantic_free(SemanticAnalyzer *analyzer) {
    if (analyzer->current_scope) {
        scope_free(analyzer->current_scope);
        analyzer->current_scope = NULL;
    }
}

int semantic_error_count(SemanticAnalyzer *analyzer) {
    return analyzer->error_count;
}
