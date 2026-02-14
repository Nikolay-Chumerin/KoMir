#include "ast.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ===== Работа со списками ===== */

void node_list_init(NodeList *list) {
    list->items = NULL;
    list->count = 0;
    list->capacity = 0;
}

void node_list_push(NodeList *list, ASTNode *node) {
    if (list->count >= list->capacity) {
        int new_cap = list->capacity == 0 ? 8 : list->capacity * 2;
        list->items = realloc(list->items, sizeof(ASTNode *) * new_cap);
        list->capacity = new_cap;
    }
    list->items[list->count++] = node;
}

/* ===== Вспомогательные ===== */

static ASTNode *alloc_node(NodeKind kind, int line, int col) {
    ASTNode *node = calloc(1, sizeof(ASTNode));
    node->kind = kind;
    node->line = line;
    node->col = col;
    node->resolved_type = TYPE_VOID;
    return node;
}

static char *str_dup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    memcpy(copy, s, len + 1);
    return copy;
}

/* ===== Создание узлов ===== */

ASTNode *ast_new_program(void) {
    ASTNode *node = alloc_node(NODE_PROGRAM, 0, 0);
    node_list_init(&node->data.program.algorithms);
    return node;
}

ASTNode *ast_new_algorithm(const char *name, KomirType return_type, int line, int col) {
    ASTNode *node = alloc_node(NODE_ALGORITHM, line, col);
    node->data.algorithm.name = str_dup(name);
    node->data.algorithm.return_type = return_type;
    node_list_init(&node->data.algorithm.params);
    node_list_init(&node->data.algorithm.body);
    return node;
}

ASTNode *ast_new_param(const char *name, KomirType type, ParamMode mode, int line, int col) {
    ASTNode *node = alloc_node(NODE_PARAM, line, col);
    node->data.param.name = str_dup(name);
    node->data.param.type = type;
    node->data.param.mode = mode;
    return node;
}

ASTNode *ast_new_var_decl(KomirType type, int line, int col) {
    ASTNode *node = alloc_node(NODE_VAR_DECL, line, col);
    node->data.var_decl.type = type;
    node->data.var_decl.names = NULL;
    node->data.var_decl.name_count = 0;
    node->data.var_decl.init_exprs = NULL;
    return node;
}

ASTNode *ast_new_assign(ASTNode *target, ASTNode *value, int line, int col) {
    ASTNode *node = alloc_node(NODE_ASSIGN, line, col);
    node->data.assign.target = target;
    node->data.assign.value = value;
    return node;
}

ASTNode *ast_new_if(ASTNode *condition, int line, int col) {
    ASTNode *node = alloc_node(NODE_IF, line, col);
    node->data.if_stmt.condition = condition;
    node_list_init(&node->data.if_stmt.then_body);
    node_list_init(&node->data.if_stmt.else_body);
    node->data.if_stmt.has_else = 0;
    return node;
}

ASTNode *ast_new_while(ASTNode *condition, int line, int col) {
    ASTNode *node = alloc_node(NODE_WHILE, line, col);
    node->data.while_stmt.condition = condition;
    node_list_init(&node->data.while_stmt.body);
    return node;
}

ASTNode *ast_new_for(const char *var_name, ASTNode *from, ASTNode *to, ASTNode *step, int line, int col) {
    ASTNode *node = alloc_node(NODE_FOR, line, col);
    node->data.for_stmt.var_name = str_dup(var_name);
    node->data.for_stmt.from = from;
    node->data.for_stmt.to = to;
    node->data.for_stmt.step = step;
    node_list_init(&node->data.for_stmt.body);
    return node;
}

ASTNode *ast_new_input(int line, int col) {
    ASTNode *node = alloc_node(NODE_INPUT, line, col);
    node->data.input.var_names = NULL;
    node->data.input.var_count = 0;
    return node;
}

ASTNode *ast_new_output(int line, int col) {
    ASTNode *node = alloc_node(NODE_OUTPUT, line, col);
    node_list_init(&node->data.output.exprs);
    return node;
}

ASTNode *ast_new_return(ASTNode *value, int line, int col) {
    ASTNode *node = alloc_node(NODE_RETURN, line, col);
    node->data.return_stmt.value = value;
    return node;
}

ASTNode *ast_new_assert(ASTNode *condition, int line, int col) {
    ASTNode *node = alloc_node(NODE_ASSERT, line, col);
    node->data.assert_stmt.condition = condition;
    return node;
}

ASTNode *ast_new_call(const char *func_name, int line, int col) {
    ASTNode *node = alloc_node(NODE_CALL, line, col);
    node->data.call.func_name = str_dup(func_name);
    node_list_init(&node->data.call.args);
    return node;
}

ASTNode *ast_new_binary(BinaryOp op, ASTNode *left, ASTNode *right, int line, int col) {
    ASTNode *node = alloc_node(NODE_BINARY_OP, line, col);
    node->data.binary.op = op;
    node->data.binary.left = left;
    node->data.binary.right = right;
    return node;
}

ASTNode *ast_new_unary(UnaryOp op, ASTNode *operand, int line, int col) {
    ASTNode *node = alloc_node(NODE_UNARY_OP, line, col);
    node->data.unary.op = op;
    node->data.unary.operand = operand;
    return node;
}

ASTNode *ast_new_int_lit(int64_t value, int line, int col) {
    ASTNode *node = alloc_node(NODE_INT_LIT, line, col);
    node->data.int_lit.value = value;
    node->resolved_type = TYPE_INT;
    return node;
}

ASTNode *ast_new_float_lit(double value, int line, int col) {
    ASTNode *node = alloc_node(NODE_FLOAT_LIT, line, col);
    node->data.float_lit.value = value;
    node->resolved_type = TYPE_FLOAT;
    return node;
}

ASTNode *ast_new_string_lit(const char *value, int line, int col) {
    ASTNode *node = alloc_node(NODE_STRING_LIT, line, col);
    node->data.string_lit.value = str_dup(value);
    node->resolved_type = TYPE_STRING;
    return node;
}

ASTNode *ast_new_char_lit(char value, int line, int col) {
    ASTNode *node = alloc_node(NODE_CHAR_LIT, line, col);
    node->data.char_lit.value = value;
    node->resolved_type = TYPE_CHAR;
    return node;
}

ASTNode *ast_new_bool_lit(int value, int line, int col) {
    ASTNode *node = alloc_node(NODE_BOOL_LIT, line, col);
    node->data.bool_lit.value = value;
    node->resolved_type = TYPE_BOOL;
    return node;
}

ASTNode *ast_new_ident(const char *name, int line, int col) {
    ASTNode *node = alloc_node(NODE_IDENT, line, col);
    node->data.ident.name = str_dup(name);
    return node;
}

ASTNode *ast_new_array_access(const char *array_name, ASTNode *index, int line, int col) {
    ASTNode *node = alloc_node(NODE_ARRAY_ACCESS, line, col);
    node->data.array_access.array_name = str_dup(array_name);
    node->data.array_access.index = index;
    return node;
}

/* ===== Освобождение памяти ===== */

static void free_node_list(NodeList *list) {
    for (int i = 0; i < list->count; i++) {
        ast_free(list->items[i]);
    }
    free(list->items);
}

void ast_free(ASTNode *node) {
    if (!node) return;

    switch (node->kind) {
        case NODE_PROGRAM:
            free_node_list(&node->data.program.algorithms);
            break;
        case NODE_ALGORITHM:
            free(node->data.algorithm.name);
            free_node_list(&node->data.algorithm.params);
            free_node_list(&node->data.algorithm.body);
            break;
        case NODE_PARAM:
            free(node->data.param.name);
            break;
        case NODE_VAR_DECL:
            for (int i = 0; i < node->data.var_decl.name_count; i++) {
                free(node->data.var_decl.names[i]);
                if (node->data.var_decl.init_exprs && node->data.var_decl.init_exprs[i]) {
                    ast_free(node->data.var_decl.init_exprs[i]);
                }
            }
            free(node->data.var_decl.names);
            free(node->data.var_decl.init_exprs);
            break;
        case NODE_ASSIGN:
            ast_free(node->data.assign.target);
            ast_free(node->data.assign.value);
            break;
        case NODE_IF:
            ast_free(node->data.if_stmt.condition);
            free_node_list(&node->data.if_stmt.then_body);
            free_node_list(&node->data.if_stmt.else_body);
            break;
        case NODE_WHILE:
            ast_free(node->data.while_stmt.condition);
            free_node_list(&node->data.while_stmt.body);
            break;
        case NODE_FOR:
            free(node->data.for_stmt.var_name);
            ast_free(node->data.for_stmt.from);
            ast_free(node->data.for_stmt.to);
            ast_free(node->data.for_stmt.step);
            free_node_list(&node->data.for_stmt.body);
            break;
        case NODE_INPUT:
            for (int i = 0; i < node->data.input.var_count; i++) {
                free(node->data.input.var_names[i]);
            }
            free(node->data.input.var_names);
            break;
        case NODE_OUTPUT:
            free_node_list(&node->data.output.exprs);
            break;
        case NODE_RETURN:
            ast_free(node->data.return_stmt.value);
            break;
        case NODE_ASSERT:
            ast_free(node->data.assert_stmt.condition);
            break;
        case NODE_CALL:
            free(node->data.call.func_name);
            free_node_list(&node->data.call.args);
            break;
        case NODE_BINARY_OP:
            ast_free(node->data.binary.left);
            ast_free(node->data.binary.right);
            break;
        case NODE_UNARY_OP:
            ast_free(node->data.unary.operand);
            break;
        case NODE_STRING_LIT:
            free(node->data.string_lit.value);
            break;
        case NODE_IDENT:
            free(node->data.ident.name);
            break;
        case NODE_ARRAY_ACCESS:
            free(node->data.array_access.array_name);
            ast_free(node->data.array_access.index);
            break;
        case NODE_BLOCK:
            free_node_list(&node->data.block.stmts);
            break;
        case NODE_INT_LIT:
        case NODE_FLOAT_LIT:
        case NODE_CHAR_LIT:
        case NODE_BOOL_LIT:
            break;
    }

    free(node);
}

/* ===== Отладочная печать ===== */

static void print_indent(int indent) {
    for (int i = 0; i < indent; i++) printf("  ");
}

static const char *binary_op_name(BinaryOp op) {
    switch (op) {
        case OP_ADD: return "+";
        case OP_SUB: return "-";
        case OP_MUL: return "*";
        case OP_DIV: return "/";
        case OP_MOD: return "mod";
        case OP_IDIV: return "div";
        case OP_POWER: return "**";
        case OP_EQ: return "=";
        case OP_NEQ: return "<>";
        case OP_LT: return "<";
        case OP_GT: return ">";
        case OP_LE: return "<=";
        case OP_GE: return ">=";
        case OP_AND: return "и";
        case OP_OR: return "или";
    }
    return "?";
}

void ast_print(ASTNode *node, int indent) {
    if (!node) return;
    print_indent(indent);

    switch (node->kind) {
        case NODE_PROGRAM:
            printf("Program:\n");
            for (int i = 0; i < node->data.program.algorithms.count; i++) {
                ast_print(node->data.program.algorithms.items[i], indent + 1);
            }
            break;
        case NODE_ALGORITHM:
            printf("Algorithm '%s' -> %s:\n", node->data.algorithm.name,
                   komir_type_name(node->data.algorithm.return_type));
            for (int i = 0; i < node->data.algorithm.params.count; i++) {
                ast_print(node->data.algorithm.params.items[i], indent + 1);
            }
            for (int i = 0; i < node->data.algorithm.body.count; i++) {
                ast_print(node->data.algorithm.body.items[i], indent + 1);
            }
            break;
        case NODE_PARAM:
            printf("Param '%s' : %s\n", node->data.param.name,
                   komir_type_name(node->data.param.type));
            break;
        case NODE_VAR_DECL:
            printf("VarDecl %s:", komir_type_name(node->data.var_decl.type));
            for (int i = 0; i < node->data.var_decl.name_count; i++) {
                printf(" %s", node->data.var_decl.names[i]);
            }
            printf("\n");
            break;
        case NODE_ASSIGN:
            printf("Assign:\n");
            ast_print(node->data.assign.target, indent + 1);
            ast_print(node->data.assign.value, indent + 1);
            break;
        case NODE_IF:
            printf("If:\n");
            print_indent(indent + 1); printf("Condition:\n");
            ast_print(node->data.if_stmt.condition, indent + 2);
            print_indent(indent + 1); printf("Then:\n");
            for (int i = 0; i < node->data.if_stmt.then_body.count; i++) {
                ast_print(node->data.if_stmt.then_body.items[i], indent + 2);
            }
            if (node->data.if_stmt.has_else) {
                print_indent(indent + 1); printf("Else:\n");
                for (int i = 0; i < node->data.if_stmt.else_body.count; i++) {
                    ast_print(node->data.if_stmt.else_body.items[i], indent + 2);
                }
            }
            break;
        case NODE_WHILE:
            printf("While:\n");
            ast_print(node->data.while_stmt.condition, indent + 1);
            for (int i = 0; i < node->data.while_stmt.body.count; i++) {
                ast_print(node->data.while_stmt.body.items[i], indent + 1);
            }
            break;
        case NODE_FOR:
            printf("For '%s':\n", node->data.for_stmt.var_name);
            print_indent(indent + 1); printf("From:\n");
            ast_print(node->data.for_stmt.from, indent + 2);
            print_indent(indent + 1); printf("To:\n");
            ast_print(node->data.for_stmt.to, indent + 2);
            if (node->data.for_stmt.step) {
                print_indent(indent + 1); printf("Step:\n");
                ast_print(node->data.for_stmt.step, indent + 2);
            }
            for (int i = 0; i < node->data.for_stmt.body.count; i++) {
                ast_print(node->data.for_stmt.body.items[i], indent + 1);
            }
            break;
        case NODE_OUTPUT:
            printf("Output:\n");
            for (int i = 0; i < node->data.output.exprs.count; i++) {
                ast_print(node->data.output.exprs.items[i], indent + 1);
            }
            break;
        case NODE_INPUT:
            printf("Input:");
            for (int i = 0; i < node->data.input.var_count; i++) {
                printf(" %s", node->data.input.var_names[i]);
            }
            printf("\n");
            break;
        case NODE_RETURN:
            printf("Return:\n");
            ast_print(node->data.return_stmt.value, indent + 1);
            break;
        case NODE_CALL:
            printf("Call '%s':\n", node->data.call.func_name);
            for (int i = 0; i < node->data.call.args.count; i++) {
                ast_print(node->data.call.args.items[i], indent + 1);
            }
            break;
        case NODE_BINARY_OP:
            printf("BinaryOp '%s':\n", binary_op_name(node->data.binary.op));
            ast_print(node->data.binary.left, indent + 1);
            ast_print(node->data.binary.right, indent + 1);
            break;
        case NODE_UNARY_OP:
            printf("UnaryOp %s:\n",
                   node->data.unary.op == OP_NEG ? "-" :
                   node->data.unary.op == OP_NOT ? "не" : "+");
            ast_print(node->data.unary.operand, indent + 1);
            break;
        case NODE_INT_LIT:
            printf("Int(%ld)\n", (long)node->data.int_lit.value);
            break;
        case NODE_FLOAT_LIT:
            printf("Float(%g)\n", node->data.float_lit.value);
            break;
        case NODE_STRING_LIT:
            printf("String(\"%s\")\n", node->data.string_lit.value);
            break;
        case NODE_CHAR_LIT:
            printf("Char('%c')\n", node->data.char_lit.value);
            break;
        case NODE_BOOL_LIT:
            printf("Bool(%s)\n", node->data.bool_lit.value ? "да" : "нет");
            break;
        case NODE_IDENT:
            printf("Ident('%s')\n", node->data.ident.name);
            break;
        case NODE_ARRAY_ACCESS:
            printf("ArrayAccess '%s':\n", node->data.array_access.array_name);
            ast_print(node->data.array_access.index, indent + 1);
            break;
        case NODE_ASSERT:
            printf("Assert:\n");
            ast_print(node->data.assert_stmt.condition, indent + 1);
            break;
        case NODE_BLOCK:
            printf("Block:\n");
            for (int i = 0; i < node->data.block.stmts.count; i++) {
                ast_print(node->data.block.stmts.items[i], indent + 1);
            }
            break;
    }
}

const char *komir_type_name(KomirType type) {
    switch (type) {
        case TYPE_VOID:   return "void";
        case TYPE_INT:    return "цел";
        case TYPE_FLOAT:  return "вещ";
        case TYPE_BOOL:   return "лог";
        case TYPE_CHAR:   return "сим";
        case TYPE_STRING: return "лит";
    }
    return "?";
}
