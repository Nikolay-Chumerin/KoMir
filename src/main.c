/*
 * main.c — CLI для компилятора КоМир (komirc)
 *
 * Использование:
 *   komirc input.km                    # компиляция в исполняемый файл
 *   komirc input.km -o output          # указать имя выходного файла
 *   komirc input.km --emit-ir          # вывести LLVM IR
 *   komirc input.km --emit-asm         # вывести ассемблер
 *   komirc input.km -O2               # оптимизация уровня O2
 *   komirc input.km --target=wasm32   # кросс-компиляция для WebAssembly
 *   komirc input.km --dump-ast        # вывод AST (отладка)
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "lexer.h"
#include "parser.h"
#include "ast.h"
#include "semantic.h"
#include "codegen.h"

/* ===== Чтение файла ===== */

static char *read_file(const char *path) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "Ошибка: не удалось открыть файл '%s'\n", path);
        return NULL;
    }
    fseek(f, 0, SEEK_END);
    long size = ftell(f);
    fseek(f, 0, SEEK_SET);

    char *buf = malloc(size + 1);
    if (!buf) {
        fclose(f);
        return NULL;
    }
    size_t read = fread(buf, 1, size, f);
    buf[read] = '\0';
    fclose(f);
    return buf;
}

/* ===== Вывод справки ===== */

static void print_usage(const char *prog) {
    fprintf(stderr,
        "Компилятор КоМир (komirc) — русскоязычный алгоритмический язык\n"
        "\n"
        "Использование: %s [опции] <файл.km>\n"
        "\n"
        "Опции:\n"
        "  -o <файл>         Имя выходного файла\n"
        "  --emit-ir          Вывести LLVM IR (.ll)\n"
        "  --emit-asm         Вывести ассемблер (.s)\n"
        "  --emit-bc          Вывести LLVM bitcode (.bc)\n"
        "  --emit-obj         Вывести объектный файл (.o)\n"
        "  --dump-ast         Вывести AST (отладка)\n"
        "  --dump-tokens      Вывести список токенов (отладка)\n"
        "  -O0, -O1, -O2, -O3  Уровень оптимизации (по умолчанию O0)\n"
        "  --target=<triple>  Целевая платформа (напр. x86_64-linux-gnu,\n"
        "                     aarch64-linux-gnu, wasm32-unknown-unknown)\n"
        "  -h, --help         Показать справку\n"
        "  -v, --version      Показать версию\n"
        "\n"
        "Примеры:\n"
        "  %s program.km\n"
        "  %s program.km -o program -O2\n"
        "  %s program.km --emit-ir\n"
        "  %s program.km --target=wasm32-unknown-unknown --emit-obj\n"
        , prog, prog, prog, prog, prog);
}

static void print_version(void) {
    printf("komirc 0.1.0 (компилятор КоМир на базе LLVM)\n");
}

/* ===== Дамп токенов ===== */

static void dump_tokens(const char *source, const char *filename) {
    Lexer lexer;
    lexer_init(&lexer, source, filename);

    Token tok;
    do {
        tok = lexer_next_token(&lexer);
        printf("%d:%d\t%-15s\t'%.*s'",
               tok.line, tok.col,
               token_type_name(tok.type),
               tok.length, tok.start);
        if (tok.type == TOK_INT_LIT) {
            printf("\t(= %ld)", (long)tok.value.int_val);
        } else if (tok.type == TOK_FLOAT_LIT) {
            printf("\t(= %g)", tok.value.float_val);
        }
        printf("\n");
    } while (tok.type != TOK_EOF);
}

/* ===== Замена расширения ===== */

static char *replace_extension(const char *path, const char *new_ext) {
    const char *dot = strrchr(path, '.');
    const char *slash = strrchr(path, '/');
    if (dot && (!slash || dot > slash)) {
        size_t base_len = dot - path;
        size_t ext_len = strlen(new_ext);
        char *result = malloc(base_len + ext_len + 1);
        memcpy(result, path, base_len);
        memcpy(result + base_len, new_ext, ext_len + 1);
        return result;
    }
    /* Нет расширения — просто добавить */
    size_t plen = strlen(path);
    size_t elen = strlen(new_ext);
    char *result = malloc(plen + elen + 1);
    memcpy(result, path, plen);
    memcpy(result + plen, new_ext, elen + 1);
    return result;
}

/* ===== main ===== */

int main(int argc, char **argv) {
    if (argc < 2) {
        print_usage(argv[0]);
        return 1;
    }

    const char *input_file = NULL;
    const char *output_file = NULL;
    const char *target_triple = NULL;
    OptLevel opt_level = OPT_O0;
    int emit_ir = 0;
    int emit_asm = 0;
    int emit_bc = 0;
    int emit_obj = 0;
    int dump_ast = 0;
    int dump_tok = 0;

    /* Парсинг аргументов */
    for (int i = 1; i < argc; i++) {
        if (strcmp(argv[i], "-h") == 0 || strcmp(argv[i], "--help") == 0) {
            print_usage(argv[0]);
            return 0;
        }
        if (strcmp(argv[i], "-v") == 0 || strcmp(argv[i], "--version") == 0) {
            print_version();
            return 0;
        }
        if (strcmp(argv[i], "-o") == 0) {
            if (i + 1 >= argc) {
                fprintf(stderr, "Ошибка: после -o ожидается имя файла\n");
                return 1;
            }
            output_file = argv[++i];
            continue;
        }
        if (strcmp(argv[i], "--emit-ir") == 0)     { emit_ir = 1; continue; }
        if (strcmp(argv[i], "--emit-asm") == 0)     { emit_asm = 1; continue; }
        if (strcmp(argv[i], "--emit-bc") == 0)      { emit_bc = 1; continue; }
        if (strcmp(argv[i], "--emit-obj") == 0)     { emit_obj = 1; continue; }
        if (strcmp(argv[i], "--dump-ast") == 0)     { dump_ast = 1; continue; }
        if (strcmp(argv[i], "--dump-tokens") == 0)  { dump_tok = 1; continue; }
        if (strcmp(argv[i], "-O0") == 0)  { opt_level = OPT_O0; continue; }
        if (strcmp(argv[i], "-O1") == 0)  { opt_level = OPT_O1; continue; }
        if (strcmp(argv[i], "-O2") == 0)  { opt_level = OPT_O2; continue; }
        if (strcmp(argv[i], "-O3") == 0)  { opt_level = OPT_O3; continue; }
        if (strncmp(argv[i], "--target=", 9) == 0) {
            target_triple = argv[i] + 9;
            continue;
        }
        if (argv[i][0] == '-') {
            fprintf(stderr, "Неизвестная опция: %s\n", argv[i]);
            return 1;
        }
        input_file = argv[i];
    }

    if (!input_file) {
        fprintf(stderr, "Ошибка: не указан входной файл\n");
        return 1;
    }

    /* Чтение исходного файла */
    char *source = read_file(input_file);
    if (!source) return 1;

    /* Дамп токенов */
    if (dump_tok) {
        dump_tokens(source, input_file);
        free(source);
        return 0;
    }

    /* === Лексический анализ + Парсинг === */
    Lexer lexer;
    lexer_init(&lexer, source, input_file);

    Parser parser;
    parser_init(&parser, &lexer, input_file);

    ASTNode *program = parser_parse(&parser);

    if (parser_had_error(&parser)) {
        fprintf(stderr, "Компиляция прервана из-за синтаксических ошибок\n");
        ast_free(program);
        free(source);
        return 1;
    }

    /* Дамп AST */
    if (dump_ast) {
        ast_print(program, 0);
        ast_free(program);
        free(source);
        return 0;
    }

    /* === Семантический анализ === */
    SemanticAnalyzer sem;
    semantic_init(&sem, input_file);

    if (!semantic_analyze(&sem, program)) {
        fprintf(stderr, "Компиляция прервана: %d семантических ошибок\n",
                semantic_error_count(&sem));
        semantic_free(&sem);
        ast_free(program);
        free(source);
        return 1;
    }
    semantic_free(&sem);

    /* === Генерация кода === */
    Codegen cg;
    if (!codegen_init(&cg, input_file, target_triple)) {
        fprintf(stderr, "Не удалось инициализировать кодогенератор\n");
        ast_free(program);
        free(source);
        return 1;
    }

    if (!codegen_generate(&cg, program)) {
        fprintf(stderr, "Ошибки при генерации кода\n");
        codegen_free(&cg);
        ast_free(program);
        free(source);
        return 1;
    }

    /* Оптимизация */
    if (!codegen_optimize(&cg, opt_level)) {
        fprintf(stderr, "Ошибка при оптимизации\n");
        codegen_free(&cg);
        ast_free(program);
        free(source);
        return 1;
    }

    /* === Вывод результата === */
    int result = 0;

    if (emit_ir) {
        const char *out = output_file ? output_file : NULL;
        char *generated = NULL;
        if (!out) {
            generated = replace_extension(input_file, ".ll");
            out = generated;
        }
        if (!codegen_emit_ir(&cg, out)) result = 1;
        else printf("LLVM IR записан в %s\n", out);
        free(generated);
    } else if (emit_asm) {
        const char *out = output_file ? output_file : NULL;
        char *generated = NULL;
        if (!out) {
            generated = replace_extension(input_file, ".s");
            out = generated;
        }
        if (!codegen_emit_asm(&cg, out)) result = 1;
        else printf("Ассемблер записан в %s\n", out);
        free(generated);
    } else if (emit_bc) {
        const char *out = output_file ? output_file : NULL;
        char *generated = NULL;
        if (!out) {
            generated = replace_extension(input_file, ".bc");
            out = generated;
        }
        if (!codegen_emit_bitcode(&cg, out)) result = 1;
        else printf("LLVM bitcode записан в %s\n", out);
        free(generated);
    } else if (emit_obj) {
        const char *out = output_file ? output_file : NULL;
        char *generated = NULL;
        if (!out) {
            generated = replace_extension(input_file, ".o");
            out = generated;
        }
        if (!codegen_emit_object(&cg, out)) result = 1;
        else printf("Объектный файл записан в %s\n", out);
        free(generated);
    } else {
        /* По умолчанию: объектный файл + линковка */
        char *obj_file = replace_extension(input_file, ".o");
        if (!codegen_emit_object(&cg, obj_file)) {
            result = 1;
        } else {
            const char *out = output_file ? output_file : "a.out";
            char cmd[4096];
            snprintf(cmd, sizeof(cmd), "cc %s src/runtime.c -o %s -lm", obj_file, out);
            printf("Линковка: %s\n", cmd);
            int ret = system(cmd);
            if (ret != 0) {
                /* Попробовать с полным путём к runtime */
                snprintf(cmd, sizeof(cmd), "cc %s -c -o /tmp/__komir_rt.o src/runtime.c -lm 2>/dev/null || "
                         "cc %s -c -o /tmp/__komir_rt.o runtime.c -lm 2>/dev/null", obj_file, obj_file);
                /* Упрощённая линковка */
                snprintf(cmd, sizeof(cmd), "cc %s -o %s -lm", obj_file, out);
                ret = system(cmd);
                if (ret != 0) {
                    fprintf(stderr, "Ошибка линковки\n");
                    result = 1;
                }
            }
            if (ret == 0) {
                printf("Исполняемый файл: %s\n", out);
            }
            /* Удалить объектный файл */
            remove(obj_file);
        }
        free(obj_file);
    }

    codegen_free(&cg);
    ast_free(program);
    free(source);
    return result;
}
