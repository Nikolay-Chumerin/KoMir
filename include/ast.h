#ifndef KOMIR_AST_H
#define KOMIR_AST_H

#include <stdint.h>
#include <stddef.h>

/* ===== Типы данных КоМир ===== */
typedef enum {
    TYPE_VOID = 0,
    TYPE_INT,       /* цел */
    TYPE_FLOAT,     /* вещ */
    TYPE_BOOL,      /* лог */
    TYPE_CHAR,      /* сим */
    TYPE_STRING,    /* лит */
} KomirType;

/* ===== Типы узлов AST ===== */
typedef enum {
    NODE_PROGRAM,
    NODE_ALGORITHM,
    NODE_PARAM,
    NODE_VAR_DECL,
    NODE_ASSIGN,
    NODE_IF,
    NODE_WHILE,
    NODE_FOR,
    NODE_INPUT,
    NODE_OUTPUT,
    NODE_RETURN,
    NODE_ASSERT,
    NODE_CALL,
    NODE_BINARY_OP,
    NODE_UNARY_OP,
    NODE_INT_LIT,
    NODE_FLOAT_LIT,
    NODE_STRING_LIT,
    NODE_CHAR_LIT,
    NODE_BOOL_LIT,
    NODE_IDENT,
    NODE_ARRAY_ACCESS,
    NODE_BLOCK,
} NodeKind;

/* ===== Бинарные операторы ===== */
typedef enum {
    OP_ADD, OP_SUB, OP_MUL, OP_DIV, OP_MOD, OP_POWER,
    OP_EQ, OP_NEQ, OP_LT, OP_GT, OP_LE, OP_GE,
    OP_AND, OP_OR, OP_IDIV,
} BinaryOp;

/* ===== Унарные операторы ===== */
typedef enum {
    OP_NEG,     /* - */
    OP_POS,     /* + */
    OP_NOT,     /* не */
} UnaryOp;

/* ===== Режим передачи параметра ===== */
typedef enum {
    PARAM_ARG,      /* арг (по значению) */
    PARAM_RES,      /* рез (результат) */
    PARAM_ARGRES,   /* аргрез (аргумент-результат) */
} ParamMode;

/* ===== Узел AST ===== */
typedef struct ASTNode ASTNode;

/* Список узлов */
typedef struct {
    ASTNode **items;
    int count;
    int capacity;
} NodeList;

struct ASTNode {
    NodeKind kind;
    int line;
    int col;
    KomirType resolved_type;  /* заполняется семантическим анализом */

    union {
        /* NODE_PROGRAM */
        struct {
            NodeList algorithms;
        } program;

        /* NODE_ALGORITHM */
        struct {
            char *name;
            KomirType return_type;
            NodeList params;
            NodeList body;
        } algorithm;

        /* NODE_PARAM */
        struct {
            char *name;
            KomirType type;
            ParamMode mode;
        } param;

        /* NODE_VAR_DECL */
        struct {
            char **names;
            int name_count;
            KomirType type;
            ASTNode **init_exprs;  /* NULL если нет инициализации */
        } var_decl;

        /* NODE_ASSIGN */
        struct {
            ASTNode *target;   /* NODE_IDENT или NODE_ARRAY_ACCESS */
            ASTNode *value;
        } assign;

        /* NODE_IF */
        struct {
            ASTNode *condition;
            NodeList then_body;
            NodeList else_body;    /* может быть пустым */
            int has_else;
        } if_stmt;

        /* NODE_WHILE */
        struct {
            ASTNode *condition;
            NodeList body;
        } while_stmt;

        /* NODE_FOR */
        struct {
            char *var_name;
            ASTNode *from;
            ASTNode *to;
            ASTNode *step;    /* NULL если нет шага */
            NodeList body;
        } for_stmt;

        /* NODE_INPUT */
        struct {
            char **var_names;
            int var_count;
        } input;

        /* NODE_OUTPUT */
        struct {
            NodeList exprs;
        } output;

        /* NODE_RETURN (знач := выр) */
        struct {
            ASTNode *value;
        } return_stmt;

        /* NODE_ASSERT */
        struct {
            ASTNode *condition;
        } assert_stmt;

        /* NODE_CALL */
        struct {
            char *func_name;
            NodeList args;
        } call;

        /* NODE_BINARY_OP */
        struct {
            BinaryOp op;
            ASTNode *left;
            ASTNode *right;
        } binary;

        /* NODE_UNARY_OP */
        struct {
            UnaryOp op;
            ASTNode *operand;
        } unary;

        /* NODE_INT_LIT */
        struct {
            int64_t value;
        } int_lit;

        /* NODE_FLOAT_LIT */
        struct {
            double value;
        } float_lit;

        /* NODE_STRING_LIT */
        struct {
            char *value;
        } string_lit;

        /* NODE_CHAR_LIT */
        struct {
            char value;
        } char_lit;

        /* NODE_BOOL_LIT */
        struct {
            int value;   /* 1 = да, 0 = нет */
        } bool_lit;

        /* NODE_IDENT */
        struct {
            char *name;
        } ident;

        /* NODE_ARRAY_ACCESS */
        struct {
            char *array_name;
            ASTNode *index;
        } array_access;

        /* NODE_BLOCK */
        struct {
            NodeList stmts;
        } block;
    } data;
};

/* ===== Функции для работы с AST ===== */

/* Создание узлов */
ASTNode *ast_new_program(void);
ASTNode *ast_new_algorithm(const char *name, KomirType return_type, int line, int col);
ASTNode *ast_new_param(const char *name, KomirType type, ParamMode mode, int line, int col);
ASTNode *ast_new_var_decl(KomirType type, int line, int col);
ASTNode *ast_new_assign(ASTNode *target, ASTNode *value, int line, int col);
ASTNode *ast_new_if(ASTNode *condition, int line, int col);
ASTNode *ast_new_while(ASTNode *condition, int line, int col);
ASTNode *ast_new_for(const char *var_name, ASTNode *from, ASTNode *to, ASTNode *step, int line, int col);
ASTNode *ast_new_input(int line, int col);
ASTNode *ast_new_output(int line, int col);
ASTNode *ast_new_return(ASTNode *value, int line, int col);
ASTNode *ast_new_assert(ASTNode *condition, int line, int col);
ASTNode *ast_new_call(const char *func_name, int line, int col);
ASTNode *ast_new_binary(BinaryOp op, ASTNode *left, ASTNode *right, int line, int col);
ASTNode *ast_new_unary(UnaryOp op, ASTNode *operand, int line, int col);
ASTNode *ast_new_int_lit(int64_t value, int line, int col);
ASTNode *ast_new_float_lit(double value, int line, int col);
ASTNode *ast_new_string_lit(const char *value, int line, int col);
ASTNode *ast_new_char_lit(char value, int line, int col);
ASTNode *ast_new_bool_lit(int value, int line, int col);
ASTNode *ast_new_ident(const char *name, int line, int col);
ASTNode *ast_new_array_access(const char *array_name, ASTNode *index, int line, int col);

/* Работа со списками */
void node_list_init(NodeList *list);
void node_list_push(NodeList *list, ASTNode *node);

/* Освобождение памяти */
void ast_free(ASTNode *node);

/* Отладочная печать AST */
void ast_print(ASTNode *node, int indent);

/* Имя типа */
const char *komir_type_name(KomirType type);

#endif /* KOMIR_AST_H */
