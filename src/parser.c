#include "parser.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ===== Вспомогательные функции ===== */

static char *token_to_string(Token *tok) {
    char *s = malloc(tok->length + 1);
    memcpy(s, tok->start, tok->length);
    s[tok->length] = '\0';
    return s;
}

static void parser_error(Parser *parser, const char *message) {
    if (parser->panic_mode) return;
    parser->panic_mode = 1;
    parser->had_error = 1;

    fprintf(stderr, "%s:%d:%d: ошибка: %s",
            parser->filename, parser->current.line, parser->current.col, message);

    if (parser->current.type == TOK_ERROR) {
        fprintf(stderr, " (%.*s)", parser->current.length, parser->current.start);
    } else if (parser->current.type != TOK_EOF) {
        fprintf(stderr, " (у '%.*s')", parser->current.length, parser->current.start);
    }
    fprintf(stderr, "\n");
}

static void advance(Parser *parser) {
    parser->previous = parser->current;
    for (;;) {
        parser->current = lexer_next_token(parser->lexer);
        if (parser->current.type != TOK_ERROR) break;
        parser_error(parser, parser->current.start);
    }
}

static void skip_newlines(Parser *parser) {
    while (parser->current.type == TOK_NEWLINE) {
        advance(parser);
    }
}

static int check(Parser *parser, TokenType type) {
    return parser->current.type == type;
}

static int match(Parser *parser, TokenType type) {
    if (!check(parser, type)) return 0;
    advance(parser);
    return 1;
}

static void consume(Parser *parser, TokenType type, const char *message) {
    if (parser->current.type == type) {
        advance(parser);
        return;
    }
    parser_error(parser, message);
}

static void expect_newline_or_eof(Parser *parser) {
    if (parser->current.type == TOK_NEWLINE) {
        advance(parser);
        return;
    }
    if (parser->current.type == TOK_EOF) {
        return;
    }
    parser_error(parser, "ожидался конец строки");
    /* Попытка восстановления */
    while (parser->current.type != TOK_NEWLINE && parser->current.type != TOK_EOF) {
        advance(parser);
    }
    if (parser->current.type == TOK_NEWLINE) advance(parser);
}

static void synchronize(Parser *parser) {
    parser->panic_mode = 0;
    while (parser->current.type != TOK_EOF) {
        if (parser->current.type == TOK_NEWLINE) {
            advance(parser);
            return;
        }
        switch (parser->current.type) {
            case TOK_ALG:
            case TOK_NACH:
            case TOK_KON:
            case TOK_ESLI:
            case TOK_NC:
            case TOK_VVOD:
            case TOK_VYVOD:
                return;
            default:
                advance(parser);
        }
    }
}

/* ===== Прототипы ===== */
static ASTNode *parse_expression(Parser *parser);
static ASTNode *parse_statement(Parser *parser);
static KomirType parse_type(Parser *parser);

/* ===== Парсинг выражений (Pratt-подобный рекурсивный спуск) ===== */

static ASTNode *parse_primary(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;

    /* Целое число */
    if (match(parser, TOK_INT_LIT)) {
        return ast_new_int_lit(parser->previous.value.int_val, line, col);
    }

    /* Вещественное число */
    if (match(parser, TOK_FLOAT_LIT)) {
        return ast_new_float_lit(parser->previous.value.float_val, line, col);
    }

    /* Строковый литерал */
    if (match(parser, TOK_STRING_LIT)) {
        /* Убрать кавычки */
        int len = parser->previous.length - 2;
        char *val = malloc(len + 1);
        memcpy(val, parser->previous.start + 1, len);
        val[len] = '\0';
        ASTNode *node = ast_new_string_lit(val, line, col);
        free(val);
        return node;
    }

    /* Символьный литерал */
    if (match(parser, TOK_CHAR_LIT)) {
        char c = parser->previous.start[1];
        if (c == '\\' && parser->previous.length > 3) {
            switch (parser->previous.start[2]) {
                case 'n': c = '\n'; break;
                case 't': c = '\t'; break;
                case '\\': c = '\\'; break;
                case '\'': c = '\''; break;
                default: c = parser->previous.start[2];
            }
        }
        return ast_new_char_lit(c, line, col);
    }

    /* Логические литералы */
    if (match(parser, TOK_DA)) {
        return ast_new_bool_lit(1, line, col);
    }
    if (match(parser, TOK_NET)) {
        return ast_new_bool_lit(0, line, col);
    }

    /* Идентификатор (переменная, вызов функции, доступ к массиву) */
    if (match(parser, TOK_IDENT)) {
        char *name = token_to_string(&parser->previous);

        /* Вызов функции */
        if (check(parser, TOK_LPAREN)) {
            advance(parser); /* consume '(' */
            ASTNode *call = ast_new_call(name, line, col);
            free(name);

            if (!check(parser, TOK_RPAREN)) {
                node_list_push(&call->data.call.args, parse_expression(parser));
                while (match(parser, TOK_COMMA)) {
                    node_list_push(&call->data.call.args, parse_expression(parser));
                }
            }
            consume(parser, TOK_RPAREN, "ожидалась ')'");
            return call;
        }

        /* Доступ к массиву */
        if (check(parser, TOK_LBRACKET)) {
            advance(parser); /* consume '[' */
            ASTNode *index = parse_expression(parser);
            consume(parser, TOK_RBRACKET, "ожидалась ']'");
            ASTNode *node = ast_new_array_access(name, index, line, col);
            free(name);
            return node;
        }

        /* Просто переменная */
        ASTNode *node = ast_new_ident(name, line, col);
        free(name);
        return node;
    }

    /* Скобки */
    if (match(parser, TOK_LPAREN)) {
        ASTNode *expr = parse_expression(parser);
        consume(parser, TOK_RPAREN, "ожидалась ')'");
        return expr;
    }

    parser_error(parser, "ожидалось выражение");
    return ast_new_int_lit(0, line, col);
}

static ASTNode *parse_unary(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;

    if (match(parser, TOK_MINUS)) {
        ASTNode *operand = parse_unary(parser);
        return ast_new_unary(OP_NEG, operand, line, col);
    }
    if (match(parser, TOK_PLUS)) {
        return parse_unary(parser);
    }
    if (match(parser, TOK_NE)) {
        ASTNode *operand = parse_unary(parser);
        return ast_new_unary(OP_NOT, operand, line, col);
    }
    return parse_primary(parser);
}

static ASTNode *parse_power(Parser *parser) {
    ASTNode *left = parse_unary(parser);

    while (match(parser, TOK_POWER)) {
        int line = parser->previous.line;
        int col = parser->previous.col;
        ASTNode *right = parse_unary(parser);
        left = ast_new_binary(OP_POWER, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_multiplication(Parser *parser) {
    ASTNode *left = parse_power(parser);

    while (check(parser, TOK_STAR) || check(parser, TOK_SLASH) ||
           check(parser, TOK_DIV) || check(parser, TOK_MOD)) {
        int line = parser->current.line;
        int col = parser->current.col;
        BinaryOp op;
        if (match(parser, TOK_STAR)) op = OP_MUL;
        else if (match(parser, TOK_SLASH)) op = OP_DIV;
        else if (match(parser, TOK_DIV)) op = OP_IDIV;
        else { advance(parser); op = OP_MOD; }

        ASTNode *right = parse_power(parser);
        left = ast_new_binary(op, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_addition(Parser *parser) {
    ASTNode *left = parse_multiplication(parser);

    while (check(parser, TOK_PLUS) || check(parser, TOK_MINUS)) {
        int line = parser->current.line;
        int col = parser->current.col;
        BinaryOp op;
        if (match(parser, TOK_PLUS)) op = OP_ADD;
        else { advance(parser); op = OP_SUB; }

        ASTNode *right = parse_multiplication(parser);
        left = ast_new_binary(op, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_comparison(Parser *parser) {
    ASTNode *left = parse_addition(parser);

    if (check(parser, TOK_EQ) || check(parser, TOK_NEQ) ||
        check(parser, TOK_LT) || check(parser, TOK_GT) ||
        check(parser, TOK_LE) || check(parser, TOK_GE)) {
        int line = parser->current.line;
        int col = parser->current.col;
        BinaryOp op;
        if (match(parser, TOK_EQ)) op = OP_EQ;
        else if (match(parser, TOK_NEQ)) op = OP_NEQ;
        else if (match(parser, TOK_LT)) op = OP_LT;
        else if (match(parser, TOK_GT)) op = OP_GT;
        else if (match(parser, TOK_LE)) op = OP_LE;
        else { advance(parser); op = OP_GE; }

        ASTNode *right = parse_addition(parser);
        left = ast_new_binary(op, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_logic_not(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    if (match(parser, TOK_NE)) {
        ASTNode *operand = parse_comparison(parser);
        return ast_new_unary(OP_NOT, operand, line, col);
    }
    return parse_comparison(parser);
}

static ASTNode *parse_logic_and(Parser *parser) {
    ASTNode *left = parse_logic_not(parser);

    while (match(parser, TOK_I)) {
        int line = parser->previous.line;
        int col = parser->previous.col;
        ASTNode *right = parse_logic_not(parser);
        left = ast_new_binary(OP_AND, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_logic_or(Parser *parser) {
    ASTNode *left = parse_logic_and(parser);

    while (match(parser, TOK_ILI)) {
        int line = parser->previous.line;
        int col = parser->previous.col;
        ASTNode *right = parse_logic_and(parser);
        left = ast_new_binary(OP_OR, left, right, line, col);
    }
    return left;
}

static ASTNode *parse_expression(Parser *parser) {
    return parse_logic_or(parser);
}

/* ===== Парсинг типов ===== */

static int is_type_token(TokenType type) {
    return type == TOK_CEL || type == TOK_VESH ||
           type == TOK_LOG || type == TOK_SIM || type == TOK_LIT;
}

static KomirType parse_type(Parser *parser) {
    if (match(parser, TOK_CEL))  return TYPE_INT;
    if (match(parser, TOK_VESH)) return TYPE_FLOAT;
    if (match(parser, TOK_LOG))  return TYPE_BOOL;
    if (match(parser, TOK_SIM))  return TYPE_CHAR;
    if (match(parser, TOK_LIT))  return TYPE_STRING;
    parser_error(parser, "ожидался тип");
    return TYPE_INT;
}

/* ===== Парсинг объявлений переменных ===== */

static ASTNode *parse_var_decl(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    KomirType type = parse_type(parser);

    ASTNode *decl = ast_new_var_decl(type, line, col);

    /* Выделяем место для имён и инициализаторов */
    int capacity = 4;
    decl->data.var_decl.names = malloc(sizeof(char *) * capacity);
    decl->data.var_decl.init_exprs = calloc(capacity, sizeof(ASTNode *));

    do {
        if (decl->data.var_decl.name_count >= capacity) {
            capacity *= 2;
            decl->data.var_decl.names = realloc(decl->data.var_decl.names, sizeof(char *) * capacity);
            decl->data.var_decl.init_exprs = realloc(decl->data.var_decl.init_exprs, sizeof(ASTNode *) * capacity);
            for (int i = decl->data.var_decl.name_count; i < capacity; i++) {
                decl->data.var_decl.init_exprs[i] = NULL;
            }
        }

        consume(parser, TOK_IDENT, "ожидалось имя переменной");
        char *name = token_to_string(&parser->previous);
        int idx = decl->data.var_decl.name_count;
        decl->data.var_decl.names[idx] = name;

        if (match(parser, TOK_ASSIGN)) {
            decl->data.var_decl.init_exprs[idx] = parse_expression(parser);
        }

        decl->data.var_decl.name_count++;
    } while (match(parser, TOK_COMMA));

    return decl;
}

/* ===== Парсинг операторов ===== */

static ASTNode *parse_if_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_ESLI, "ожидалось 'если'");

    ASTNode *condition = parse_expression(parser);
    ASTNode *node = ast_new_if(condition, line, col);

    consume(parser, TOK_TO, "ожидалось 'то'");
    skip_newlines(parser);

    /* Тело then */
    while (!check(parser, TOK_INACHE) && !check(parser, TOK_VSE) && !check(parser, TOK_EOF)) {
        skip_newlines(parser);
        if (check(parser, TOK_INACHE) || check(parser, TOK_VSE) || check(parser, TOK_EOF)) break;
        ASTNode *stmt = parse_statement(parser);
        if (stmt) node_list_push(&node->data.if_stmt.then_body, stmt);
    }

    /* Тело else */
    if (match(parser, TOK_INACHE)) {
        node->data.if_stmt.has_else = 1;
        skip_newlines(parser);
        while (!check(parser, TOK_VSE) && !check(parser, TOK_EOF)) {
            skip_newlines(parser);
            if (check(parser, TOK_VSE) || check(parser, TOK_EOF)) break;
            ASTNode *stmt = parse_statement(parser);
            if (stmt) node_list_push(&node->data.if_stmt.else_body, stmt);
        }
    }

    consume(parser, TOK_VSE, "ожидалось 'все'");
    return node;
}

static ASTNode *parse_while_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_NC, "ожидалось 'нц'");
    consume(parser, TOK_POKA, "ожидалось 'пока'");

    ASTNode *condition = parse_expression(parser);
    ASTNode *node = ast_new_while(condition, line, col);
    skip_newlines(parser);

    while (!check(parser, TOK_KC) && !check(parser, TOK_EOF)) {
        skip_newlines(parser);
        if (check(parser, TOK_KC) || check(parser, TOK_EOF)) break;
        ASTNode *stmt = parse_statement(parser);
        if (stmt) node_list_push(&node->data.while_stmt.body, stmt);
    }

    consume(parser, TOK_KC, "ожидалось 'кц'");
    return node;
}

static ASTNode *parse_for_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_NC, "ожидалось 'нц'");
    consume(parser, TOK_DLA, "ожидалось 'для'");

    consume(parser, TOK_IDENT, "ожидалось имя переменной цикла");
    char *var_name = token_to_string(&parser->previous);

    consume(parser, TOK_OT, "ожидалось 'от'");
    ASTNode *from = parse_expression(parser);

    consume(parser, TOK_DO, "ожидалось 'до'");
    ASTNode *to = parse_expression(parser);

    ASTNode *step = NULL;
    if (match(parser, TOK_SHAG)) {
        step = parse_expression(parser);
    }

    ASTNode *node = ast_new_for(var_name, from, to, step, line, col);
    free(var_name);
    skip_newlines(parser);

    while (!check(parser, TOK_KC) && !check(parser, TOK_EOF)) {
        skip_newlines(parser);
        if (check(parser, TOK_KC) || check(parser, TOK_EOF)) break;
        ASTNode *stmt = parse_statement(parser);
        if (stmt) node_list_push(&node->data.for_stmt.body, stmt);
    }

    consume(parser, TOK_KC, "ожидалось 'кц'");
    return node;
}

static ASTNode *parse_input_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_VVOD, "ожидалось 'ввод'");

    ASTNode *node = ast_new_input(line, col);
    int capacity = 4;
    node->data.input.var_names = malloc(sizeof(char *) * capacity);

    do {
        consume(parser, TOK_IDENT, "ожидалось имя переменной для ввода");
        char *name = token_to_string(&parser->previous);
        if (node->data.input.var_count >= capacity) {
            capacity *= 2;
            node->data.input.var_names = realloc(node->data.input.var_names, sizeof(char *) * capacity);
        }
        node->data.input.var_names[node->data.input.var_count++] = name;
    } while (match(parser, TOK_COMMA));

    return node;
}

static ASTNode *parse_output_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_VYVOD, "ожидалось 'вывод'");

    ASTNode *node = ast_new_output(line, col);

    node_list_push(&node->data.output.exprs, parse_expression(parser));
    while (match(parser, TOK_COMMA)) {
        node_list_push(&node->data.output.exprs, parse_expression(parser));
    }

    return node;
}

static ASTNode *parse_return_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_ZNACH, "ожидалось 'знач'");
    consume(parser, TOK_ASSIGN, "ожидалось ':='");
    ASTNode *value = parse_expression(parser);
    return ast_new_return(value, line, col);
}

static ASTNode *parse_assert_stmt(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_UTV, "ожидалось 'утв'");
    ASTNode *condition = parse_expression(parser);
    return ast_new_assert(condition, line, col);
}

static ASTNode *parse_statement(Parser *parser) {
    skip_newlines(parser);
    if (parser->current.type == TOK_EOF) return NULL;

    /* Объявления переменных */
    if (is_type_token(parser->current.type)) {
        ASTNode *decl = parse_var_decl(parser);
        expect_newline_or_eof(parser);
        return decl;
    }

    /* если */
    if (check(parser, TOK_ESLI)) {
        ASTNode *stmt = parse_if_stmt(parser);
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* нц (цикл) */
    if (check(parser, TOK_NC)) {
        /* Определяем тип цикла: «нц пока» или «нц для» */
        /* Сохраняем состояние лексера для peek */
        Lexer saved = *parser->lexer;
        Token saved_current = parser->current;
        Token saved_prev = parser->previous;

        advance(parser); /* consume нц */
        ASTNode *stmt;
        if (check(parser, TOK_POKA)) {
            /* Восстанавливаем и парсим цикл пока */
            *parser->lexer = saved;
            parser->current = saved_current;
            parser->previous = saved_prev;
            stmt = parse_while_stmt(parser);
        } else if (check(parser, TOK_DLA)) {
            /* Восстанавливаем и парсим цикл для */
            *parser->lexer = saved;
            parser->current = saved_current;
            parser->previous = saved_prev;
            stmt = parse_for_stmt(parser);
        } else {
            parser_error(parser, "после 'нц' ожидалось 'пока' или 'для'");
            synchronize(parser);
            return NULL;
        }
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* ввод */
    if (check(parser, TOK_VVOD)) {
        ASTNode *stmt = parse_input_stmt(parser);
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* вывод */
    if (check(parser, TOK_VYVOD)) {
        ASTNode *stmt = parse_output_stmt(parser);
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* знач := ... */
    if (check(parser, TOK_ZNACH)) {
        ASTNode *stmt = parse_return_stmt(parser);
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* утв */
    if (check(parser, TOK_UTV)) {
        ASTNode *stmt = parse_assert_stmt(parser);
        expect_newline_or_eof(parser);
        return stmt;
    }

    /* Присваивание или вызов: идентификатор ... */
    if (check(parser, TOK_IDENT)) {
        int line = parser->current.line;
        int col = parser->current.col;
        advance(parser); /* consume identifier */
        char *name = token_to_string(&parser->previous);

        if (match(parser, TOK_ASSIGN)) {
            /* присваивание: идентификатор := выр */
            ASTNode *target = ast_new_ident(name, line, col);
            free(name);
            ASTNode *value = parse_expression(parser);
            ASTNode *stmt = ast_new_assign(target, value, line, col);
            expect_newline_or_eof(parser);
            return stmt;
        }

        if (check(parser, TOK_LBRACKET)) {
            /* доступ к массиву: идент[выр] := выр */
            advance(parser); /* consume '[' */
            ASTNode *index = parse_expression(parser);
            consume(parser, TOK_RBRACKET, "ожидалась ']'");
            consume(parser, TOK_ASSIGN, "ожидалось ':=' для присваивания элементу массива");
            ASTNode *target = ast_new_array_access(name, index, line, col);
            free(name);
            ASTNode *value = parse_expression(parser);
            ASTNode *stmt = ast_new_assign(target, value, line, col);
            expect_newline_or_eof(parser);
            return stmt;
        }

        if (check(parser, TOK_LPAREN)) {
            /* вызов функции как оператор */
            advance(parser); /* consume '(' */
            ASTNode *call = ast_new_call(name, line, col);
            free(name);
            if (!check(parser, TOK_RPAREN)) {
                node_list_push(&call->data.call.args, parse_expression(parser));
                while (match(parser, TOK_COMMA)) {
                    node_list_push(&call->data.call.args, parse_expression(parser));
                }
            }
            consume(parser, TOK_RPAREN, "ожидалась ')'");
            expect_newline_or_eof(parser);
            return call;
        }

        /* Просто идентификатор на строке - ошибка */
        parser_error(parser, "неожиданный идентификатор");
        free(name);
        synchronize(parser);
        return NULL;
    }

    parser_error(parser, "неожиданный оператор");
    synchronize(parser);
    return NULL;
}

/* ===== Парсинг алгоритма ===== */

static ASTNode *parse_algorithm(Parser *parser) {
    int line = parser->current.line;
    int col = parser->current.col;
    consume(parser, TOK_ALG, "ожидалось 'алг'");

    /* Необязательный тип возврата */
    KomirType return_type = TYPE_VOID;
    if (is_type_token(parser->current.type)) {
        return_type = parse_type(parser);
    }

    /* Имя алгоритма */
    consume(parser, TOK_IDENT, "ожидалось имя алгоритма");
    char *name = token_to_string(&parser->previous);

    ASTNode *alg = ast_new_algorithm(name, return_type, line, col);
    free(name);

    /* Параметры (необязательно) */
    if (match(parser, TOK_LPAREN)) {
        if (!check(parser, TOK_RPAREN)) {
            do {
                ParamMode mode = PARAM_ARG;
                if (match(parser, TOK_ARG)) mode = PARAM_ARG;
                else if (match(parser, TOK_REZ)) mode = PARAM_RES;
                else if (match(parser, TOK_ARGREZ)) mode = PARAM_ARGRES;

                KomirType ptype = parse_type(parser);
                consume(parser, TOK_IDENT, "ожидалось имя параметра");
                char *pname = token_to_string(&parser->previous);

                ASTNode *param = ast_new_param(pname, ptype, mode, parser->previous.line, parser->previous.col);
                node_list_push(&alg->data.algorithm.params, param);
                free(pname);
            } while (match(parser, TOK_COMMA));
        }
        consume(parser, TOK_RPAREN, "ожидалась ')'");
    }

    skip_newlines(parser);
    consume(parser, TOK_NACH, "ожидалось 'нач'");
    skip_newlines(parser);

    /* Тело алгоритма */
    while (!check(parser, TOK_KON) && !check(parser, TOK_EOF)) {
        skip_newlines(parser);
        if (check(parser, TOK_KON) || check(parser, TOK_EOF)) break;
        ASTNode *stmt = parse_statement(parser);
        if (stmt) {
            node_list_push(&alg->data.algorithm.body, stmt);
        }
        if (parser->panic_mode) {
            synchronize(parser);
        }
    }

    consume(parser, TOK_KON, "ожидалось 'кон'");
    return alg;
}

/* ===== Публичные функции ===== */

void parser_init(Parser *parser, Lexer *lexer, const char *filename) {
    parser->lexer = lexer;
    parser->had_error = 0;
    parser->panic_mode = 0;
    parser->filename = filename;
    advance(parser);
}

ASTNode *parser_parse(Parser *parser) {
    ASTNode *program = ast_new_program();
    skip_newlines(parser);

    while (!check(parser, TOK_EOF)) {
        skip_newlines(parser);
        if (check(parser, TOK_EOF)) break;

        if (check(parser, TOK_ALG)) {
            ASTNode *alg = parse_algorithm(parser);
            if (alg) {
                node_list_push(&program->data.program.algorithms, alg);
            }
        } else {
            parser_error(parser, "ожидалось 'алг' для определения алгоритма");
            synchronize(parser);
        }
        skip_newlines(parser);
    }

    return program;
}

int parser_had_error(Parser *parser) {
    return parser->had_error;
}
