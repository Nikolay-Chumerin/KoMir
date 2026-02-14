#ifndef KOMIR_PARSER_H
#define KOMIR_PARSER_H

#include "lexer.h"
#include "ast.h"

/* ===== Парсер ===== */
typedef struct {
    Lexer *lexer;
    Token current;
    Token previous;
    int had_error;
    int panic_mode;
    const char *filename;
} Parser;

/* Инициализация парсера */
void parser_init(Parser *parser, Lexer *lexer, const char *filename);

/* Разбор программы — возвращает корневой узел AST */
ASTNode *parser_parse(Parser *parser);

/* Была ли ошибка при разборе */
int parser_had_error(Parser *parser);

#endif /* KOMIR_PARSER_H */
