#include "lexer.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>

/* ===== UTF-8 утилиты ===== */

int utf8_decode(const char *s, uint32_t *codepoint) {
    const unsigned char *p = (const unsigned char *)s;
    if (p[0] < 0x80) {
        *codepoint = p[0];
        return 1;
    } else if ((p[0] & 0xE0) == 0xC0) {
        *codepoint = ((uint32_t)(p[0] & 0x1F) << 6) |
                     ((uint32_t)(p[1] & 0x3F));
        return 2;
    } else if ((p[0] & 0xF0) == 0xE0) {
        *codepoint = ((uint32_t)(p[0] & 0x0F) << 12) |
                     ((uint32_t)(p[1] & 0x3F) << 6) |
                     ((uint32_t)(p[2] & 0x3F));
        return 3;
    } else if ((p[0] & 0xF8) == 0xF0) {
        *codepoint = ((uint32_t)(p[0] & 0x07) << 18) |
                     ((uint32_t)(p[1] & 0x3F) << 12) |
                     ((uint32_t)(p[2] & 0x3F) << 6) |
                     ((uint32_t)(p[3] & 0x3F));
        return 4;
    }
    *codepoint = 0xFFFD;
    return 1;
}

int is_cyrillic_letter(uint32_t cp) {
    /* Кириллица: U+0400–U+04FF */
    return (cp >= 0x0410 && cp <= 0x044F) ||  /* А-Яа-я */
           cp == 0x0401 || cp == 0x0451 ||     /* Ёё */
           (cp >= 0x0400 && cp <= 0x04FF);     /* расширенная кириллица */
}

int is_letter(uint32_t cp) {
    return is_cyrillic_letter(cp) ||
           (cp >= 'a' && cp <= 'z') ||
           (cp >= 'A' && cp <= 'Z') ||
           cp == '_';
}

int is_digit_char(uint32_t cp) {
    return cp >= '0' && cp <= '9';
}

static int is_ident_char(uint32_t cp) {
    return is_letter(cp) || is_digit_char(cp);
}

/* ===== Таблица ключевых слов ===== */

typedef struct {
    const char *keyword;
    TokenType type;
} KeywordEntry;

static const KeywordEntry keywords[] = {
    {"алг",    TOK_ALG},
    {"нач",    TOK_NACH},
    {"кон",    TOK_KON},
    {"цел",    TOK_CEL},
    {"вещ",    TOK_VESH},
    {"лог",    TOK_LOG},
    {"сим",    TOK_SIM},
    {"лит",    TOK_LIT},
    {"арг",    TOK_ARG},
    {"рез",    TOK_REZ},
    {"аргрез", TOK_ARGREZ},
    {"если",   TOK_ESLI},
    {"то",     TOK_TO},
    {"иначе",  TOK_INACHE},
    {"все",    TOK_VSE},
    {"нц",     TOK_NC},
    {"кц",     TOK_KC},
    {"пока",   TOK_POKA},
    {"для",    TOK_DLA},
    {"от",     TOK_OT},
    {"до",     TOK_DO},
    {"шаг",    TOK_SHAG},
    {"ввод",   TOK_VVOD},
    {"вывод",  TOK_VYVOD},
    {"знач",   TOK_ZNACH},
    {"утв",    TOK_UTV},
    {"и",      TOK_I},
    {"или",    TOK_ILI},
    {"не",     TOK_NE},
    {"да",     TOK_DA},
    {"нет",    TOK_NET},
    {"div",    TOK_DIV},
    {"mod",    TOK_MOD},
    {NULL,     TOK_EOF},
};

static TokenType lookup_keyword(const char *start, int length) {
    for (int i = 0; keywords[i].keyword != NULL; i++) {
        int kw_len = (int)strlen(keywords[i].keyword);
        if (kw_len == length && memcmp(start, keywords[i].keyword, length) == 0) {
            return keywords[i].type;
        }
    }
    return TOK_IDENT;
}

/* ===== Лексер ===== */

void lexer_init(Lexer *lexer, const char *source, const char *filename) {
    lexer->source = source;
    lexer->current = source;
    lexer->line = 1;
    lexer->col = 1;
    lexer->filename = filename;
}

static Token make_token(Lexer *lexer, TokenType type, const char *start, int length, int line, int col) {
    (void)lexer;
    Token tok;
    tok.type = type;
    tok.start = start;
    tok.length = length;
    tok.line = line;
    tok.col = col;
    tok.value.int_val = 0;
    return tok;
}

static Token error_token(Lexer *lexer, const char *message) {
    Token tok;
    tok.type = TOK_ERROR;
    tok.start = message;
    tok.length = (int)strlen(message);
    tok.line = lexer->line;
    tok.col = lexer->col;
    tok.value.int_val = 0;
    return tok;
}

static char peek(Lexer *lexer) {
    return *lexer->current;
}

static char peek_next(Lexer *lexer) {
    if (*lexer->current == '\0') return '\0';
    return lexer->current[1];
}

static char advance_char(Lexer *lexer) {
    char c = *lexer->current;
    lexer->current++;
    lexer->col++;
    return c;
}

static int match_char(Lexer *lexer, char expected) {
    if (*lexer->current == '\0') return 0;
    if (*lexer->current != expected) return 0;
    lexer->current++;
    lexer->col++;
    return 1;
}

static void skip_whitespace(Lexer *lexer) {
    for (;;) {
        char c = peek(lexer);
        if (c == ' ' || c == '\t' || c == '\r') {
            advance_char(lexer);
        } else {
            return;
        }
    }
}

static void skip_comment(Lexer *lexer) {
    /* Комментарий от | до конца строки */
    while (peek(lexer) != '\n' && peek(lexer) != '\0') {
        advance_char(lexer);
    }
}

static Token scan_number(Lexer *lexer) {
    const char *start = lexer->current;
    int line = lexer->line;
    int col = lexer->col;
    int is_float = 0;

    while (isdigit((unsigned char)peek(lexer))) {
        advance_char(lexer);
    }

    if (peek(lexer) == '.' && isdigit((unsigned char)peek_next(lexer))) {
        is_float = 1;
        advance_char(lexer); /* consume '.' */
        while (isdigit((unsigned char)peek(lexer))) {
            advance_char(lexer);
        }
    }

    int length = (int)(lexer->current - start);
    Token tok = make_token(lexer, is_float ? TOK_FLOAT_LIT : TOK_INT_LIT, start, length, line, col);

    if (is_float) {
        tok.value.float_val = strtod(start, NULL);
    } else {
        tok.value.int_val = strtoll(start, NULL, 10);
    }

    return tok;
}

static Token scan_string(Lexer *lexer) {
    int line = lexer->line;
    int col = lexer->col;
    const char *start = lexer->current;
    advance_char(lexer); /* skip opening " */

    while (peek(lexer) != '"' && peek(lexer) != '\0' && peek(lexer) != '\n') {
        if (peek(lexer) == '\\') {
            advance_char(lexer); /* skip escape char */
        }
        advance_char(lexer);
    }

    if (peek(lexer) != '"') {
        return error_token(lexer, "Незавершённая строка");
    }
    advance_char(lexer); /* skip closing " */

    int length = (int)(lexer->current - start);
    return make_token(lexer, TOK_STRING_LIT, start, length, line, col);
}

static Token scan_char_literal(Lexer *lexer) {
    int line = lexer->line;
    int col = lexer->col;
    const char *start = lexer->current;
    advance_char(lexer); /* skip opening ' */

    if (peek(lexer) == '\\') {
        advance_char(lexer);
    }
    advance_char(lexer);

    if (peek(lexer) != '\'') {
        return error_token(lexer, "Незавершённый символьный литерал");
    }
    advance_char(lexer); /* skip closing ' */

    int length = (int)(lexer->current - start);
    return make_token(lexer, TOK_CHAR_LIT, start, length, line, col);
}

static Token scan_identifier(Lexer *lexer) {
    const char *start = lexer->current;
    int line = lexer->line;
    int col = lexer->col;

    /* Прочитать первый символ (уже проверен) */
    uint32_t cp;
    int bytes = utf8_decode(lexer->current, &cp);
    lexer->current += bytes;
    lexer->col++;

    /* Продолжить чтение идентификатора */
    while (*lexer->current != '\0') {
        bytes = utf8_decode(lexer->current, &cp);
        if (!is_ident_char(cp)) break;
        lexer->current += bytes;
        lexer->col++;
    }

    int length = (int)(lexer->current - start);
    TokenType type = lookup_keyword(start, length);
    return make_token(lexer, type, start, length, line, col);
}

Token lexer_next_token(Lexer *lexer) {
    skip_whitespace(lexer);

    if (*lexer->current == '\0') {
        return make_token(lexer, TOK_EOF, lexer->current, 0, lexer->line, lexer->col);
    }

    /* Перевод строки */
    if (peek(lexer) == '\n') {
        int line = lexer->line;
        int col = lexer->col;
        const char *start = lexer->current;
        advance_char(lexer);
        lexer->line++;
        lexer->col = 1;
        return make_token(lexer, TOK_NEWLINE, start, 1, line, col);
    }

    /* Комментарий */
    if (peek(lexer) == '|') {
        skip_comment(lexer);
        return lexer_next_token(lexer);
    }

    /* Числа */
    if (isdigit((unsigned char)peek(lexer))) {
        return scan_number(lexer);
    }

    /* Строковые литералы */
    if (peek(lexer) == '"') {
        return scan_string(lexer);
    }

    /* Символьные литералы */
    if (peek(lexer) == '\'') {
        return scan_char_literal(lexer);
    }

    /* Проверка на идентификатор/ключевое слово (UTF-8) */
    {
        uint32_t cp;
        utf8_decode(lexer->current, &cp);
        if (is_letter(cp)) {
            return scan_identifier(lexer);
        }
    }

    /* Операторы и знаки */
    int line = lexer->line;
    int col = lexer->col;
    const char *start = lexer->current;
    char c = advance_char(lexer);

    switch (c) {
        case '+': return make_token(lexer, TOK_PLUS, start, 1, line, col);
        case '-': return make_token(lexer, TOK_MINUS, start, 1, line, col);
        case '*':
            if (match_char(lexer, '*'))
                return make_token(lexer, TOK_POWER, start, 2, line, col);
            return make_token(lexer, TOK_STAR, start, 1, line, col);
        case '/': return make_token(lexer, TOK_SLASH, start, 1, line, col);
        case '=': return make_token(lexer, TOK_EQ, start, 1, line, col);
        case '<':
            if (match_char(lexer, '>'))
                return make_token(lexer, TOK_NEQ, start, 2, line, col);
            if (match_char(lexer, '='))
                return make_token(lexer, TOK_LE, start, 2, line, col);
            return make_token(lexer, TOK_LT, start, 1, line, col);
        case '>':
            if (match_char(lexer, '='))
                return make_token(lexer, TOK_GE, start, 2, line, col);
            return make_token(lexer, TOK_GT, start, 1, line, col);
        case ':':
            if (match_char(lexer, '='))
                return make_token(lexer, TOK_ASSIGN, start, 2, line, col);
            return make_token(lexer, TOK_COLON, start, 1, line, col);
        case '(': return make_token(lexer, TOK_LPAREN, start, 1, line, col);
        case ')': return make_token(lexer, TOK_RPAREN, start, 1, line, col);
        case '[': return make_token(lexer, TOK_LBRACKET, start, 1, line, col);
        case ']': return make_token(lexer, TOK_RBRACKET, start, 1, line, col);
        case ',': return make_token(lexer, TOK_COMMA, start, 1, line, col);
    }

    return error_token(lexer, "Неожиданный символ");
}

Token lexer_peek_token(Lexer *lexer) {
    /* Сохранить состояние */
    const char *saved_current = lexer->current;
    int saved_line = lexer->line;
    int saved_col = lexer->col;

    Token tok = lexer_next_token(lexer);

    /* Восстановить состояние */
    lexer->current = saved_current;
    lexer->line = saved_line;
    lexer->col = saved_col;

    return tok;
}

const char *token_type_name(TokenType type) {
    static const char *names[] = {
        [TOK_EOF]        = "EOF",
        [TOK_ERROR]      = "ERROR",
        [TOK_INT_LIT]    = "INT_LIT",
        [TOK_FLOAT_LIT]  = "FLOAT_LIT",
        [TOK_STRING_LIT] = "STRING_LIT",
        [TOK_CHAR_LIT]   = "CHAR_LIT",
        [TOK_IDENT]      = "IDENT",
        [TOK_ALG]        = "алг",
        [TOK_NACH]       = "нач",
        [TOK_KON]        = "кон",
        [TOK_CEL]        = "цел",
        [TOK_VESH]       = "вещ",
        [TOK_LOG]        = "лог",
        [TOK_SIM]        = "сим",
        [TOK_LIT]        = "лит",
        [TOK_ARG]        = "арг",
        [TOK_REZ]        = "рез",
        [TOK_ARGREZ]     = "аргрез",
        [TOK_ESLI]       = "если",
        [TOK_TO]         = "то",
        [TOK_INACHE]     = "иначе",
        [TOK_VSE]        = "все",
        [TOK_NC]         = "нц",
        [TOK_KC]         = "кц",
        [TOK_POKA]       = "пока",
        [TOK_DLA]        = "для",
        [TOK_OT]         = "от",
        [TOK_DO]         = "до",
        [TOK_SHAG]       = "шаг",
        [TOK_VVOD]       = "ввод",
        [TOK_VYVOD]      = "вывод",
        [TOK_ZNACH]      = "знач",
        [TOK_UTV]        = "утв",
        [TOK_I]          = "и",
        [TOK_ILI]        = "или",
        [TOK_NE]         = "не",
        [TOK_DA]         = "да",
        [TOK_NET]        = "нет",
        [TOK_DIV]        = "div",
        [TOK_MOD]        = "mod",
        [TOK_ASSIGN]     = ":=",
        [TOK_PLUS]       = "+",
        [TOK_MINUS]      = "-",
        [TOK_STAR]       = "*",
        [TOK_SLASH]      = "/",
        [TOK_POWER]      = "**",
        [TOK_EQ]         = "=",
        [TOK_NEQ]        = "<>",
        [TOK_LT]         = "<",
        [TOK_GT]         = ">",
        [TOK_LE]         = "<=",
        [TOK_GE]         = ">=",
        [TOK_LPAREN]     = "(",
        [TOK_RPAREN]     = ")",
        [TOK_LBRACKET]   = "[",
        [TOK_RBRACKET]   = "]",
        [TOK_COMMA]      = ",",
        [TOK_COLON]      = ":",
        [TOK_NEWLINE]    = "NEWLINE",
    };
    if (type >= 0 && type < TOK_COUNT) {
        return names[type] ? names[type] : "UNKNOWN";
    }
    return "UNKNOWN";
}
