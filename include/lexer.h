#ifndef KOMIR_LEXER_H
#define KOMIR_LEXER_H

#include <stddef.h>
#include <stdint.h>

/* ===== Типы токенов ===== */
typedef enum {
    /* Специальные */
    TOK_EOF = 0,
    TOK_ERROR,

    /* Литералы */
    TOK_INT_LIT,        /* целое число */
    TOK_FLOAT_LIT,      /* вещественное число */
    TOK_STRING_LIT,     /* строковый литерал "..." */
    TOK_CHAR_LIT,       /* символьный литерал '.' */
    TOK_IDENT,          /* идентификатор */

    /* Ключевые слова */
    TOK_ALG,            /* алг */
    TOK_NACH,           /* нач */
    TOK_KON,            /* кон */
    TOK_CEL,            /* цел */
    TOK_VESH,           /* вещ */
    TOK_LOG,            /* лог */
    TOK_SIM,            /* сим */
    TOK_LIT,            /* лит */
    TOK_ARG,            /* арг */
    TOK_REZ,            /* рез */
    TOK_ARGREZ,         /* аргрез */
    TOK_ESLI,           /* если */
    TOK_TO,             /* то */
    TOK_INACHE,         /* иначе */
    TOK_VSE,            /* все */
    TOK_NC,             /* нц */
    TOK_KC,             /* кц */
    TOK_POKA,           /* пока */
    TOK_DLA,            /* для */
    TOK_OT,             /* от */
    TOK_DO,             /* до */
    TOK_SHAG,           /* шаг */
    TOK_VVOD,           /* ввод */
    TOK_VYVOD,          /* вывод */
    TOK_ZNACH,          /* знач */
    TOK_UTV,            /* утв */
    TOK_I,              /* и */
    TOK_ILI,            /* или */
    TOK_NE,             /* не */
    TOK_DA,             /* да */
    TOK_NET,            /* нет */
    TOK_DIV,            /* div */
    TOK_MOD,            /* mod */

    /* Операторы и знаки */
    TOK_ASSIGN,         /* := */
    TOK_PLUS,           /* + */
    TOK_MINUS,          /* - */
    TOK_STAR,           /* * */
    TOK_SLASH,          /* / */
    TOK_POWER,          /* ** */
    TOK_EQ,             /* = */
    TOK_NEQ,            /* <> */
    TOK_LT,             /* < */
    TOK_GT,             /* > */
    TOK_LE,             /* <= */
    TOK_GE,             /* >= */
    TOK_LPAREN,         /* ( */
    TOK_RPAREN,         /* ) */
    TOK_LBRACKET,       /* [ */
    TOK_RBRACKET,       /* ] */
    TOK_COMMA,          /* , */
    TOK_COLON,          /* : */
    TOK_NEWLINE,        /* конец строки */

    TOK_COUNT
} TokenType;

/* ===== Токен ===== */
typedef struct {
    TokenType type;
    const char *start;    /* указатель на начало токена в исходнике */
    int length;           /* длина токена в байтах */
    int line;             /* номер строки (1-based) */
    int col;              /* номер столбца (1-based) */

    /* значения литералов */
    union {
        int64_t int_val;
        double float_val;
    } value;
} Token;

/* ===== Лексер ===== */
typedef struct {
    const char *source;    /* исходный текст (UTF-8) */
    const char *current;   /* текущая позиция */
    int line;
    int col;
    const char *filename;
} Lexer;

/* Инициализация лексера */
void lexer_init(Lexer *lexer, const char *source, const char *filename);

/* Получить следующий токен */
Token lexer_next_token(Lexer *lexer);

/* Посмотреть следующий токен без продвижения */
Token lexer_peek_token(Lexer *lexer);

/* Получить имя типа токена (для отладки) */
const char *token_type_name(TokenType type);

/* ===== UTF-8 утилиты ===== */

/* Декодирование одного кодпоинта UTF-8, возвращает число прочитанных байт */
int utf8_decode(const char *s, uint32_t *codepoint);

/* Проверка: является ли кодпоинт кириллической буквой */
int is_cyrillic_letter(uint32_t cp);

/* Проверка: является ли кодпоинт буквой (кириллица + латиница) */
int is_letter(uint32_t cp);

/* Проверка: является ли кодпоинт цифрой */
int is_digit_char(uint32_t cp);

#endif /* KOMIR_LEXER_H */
