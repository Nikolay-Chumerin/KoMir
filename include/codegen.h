#ifndef KOMIR_CODEGEN_H
#define KOMIR_CODEGEN_H

#include "ast.h"

#include <llvm-c/Core.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/BitWriter.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>

/* ===== Уровни оптимизации ===== */
typedef enum {
    OPT_O0 = 0,
    OPT_O1 = 1,
    OPT_O2 = 2,
    OPT_O3 = 3,
} OptLevel;

/* ===== Формат вывода ===== */
typedef enum {
    OUTPUT_OBJECT,
    OUTPUT_IR,
    OUTPUT_BITCODE,
    OUTPUT_ASM,
} OutputFormat;

/* ===== Символ в кодогенераторе ===== */
typedef struct CGSymbol {
    char *name;
    LLVMValueRef alloca;      /* указатель на переменную */
    LLVMTypeRef type;
    struct CGSymbol *next;
} CGSymbol;

/* ===== Область видимости кодогенератора ===== */
typedef struct CGScope {
    CGSymbol *symbols;
    struct CGScope *parent;
} CGScope;

/* ===== Кодогенератор ===== */
typedef struct {
    LLVMContextRef context;
    LLVMModuleRef module;
    LLVMBuilderRef builder;
    LLVMTargetMachineRef target_machine;

    /* Текущая функция */
    LLVMValueRef current_function;
    LLVMTypeRef current_return_type;

    /* Области видимости */
    CGScope *current_scope;

    /* runtime-функции */
    LLVMValueRef fn_printf;
    LLVMValueRef fn_scanf;
    LLVMValueRef fn_sqrt;
    LLVMValueRef fn_sin;
    LLVMValueRef fn_cos;
    LLVMValueRef fn_tan;
    LLVMValueRef fn_log;
    LLVMValueRef fn_log10;
    LLVMValueRef fn_exp;
    LLVMValueRef fn_fabs;
    LLVMValueRef fn_pow;
    LLVMValueRef fn_asin;
    LLVMValueRef fn_acos;
    LLVMValueRef fn_atan;
    LLVMValueRef fn_komir_input_int;
    LLVMValueRef fn_komir_input_float;
    LLVMValueRef fn_komir_print_int;
    LLVMValueRef fn_komir_print_float;
    LLVMValueRef fn_komir_print_string;
    LLVMValueRef fn_komir_print_bool;
    LLVMValueRef fn_komir_print_newline;

    int error_count;
    const char *filename;
} Codegen;

/* Инициализация кодогенератора */
int codegen_init(Codegen *cg, const char *module_name, const char *target_triple);

/* Генерация кода из AST */
int codegen_generate(Codegen *cg, ASTNode *program);

/* Оптимизация модуля */
int codegen_optimize(Codegen *cg, OptLevel level);

/* Запись результата */
int codegen_emit_ir(Codegen *cg, const char *filename);
int codegen_emit_bitcode(Codegen *cg, const char *filename);
int codegen_emit_object(Codegen *cg, const char *filename);
int codegen_emit_asm(Codegen *cg, const char *filename);

/* Освобождение ресурсов */
void codegen_free(Codegen *cg);

#endif /* KOMIR_CODEGEN_H */
