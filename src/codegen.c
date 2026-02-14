#include "codegen.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <llvm-c/Core.h>
#include <llvm-c/Analysis.h>
#include <llvm-c/BitWriter.h>
#include <llvm-c/Target.h>
#include <llvm-c/TargetMachine.h>
#include <llvm-c/Transforms/PassBuilder.h>

/* ===== Вспомогательные ===== */

static char *str_dup(const char *s) {
    if (!s) return NULL;
    size_t len = strlen(s);
    char *copy = malloc(len + 1);
    memcpy(copy, s, len + 1);
    return copy;
}

static void cg_error(Codegen *cg, int line, const char *msg) {
    fprintf(stderr, "%s:%d: ошибка кодогенерации: %s\n", cg->filename, line, msg);
    cg->error_count++;
}

/* ===== Области видимости кодогенератора ===== */

static CGScope *cg_scope_new(CGScope *parent) {
    CGScope *s = calloc(1, sizeof(CGScope));
    s->parent = parent;
    return s;
}

static void cg_scope_free(CGScope *scope) {
    CGSymbol *sym = scope->symbols;
    while (sym) {
        CGSymbol *next = sym->next;
        free(sym->name);
        free(sym);
        sym = next;
    }
    free(scope);
}

static CGSymbol *cg_scope_lookup(CGScope *scope, const char *name) {
    for (CGScope *s = scope; s; s = s->parent) {
        for (CGSymbol *sym = s->symbols; sym; sym = sym->next) {
            if (strcmp(sym->name, name) == 0) return sym;
        }
    }
    return NULL;
}

static void cg_scope_define(CGScope *scope, const char *name, LLVMValueRef alloca, LLVMTypeRef type) {
    CGSymbol *sym = calloc(1, sizeof(CGSymbol));
    sym->name = str_dup(name);
    sym->alloca = alloca;
    sym->type = type;
    sym->next = scope->symbols;
    scope->symbols = sym;
}

/* ===== Преобразование типов ===== */

static LLVMTypeRef komir_to_llvm_type(Codegen *cg, KomirType type) {
    switch (type) {
        case TYPE_INT:    return LLVMInt64TypeInContext(cg->context);
        case TYPE_FLOAT:  return LLVMDoubleTypeInContext(cg->context);
        case TYPE_BOOL:   return LLVMInt1TypeInContext(cg->context);
        case TYPE_CHAR:   return LLVMInt8TypeInContext(cg->context);
        case TYPE_STRING: return LLVMPointerTypeInContext(cg->context, 0);
        case TYPE_VOID:   return LLVMVoidTypeInContext(cg->context);
    }
    return LLVMVoidTypeInContext(cg->context);
}

/* ===== Объявление runtime-функций ===== */

static void declare_runtime(Codegen *cg) {
    LLVMTypeRef i64 = LLVMInt64TypeInContext(cg->context);
    LLVMTypeRef f64 = LLVMDoubleTypeInContext(cg->context);
    LLVMTypeRef i32 = LLVMInt32TypeInContext(cg->context);
    LLVMTypeRef ptr = LLVMPointerTypeInContext(cg->context, 0);
    LLVMTypeRef void_t = LLVMVoidTypeInContext(cg->context);

    /* printf (variadic) */
    {
        LLVMTypeRef params[] = { ptr };
        LLVMTypeRef ft = LLVMFunctionType(i32, params, 1, 1);
        cg->fn_printf = LLVMAddFunction(cg->module, "printf", ft);
    }

    /* scanf (variadic) */
    {
        LLVMTypeRef params[] = { ptr };
        LLVMTypeRef ft = LLVMFunctionType(i32, params, 1, 1);
        cg->fn_scanf = LLVMAddFunction(cg->module, "scanf", ft);
    }

    /* komir_print_int(i64) */
    {
        LLVMTypeRef params[] = { i64 };
        LLVMTypeRef ft = LLVMFunctionType(void_t, params, 1, 0);
        cg->fn_komir_print_int = LLVMAddFunction(cg->module, "komir_print_int", ft);
    }

    /* komir_print_float(f64) */
    {
        LLVMTypeRef params[] = { f64 };
        LLVMTypeRef ft = LLVMFunctionType(void_t, params, 1, 0);
        cg->fn_komir_print_float = LLVMAddFunction(cg->module, "komir_print_float", ft);
    }

    /* komir_print_string(ptr) */
    {
        LLVMTypeRef params[] = { ptr };
        LLVMTypeRef ft = LLVMFunctionType(void_t, params, 1, 0);
        cg->fn_komir_print_string = LLVMAddFunction(cg->module, "komir_print_string", ft);
    }

    /* komir_print_bool(i32) */
    {
        LLVMTypeRef params[] = { i32 };
        LLVMTypeRef ft = LLVMFunctionType(void_t, params, 1, 0);
        cg->fn_komir_print_bool = LLVMAddFunction(cg->module, "komir_print_bool", ft);
    }

    /* komir_print_newline() */
    {
        LLVMTypeRef ft = LLVMFunctionType(void_t, NULL, 0, 0);
        cg->fn_komir_print_newline = LLVMAddFunction(cg->module, "komir_print_newline", ft);
    }

    /* komir_input_int() -> i64 */
    {
        LLVMTypeRef ft = LLVMFunctionType(i64, NULL, 0, 0);
        cg->fn_komir_input_int = LLVMAddFunction(cg->module, "komir_input_int", ft);
    }

    /* komir_input_float() -> f64 */
    {
        LLVMTypeRef ft = LLVMFunctionType(f64, NULL, 0, 0);
        cg->fn_komir_input_float = LLVMAddFunction(cg->module, "komir_input_float", ft);
    }

    /* math functions: f64 -> f64 */
    {
        LLVMTypeRef params[] = { f64 };
        LLVMTypeRef ft = LLVMFunctionType(f64, params, 1, 0);
        cg->fn_sqrt = LLVMAddFunction(cg->module, "komir_sqrt", ft);
        cg->fn_sin = LLVMAddFunction(cg->module, "komir_sin", ft);
        cg->fn_cos = LLVMAddFunction(cg->module, "komir_cos", ft);
        cg->fn_tan = LLVMAddFunction(cg->module, "komir_tg", ft);
        cg->fn_log = LLVMAddFunction(cg->module, "komir_ln", ft);
        cg->fn_log10 = LLVMAddFunction(cg->module, "komir_lg", ft);
        cg->fn_exp = LLVMAddFunction(cg->module, "komir_exp", ft);
        cg->fn_fabs = LLVMAddFunction(cg->module, "komir_abs", ft);
        cg->fn_asin = LLVMAddFunction(cg->module, "komir_arcsin", ft);
        cg->fn_acos = LLVMAddFunction(cg->module, "komir_arccos", ft);
        cg->fn_atan = LLVMAddFunction(cg->module, "komir_arctg", ft);
    }

    /* pow(f64, f64) -> f64 */
    {
        LLVMTypeRef params[] = { f64, f64 };
        LLVMTypeRef ft = LLVMFunctionType(f64, params, 2, 0);
        cg->fn_pow = LLVMAddFunction(cg->module, "komir_pow", ft);
    }

    /* komir_assert(i32, i32) */
    {
        LLVMTypeRef params[] = { i32, i32 };
        LLVMTypeRef ft = LLVMFunctionType(void_t, params, 2, 0);
        LLVMAddFunction(cg->module, "komir_assert", ft);
    }
}

/* ===== Генерация выражений ===== */

static LLVMValueRef gen_expr(Codegen *cg, ASTNode *node);

/* Приведение к float при необходимости */
static LLVMValueRef ensure_float(Codegen *cg, LLVMValueRef val, KomirType type) {
    if (type == TYPE_INT) {
        return LLVMBuildSIToFP(cg->builder, val,
                               LLVMDoubleTypeInContext(cg->context), "itof");
    }
    return val;
}

/* Приведение к int при необходимости */
static LLVMValueRef ensure_int(Codegen *cg, LLVMValueRef val, KomirType type) {
    if (type == TYPE_FLOAT) {
        return LLVMBuildFPToSI(cg->builder, val,
                               LLVMInt64TypeInContext(cg->context), "ftoi");
    }
    return val;
}

static LLVMValueRef gen_call_builtin(Codegen *cg, const char *name, ASTNode *node) {
    /* Однопараметрические математические функции */
    LLVMValueRef fn = NULL;
    if (strcmp(name, "sqrt") == 0) fn = cg->fn_sqrt;
    else if (strcmp(name, "sin") == 0) fn = cg->fn_sin;
    else if (strcmp(name, "cos") == 0) fn = cg->fn_cos;
    else if (strcmp(name, "tg") == 0) fn = cg->fn_tan;
    else if (strcmp(name, "ln") == 0) fn = cg->fn_log;
    else if (strcmp(name, "lg") == 0) fn = cg->fn_log10;
    else if (strcmp(name, "exp") == 0) fn = cg->fn_exp;
    else if (strcmp(name, "abs") == 0) fn = cg->fn_fabs;
    else if (strcmp(name, "arcsin") == 0) fn = cg->fn_asin;
    else if (strcmp(name, "arccos") == 0) fn = cg->fn_acos;
    else if (strcmp(name, "arctg") == 0) fn = cg->fn_atan;

    if (fn && node->data.call.args.count == 1) {
        LLVMValueRef arg = gen_expr(cg, node->data.call.args.items[0]);
        arg = ensure_float(cg, arg, node->data.call.args.items[0]->resolved_type);
        LLVMTypeRef param_types[] = { LLVMDoubleTypeInContext(cg->context) };
        LLVMTypeRef fn_type = LLVMFunctionType(LLVMDoubleTypeInContext(cg->context), param_types, 1, 0);
        LLVMValueRef args[] = { arg };
        return LLVMBuildCall2(cg->builder, fn_type, fn, args, 1, "call");
    }

    /* iabs */
    if (strcmp(name, "iabs") == 0 && node->data.call.args.count == 1) {
        LLVMValueRef arg = gen_expr(cg, node->data.call.args.items[0]);
        /* abs via (x < 0) ? -x : x */
        LLVMValueRef zero = LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 1);
        LLVMValueRef neg = LLVMBuildNeg(cg->builder, arg, "neg");
        LLVMValueRef cond = LLVMBuildICmp(cg->builder, LLVMIntSLT, arg, zero, "lt");
        return LLVMBuildSelect(cg->builder, cond, neg, arg, "iabs");
    }

    /* int (truncate float to int) */
    if (strcmp(name, "int") == 0 && node->data.call.args.count == 1) {
        LLVMValueRef arg = gen_expr(cg, node->data.call.args.items[0]);
        arg = ensure_float(cg, arg, node->data.call.args.items[0]->resolved_type);
        return LLVMBuildFPToSI(cg->builder, arg,
                               LLVMInt64TypeInContext(cg->context), "toint");
    }

    /* max, min */
    if ((strcmp(name, "max") == 0 || strcmp(name, "min") == 0) &&
        node->data.call.args.count == 2) {
        LLVMValueRef a = gen_expr(cg, node->data.call.args.items[0]);
        LLVMValueRef b = gen_expr(cg, node->data.call.args.items[1]);
        a = ensure_float(cg, a, node->data.call.args.items[0]->resolved_type);
        b = ensure_float(cg, b, node->data.call.args.items[1]->resolved_type);
        LLVMRealPredicate pred = (strcmp(name, "max") == 0) ? LLVMRealOGT : LLVMRealOLT;
        LLVMValueRef cmp = LLVMBuildFCmp(cg->builder, pred, a, b, "cmp");
        return LLVMBuildSelect(cg->builder, cmp, a, b, name);
    }

    return NULL;
}

static LLVMValueRef gen_expr(Codegen *cg, ASTNode *node) {
    if (!node) return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);

    switch (node->kind) {
        case NODE_INT_LIT:
            return LLVMConstInt(LLVMInt64TypeInContext(cg->context),
                               (unsigned long long)node->data.int_lit.value, 1);

        case NODE_FLOAT_LIT:
            return LLVMConstReal(LLVMDoubleTypeInContext(cg->context),
                                node->data.float_lit.value);

        case NODE_BOOL_LIT:
            return LLVMConstInt(LLVMInt1TypeInContext(cg->context),
                               node->data.bool_lit.value, 0);

        case NODE_STRING_LIT:
            return LLVMBuildGlobalStringPtr(cg->builder,
                                            node->data.string_lit.value, "str");

        case NODE_CHAR_LIT:
            return LLVMConstInt(LLVMInt8TypeInContext(cg->context),
                               (unsigned char)node->data.char_lit.value, 0);

        case NODE_IDENT: {
            CGSymbol *sym = cg_scope_lookup(cg->current_scope, node->data.ident.name);
            if (!sym) {
                cg_error(cg, node->line, "неизвестная переменная в кодогенерации");
                return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
            }
            return LLVMBuildLoad2(cg->builder, sym->type, sym->alloca, node->data.ident.name);
        }

        case NODE_BINARY_OP: {
            LLVMValueRef left = gen_expr(cg, node->data.binary.left);
            LLVMValueRef right = gen_expr(cg, node->data.binary.right);
            KomirType lt = node->data.binary.left->resolved_type;
            KomirType rt = node->data.binary.right->resolved_type;
            KomirType result_t = node->resolved_type;

            switch (node->data.binary.op) {
                case OP_ADD:
                    if (result_t == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFAdd(cg->builder, left, right, "fadd");
                    }
                    return LLVMBuildAdd(cg->builder, left, right, "iadd");

                case OP_SUB:
                    if (result_t == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFSub(cg->builder, left, right, "fsub");
                    }
                    return LLVMBuildSub(cg->builder, left, right, "isub");

                case OP_MUL:
                    if (result_t == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFMul(cg->builder, left, right, "fmul");
                    }
                    return LLVMBuildMul(cg->builder, left, right, "imul");

                case OP_DIV:
                    /* Деление всегда вещественное */
                    left = ensure_float(cg, left, lt);
                    right = ensure_float(cg, right, rt);
                    return LLVMBuildFDiv(cg->builder, left, right, "fdiv");

                case OP_IDIV:
                    return LLVMBuildSDiv(cg->builder, left, right, "idiv");

                case OP_MOD:
                    return LLVMBuildSRem(cg->builder, left, right, "mod");

                case OP_POWER: {
                    left = ensure_float(cg, left, lt);
                    right = ensure_float(cg, right, rt);
                    LLVMTypeRef param_types[] = { LLVMDoubleTypeInContext(cg->context), LLVMDoubleTypeInContext(cg->context) };
                    LLVMTypeRef fn_type = LLVMFunctionType(LLVMDoubleTypeInContext(cg->context), param_types, 2, 0);
                    LLVMValueRef args[] = { left, right };
                    return LLVMBuildCall2(cg->builder, fn_type, cg->fn_pow, args, 2, "pow");
                }

                case OP_EQ:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealOEQ, left, right, "feq");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntEQ, left, right, "ieq");

                case OP_NEQ:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealONE, left, right, "fne");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntNE, left, right, "ine");

                case OP_LT:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealOLT, left, right, "flt");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntSLT, left, right, "ilt");

                case OP_GT:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealOGT, left, right, "fgt");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntSGT, left, right, "igt");

                case OP_LE:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealOLE, left, right, "fle");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntSLE, left, right, "ile");

                case OP_GE:
                    if (lt == TYPE_FLOAT || rt == TYPE_FLOAT) {
                        left = ensure_float(cg, left, lt);
                        right = ensure_float(cg, right, rt);
                        return LLVMBuildFCmp(cg->builder, LLVMRealOGE, left, right, "fge");
                    }
                    return LLVMBuildICmp(cg->builder, LLVMIntSGE, left, right, "ige");

                case OP_AND:
                    return LLVMBuildAnd(cg->builder, left, right, "and");

                case OP_OR:
                    return LLVMBuildOr(cg->builder, left, right, "or");
            }
            break;
        }

        case NODE_UNARY_OP: {
            LLVMValueRef operand = gen_expr(cg, node->data.unary.operand);
            KomirType ot = node->data.unary.operand->resolved_type;

            switch (node->data.unary.op) {
                case OP_NEG:
                    if (ot == TYPE_FLOAT)
                        return LLVMBuildFNeg(cg->builder, operand, "fneg");
                    return LLVMBuildNeg(cg->builder, operand, "ineg");
                case OP_NOT:
                    return LLVMBuildNot(cg->builder, operand, "not");
                case OP_POS:
                    return operand;
            }
            break;
        }

        case NODE_CALL: {
            /* Встроенные функции */
            LLVMValueRef result = gen_call_builtin(cg, node->data.call.func_name, node);
            if (result) return result;

            /* Пользовательские функции */
            LLVMValueRef fn = LLVMGetNamedFunction(cg->module, node->data.call.func_name);
            if (!fn) {
                cg_error(cg, node->line, "функция не найдена при кодогенерации");
                return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
            }

            int argc = node->data.call.args.count;
            LLVMValueRef *args = malloc(sizeof(LLVMValueRef) * (argc > 0 ? argc : 1));
            LLVMTypeRef *param_types = malloc(sizeof(LLVMTypeRef) * (argc > 0 ? argc : 1));

            for (int i = 0; i < argc; i++) {
                args[i] = gen_expr(cg, node->data.call.args.items[i]);
                param_types[i] = LLVMTypeOf(args[i]);
            }

            LLVMTypeRef ret_type = komir_to_llvm_type(cg, node->resolved_type);
            LLVMTypeRef fn_type = LLVMFunctionType(ret_type, param_types, argc, 0);

            const char *call_name = (node->resolved_type == TYPE_VOID) ? "" : "call";
            LLVMValueRef res = LLVMBuildCall2(cg->builder, fn_type, fn, args, argc, call_name);
            free(args);
            free(param_types);
            return res;
        }

        case NODE_ARRAY_ACCESS: {
            CGSymbol *sym = cg_scope_lookup(cg->current_scope, node->data.array_access.array_name);
            if (!sym) {
                cg_error(cg, node->line, "массив не найден");
                return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
            }
            LLVMValueRef index = gen_expr(cg, node->data.array_access.index);
            LLVMValueRef gep = LLVMBuildInBoundsGEP2(cg->builder, sym->type, sym->alloca,
                                                       &index, 1, "arrptr");
            return LLVMBuildLoad2(cg->builder, sym->type, gep, "arrval");
        }

        default:
            return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
    }
    return LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
}

/* ===== Генерация операторов ===== */

static void gen_stmt(Codegen *cg, ASTNode *node);

static void gen_var_decl(Codegen *cg, ASTNode *node) {
    LLVMTypeRef llvm_type = komir_to_llvm_type(cg, node->data.var_decl.type);

    for (int i = 0; i < node->data.var_decl.name_count; i++) {
        const char *name = node->data.var_decl.names[i];

        /* Создаем alloca в entry block */
        LLVMBasicBlockRef current_bb = LLVMGetInsertBlock(cg->builder);
        LLVMBasicBlockRef entry_bb = LLVMGetEntryBasicBlock(cg->current_function);
        LLVMValueRef first_inst = LLVMGetFirstInstruction(entry_bb);
        if (first_inst)
            LLVMPositionBuilderBefore(cg->builder, first_inst);
        else
            LLVMPositionBuilderAtEnd(cg->builder, entry_bb);

        LLVMValueRef alloca = LLVMBuildAlloca(cg->builder, llvm_type, name);

        LLVMPositionBuilderAtEnd(cg->builder, current_bb);

        /* Инициализация */
        if (node->data.var_decl.init_exprs && node->data.var_decl.init_exprs[i]) {
            LLVMValueRef val = gen_expr(cg, node->data.var_decl.init_exprs[i]);
            KomirType expr_type = node->data.var_decl.init_exprs[i]->resolved_type;
            /* Приведение типа если нужно */
            if (node->data.var_decl.type == TYPE_FLOAT && expr_type == TYPE_INT) {
                val = ensure_float(cg, val, TYPE_INT);
            } else if (node->data.var_decl.type == TYPE_INT && expr_type == TYPE_FLOAT) {
                val = ensure_int(cg, val, TYPE_FLOAT);
            }
            LLVMBuildStore(cg->builder, val, alloca);
        } else {
            /* Инициализация нулём по умолчанию */
            LLVMValueRef zero;
            switch (node->data.var_decl.type) {
                case TYPE_INT:
                    zero = LLVMConstInt(LLVMInt64TypeInContext(cg->context), 0, 0);
                    break;
                case TYPE_FLOAT:
                    zero = LLVMConstReal(LLVMDoubleTypeInContext(cg->context), 0.0);
                    break;
                case TYPE_BOOL:
                    zero = LLVMConstInt(LLVMInt1TypeInContext(cg->context), 0, 0);
                    break;
                case TYPE_CHAR:
                    zero = LLVMConstInt(LLVMInt8TypeInContext(cg->context), 0, 0);
                    break;
                default:
                    zero = LLVMConstNull(llvm_type);
                    break;
            }
            LLVMBuildStore(cg->builder, zero, alloca);
        }

        cg_scope_define(cg->current_scope, name, alloca, llvm_type);
    }
}

static void gen_assign(Codegen *cg, ASTNode *node) {
    LLVMValueRef val = gen_expr(cg, node->data.assign.value);
    KomirType val_type = node->data.assign.value->resolved_type;

    if (node->data.assign.target->kind == NODE_IDENT) {
        CGSymbol *sym = cg_scope_lookup(cg->current_scope, node->data.assign.target->data.ident.name);
        if (!sym) {
            cg_error(cg, node->line, "переменная не найдена");
            return;
        }
        KomirType target_type = node->data.assign.target->resolved_type;
        if (target_type == TYPE_FLOAT && val_type == TYPE_INT)
            val = ensure_float(cg, val, TYPE_INT);
        else if (target_type == TYPE_INT && val_type == TYPE_FLOAT)
            val = ensure_int(cg, val, TYPE_FLOAT);
        LLVMBuildStore(cg->builder, val, sym->alloca);
    } else if (node->data.assign.target->kind == NODE_ARRAY_ACCESS) {
        CGSymbol *sym = cg_scope_lookup(cg->current_scope,
                                         node->data.assign.target->data.array_access.array_name);
        if (!sym) {
            cg_error(cg, node->line, "массив не найден");
            return;
        }
        LLVMValueRef index = gen_expr(cg, node->data.assign.target->data.array_access.index);
        LLVMValueRef gep = LLVMBuildInBoundsGEP2(cg->builder, sym->type, sym->alloca,
                                                   &index, 1, "arrptr");
        LLVMBuildStore(cg->builder, val, gep);
    }
}

static void gen_if(Codegen *cg, ASTNode *node) {
    LLVMValueRef cond = gen_expr(cg, node->data.if_stmt.condition);

    /* Преобразовать в i1 если это не bool */
    if (LLVMTypeOf(cond) != LLVMInt1TypeInContext(cg->context)) {
        if (LLVMGetTypeKind(LLVMTypeOf(cond)) == LLVMIntegerTypeKind) {
            cond = LLVMBuildICmp(cg->builder, LLVMIntNE, cond,
                                 LLVMConstInt(LLVMTypeOf(cond), 0, 0), "tobool");
        } else {
            cond = LLVMBuildFCmp(cg->builder, LLVMRealONE, cond,
                                 LLVMConstReal(LLVMTypeOf(cond), 0.0), "tobool");
        }
    }

    LLVMBasicBlockRef then_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "then");
    LLVMBasicBlockRef else_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "else");
    LLVMBasicBlockRef merge_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "merge");

    LLVMBuildCondBr(cg->builder, cond, then_bb, node->data.if_stmt.has_else ? else_bb : merge_bb);

    /* Then */
    LLVMPositionBuilderAtEnd(cg->builder, then_bb);
    for (int i = 0; i < node->data.if_stmt.then_body.count; i++) {
        gen_stmt(cg, node->data.if_stmt.then_body.items[i]);
    }
    if (!LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(cg->builder)))
        LLVMBuildBr(cg->builder, merge_bb);

    /* Else */
    LLVMPositionBuilderAtEnd(cg->builder, else_bb);
    if (node->data.if_stmt.has_else) {
        for (int i = 0; i < node->data.if_stmt.else_body.count; i++) {
            gen_stmt(cg, node->data.if_stmt.else_body.items[i]);
        }
    }
    if (!LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(cg->builder)))
        LLVMBuildBr(cg->builder, merge_bb);

    LLVMPositionBuilderAtEnd(cg->builder, merge_bb);
}

static void gen_while(Codegen *cg, ASTNode *node) {
    LLVMBasicBlockRef cond_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "while.cond");
    LLVMBasicBlockRef body_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "while.body");
    LLVMBasicBlockRef end_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "while.end");

    LLVMBuildBr(cg->builder, cond_bb);
    LLVMPositionBuilderAtEnd(cg->builder, cond_bb);

    LLVMValueRef cond = gen_expr(cg, node->data.while_stmt.condition);
    if (LLVMTypeOf(cond) != LLVMInt1TypeInContext(cg->context)) {
        if (LLVMGetTypeKind(LLVMTypeOf(cond)) == LLVMIntegerTypeKind) {
            cond = LLVMBuildICmp(cg->builder, LLVMIntNE, cond,
                                 LLVMConstInt(LLVMTypeOf(cond), 0, 0), "tobool");
        }
    }
    LLVMBuildCondBr(cg->builder, cond, body_bb, end_bb);

    LLVMPositionBuilderAtEnd(cg->builder, body_bb);
    for (int i = 0; i < node->data.while_stmt.body.count; i++) {
        gen_stmt(cg, node->data.while_stmt.body.items[i]);
    }
    if (!LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(cg->builder)))
        LLVMBuildBr(cg->builder, cond_bb);

    LLVMPositionBuilderAtEnd(cg->builder, end_bb);
}

static void gen_for(Codegen *cg, ASTNode *node) {
    CGSymbol *sym = cg_scope_lookup(cg->current_scope, node->data.for_stmt.var_name);
    if (!sym) {
        cg_error(cg, node->line, "переменная цикла не найдена");
        return;
    }

    /* Инициализация */
    LLVMValueRef from_val = gen_expr(cg, node->data.for_stmt.from);
    LLVMBuildStore(cg->builder, from_val, sym->alloca);

    LLVMValueRef to_val = gen_expr(cg, node->data.for_stmt.to);
    LLVMValueRef step_val;
    if (node->data.for_stmt.step) {
        step_val = gen_expr(cg, node->data.for_stmt.step);
    } else {
        step_val = LLVMConstInt(LLVMInt64TypeInContext(cg->context), 1, 0);
    }

    LLVMBasicBlockRef cond_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "for.cond");
    LLVMBasicBlockRef body_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "for.body");
    LLVMBasicBlockRef inc_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "for.inc");
    LLVMBasicBlockRef end_bb = LLVMAppendBasicBlockInContext(cg->context, cg->current_function, "for.end");

    LLVMBuildBr(cg->builder, cond_bb);

    /* Условие */
    LLVMPositionBuilderAtEnd(cg->builder, cond_bb);
    LLVMValueRef cur = LLVMBuildLoad2(cg->builder, sym->type, sym->alloca, "cur");
    LLVMValueRef cond = LLVMBuildICmp(cg->builder, LLVMIntSLE, cur, to_val, "for.cmp");
    LLVMBuildCondBr(cg->builder, cond, body_bb, end_bb);

    /* Тело */
    LLVMPositionBuilderAtEnd(cg->builder, body_bb);
    for (int i = 0; i < node->data.for_stmt.body.count; i++) {
        gen_stmt(cg, node->data.for_stmt.body.items[i]);
    }
    if (!LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(cg->builder)))
        LLVMBuildBr(cg->builder, inc_bb);

    /* Инкремент */
    LLVMPositionBuilderAtEnd(cg->builder, inc_bb);
    LLVMValueRef cur2 = LLVMBuildLoad2(cg->builder, sym->type, sym->alloca, "cur");
    LLVMValueRef next = LLVMBuildAdd(cg->builder, cur2, step_val, "next");
    LLVMBuildStore(cg->builder, next, sym->alloca);
    LLVMBuildBr(cg->builder, cond_bb);

    LLVMPositionBuilderAtEnd(cg->builder, end_bb);
}

static void gen_output(Codegen *cg, ASTNode *node) {
    for (int i = 0; i < node->data.output.exprs.count; i++) {
        ASTNode *expr = node->data.output.exprs.items[i];
        LLVMValueRef val = gen_expr(cg, expr);
        KomirType t = expr->resolved_type;

        if (i > 0) {
            /* Пробел между значениями */
            LLVMValueRef space = LLVMBuildGlobalStringPtr(cg->builder, " ", "sp");
            LLVMTypeRef param_types[] = { LLVMPointerTypeInContext(cg->context, 0) };
            LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 1, 0);
            LLVMValueRef args[] = { space };
            LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_string, args, 1, "");
        }

        switch (t) {
            case TYPE_INT: {
                LLVMTypeRef param_types[] = { LLVMInt64TypeInContext(cg->context) };
                LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 1, 0);
                LLVMValueRef args[] = { val };
                LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_int, args, 1, "");
                break;
            }
            case TYPE_FLOAT: {
                LLVMTypeRef param_types[] = { LLVMDoubleTypeInContext(cg->context) };
                LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 1, 0);
                LLVMValueRef args[] = { val };
                LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_float, args, 1, "");
                break;
            }
            case TYPE_STRING: {
                LLVMTypeRef param_types[] = { LLVMPointerTypeInContext(cg->context, 0) };
                LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 1, 0);
                LLVMValueRef args[] = { val };
                LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_string, args, 1, "");
                break;
            }
            case TYPE_BOOL: {
                LLVMValueRef ext = LLVMBuildZExt(cg->builder, val,
                                                  LLVMInt32TypeInContext(cg->context), "bext");
                LLVMTypeRef param_types[] = { LLVMInt32TypeInContext(cg->context) };
                LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 1, 0);
                LLVMValueRef args[] = { ext };
                LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_bool, args, 1, "");
                break;
            }
            default:
                break;
        }
    }
    /* Новая строка после вывода */
    {
        LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), NULL, 0, 0);
        LLVMBuildCall2(cg->builder, ft, cg->fn_komir_print_newline, NULL, 0, "");
    }
}

static void gen_input(Codegen *cg, ASTNode *node) {
    for (int i = 0; i < node->data.input.var_count; i++) {
        CGSymbol *sym = cg_scope_lookup(cg->current_scope, node->data.input.var_names[i]);
        if (!sym) continue;

        LLVMValueRef val;
        if (sym->type == LLVMInt64TypeInContext(cg->context)) {
            LLVMTypeRef ft = LLVMFunctionType(LLVMInt64TypeInContext(cg->context), NULL, 0, 0);
            val = LLVMBuildCall2(cg->builder, ft, cg->fn_komir_input_int, NULL, 0, "input");
        } else if (sym->type == LLVMDoubleTypeInContext(cg->context)) {
            LLVMTypeRef ft = LLVMFunctionType(LLVMDoubleTypeInContext(cg->context), NULL, 0, 0);
            val = LLVMBuildCall2(cg->builder, ft, cg->fn_komir_input_float, NULL, 0, "input");
        } else {
            continue;
        }
        LLVMBuildStore(cg->builder, val, sym->alloca);
    }
}

static void gen_stmt(Codegen *cg, ASTNode *node) {
    if (!node) return;

    switch (node->kind) {
        case NODE_VAR_DECL: gen_var_decl(cg, node); break;
        case NODE_ASSIGN:   gen_assign(cg, node); break;
        case NODE_IF:       gen_if(cg, node); break;
        case NODE_WHILE:    gen_while(cg, node); break;
        case NODE_FOR:      gen_for(cg, node); break;
        case NODE_OUTPUT:   gen_output(cg, node); break;
        case NODE_INPUT:    gen_input(cg, node); break;
        case NODE_RETURN: {
            LLVMValueRef val = gen_expr(cg, node->data.return_stmt.value);
            /* Сохранить в специальную переменную знач */
            CGSymbol *ret_sym = cg_scope_lookup(cg->current_scope, "__retval__");
            if (ret_sym) {
                LLVMBuildStore(cg->builder, val, ret_sym->alloca);
            }
            break;
        }
        case NODE_ASSERT: {
            LLVMValueRef cond = gen_expr(cg, node->data.assert_stmt.condition);
            LLVMValueRef ext = LLVMBuildZExt(cg->builder, cond,
                                              LLVMInt32TypeInContext(cg->context), "aext");
            LLVMValueRef fn = LLVMGetNamedFunction(cg->module, "komir_assert");
            LLVMValueRef line_val = LLVMConstInt(LLVMInt32TypeInContext(cg->context), node->line, 0);
            LLVMTypeRef param_types[] = { LLVMInt32TypeInContext(cg->context), LLVMInt32TypeInContext(cg->context) };
            LLVMTypeRef ft = LLVMFunctionType(LLVMVoidTypeInContext(cg->context), param_types, 2, 0);
            LLVMValueRef args[] = { ext, line_val };
            LLVMBuildCall2(cg->builder, ft, fn, args, 2, "");
            break;
        }
        case NODE_CALL: {
            gen_expr(cg, node);
            break;
        }
        default:
            break;
    }
}

/* ===== Генерация алгоритма ===== */

static void gen_algorithm(Codegen *cg, ASTNode *alg) {
    KomirType ret_type = alg->data.algorithm.return_type;
    LLVMTypeRef llvm_ret = komir_to_llvm_type(cg, ret_type);

    /* Параметры */
    int param_count = alg->data.algorithm.params.count;
    LLVMTypeRef *param_types = malloc(sizeof(LLVMTypeRef) * (param_count > 0 ? param_count : 1));
    for (int i = 0; i < param_count; i++) {
        ASTNode *p = alg->data.algorithm.params.items[i];
        param_types[i] = komir_to_llvm_type(cg, p->data.param.type);
    }

    LLVMTypeRef fn_type = LLVMFunctionType(llvm_ret, param_types, param_count, 0);
    LLVMValueRef fn = LLVMAddFunction(cg->module, alg->data.algorithm.name, fn_type);
    cg->current_function = fn;
    free(param_types);

    /* Создаём entry BB */
    LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(cg->context, fn, "entry");
    LLVMPositionBuilderAtEnd(cg->builder, entry);

    /* Новая область видимости */
    CGScope *scope = cg_scope_new(cg->current_scope);
    cg->current_scope = scope;

    /* Alloca для параметров */
    for (int i = 0; i < param_count; i++) {
        ASTNode *p = alg->data.algorithm.params.items[i];
        LLVMTypeRef pt = komir_to_llvm_type(cg, p->data.param.type);
        LLVMValueRef alloca = LLVMBuildAlloca(cg->builder, pt, p->data.param.name);
        LLVMBuildStore(cg->builder, LLVMGetParam(fn, i), alloca);
        cg_scope_define(scope, p->data.param.name, alloca, pt);
    }

    /* Для функций с возвратом — создаём переменную __retval__ */
    if (ret_type != TYPE_VOID) {
        LLVMValueRef ret_alloca = LLVMBuildAlloca(cg->builder, llvm_ret, "__retval__");
        LLVMValueRef zero;
        if (ret_type == TYPE_FLOAT)
            zero = LLVMConstReal(llvm_ret, 0.0);
        else
            zero = LLVMConstInt(llvm_ret, 0, 0);
        LLVMBuildStore(cg->builder, zero, ret_alloca);
        cg_scope_define(scope, "__retval__", ret_alloca, llvm_ret);
    }

    /* Генерация тела */
    for (int i = 0; i < alg->data.algorithm.body.count; i++) {
        gen_stmt(cg, alg->data.algorithm.body.items[i]);
    }

    /* Терминатор */
    if (!LLVMGetBasicBlockTerminator(LLVMGetInsertBlock(cg->builder))) {
        if (ret_type == TYPE_VOID) {
            LLVMBuildRetVoid(cg->builder);
        } else {
            CGSymbol *ret_sym = cg_scope_lookup(scope, "__retval__");
            LLVMValueRef ret_val = LLVMBuildLoad2(cg->builder, llvm_ret, ret_sym->alloca, "retval");
            LLVMBuildRet(cg->builder, ret_val);
        }
    }

    /* Восстановить scope */
    cg->current_scope = scope->parent;
    cg_scope_free(scope);

    /* Верификация функции */
    if (LLVMVerifyFunction(fn, LLVMPrintMessageAction)) {
        fprintf(stderr, "Ошибка верификации функции '%s'\n", alg->data.algorithm.name);
        cg->error_count++;
    }
}

/* ===== Генерация main-обёртки ===== */

static void gen_main_wrapper(Codegen *cg, ASTNode *program) {
    if (program->data.program.algorithms.count == 0) return;
    if (LLVMGetNamedFunction(cg->module, "main")) return;

    /* Ищем последний алгоритм без аргументов и с типом void — он считается главным.
       Если такого нет, берём последний алгоритм без аргументов. */
    ASTNode *entry_alg = NULL;
    for (int i = program->data.program.algorithms.count - 1; i >= 0; i--) {
        ASTNode *alg = program->data.program.algorithms.items[i];
        if (alg->data.algorithm.params.count == 0) {
            if (alg->data.algorithm.return_type == TYPE_VOID) {
                entry_alg = alg;
                break;
            }
            if (!entry_alg) entry_alg = alg;
        }
    }
    if (!entry_alg) entry_alg = program->data.program.algorithms.items[0];

    LLVMTypeRef main_ret = LLVMInt32TypeInContext(cg->context);
    LLVMTypeRef main_fn_type = LLVMFunctionType(main_ret, NULL, 0, 0);
    LLVMValueRef main_fn = LLVMAddFunction(cg->module, "main", main_fn_type);

    LLVMBasicBlockRef entry = LLVMAppendBasicBlockInContext(cg->context, main_fn, "entry");
    LLVMPositionBuilderAtEnd(cg->builder, entry);

    LLVMValueRef callee = LLVMGetNamedFunction(cg->module, entry_alg->data.algorithm.name);
    if (callee && entry_alg->data.algorithm.params.count == 0) {
        LLVMTypeRef callee_ret = komir_to_llvm_type(cg, entry_alg->data.algorithm.return_type);
        LLVMTypeRef callee_type = LLVMFunctionType(callee_ret, NULL, 0, 0);
        const char *call_name = (entry_alg->data.algorithm.return_type == TYPE_VOID) ? "" : "res";
        LLVMBuildCall2(cg->builder, callee_type, callee, NULL, 0, call_name);
    }

    LLVMBuildRet(cg->builder, LLVMConstInt(main_ret, 0, 0));
}

/* ===== Публичные функции ===== */

int codegen_init(Codegen *cg, const char *module_name, const char *target_triple) {
    memset(cg, 0, sizeof(Codegen));

    LLVMInitializeAllTargetInfos();
    LLVMInitializeAllTargets();
    LLVMInitializeAllTargetMCs();
    LLVMInitializeAllAsmParsers();
    LLVMInitializeAllAsmPrinters();

    cg->context = LLVMContextCreate();
    cg->module = LLVMModuleCreateWithNameInContext(module_name, cg->context);
    cg->builder = LLVMCreateBuilderInContext(cg->context);
    cg->current_scope = cg_scope_new(NULL);
    cg->filename = module_name;

    /* Установить target triple */
    const char *triple = target_triple;
    if (!triple || strlen(triple) == 0) {
        triple = LLVMGetDefaultTargetTriple();
    }
    LLVMSetTarget(cg->module, triple);

    /* Создать target machine */
    LLVMTargetRef target;
    char *error = NULL;
    if (LLVMGetTargetFromTriple(triple, &target, &error)) {
        fprintf(stderr, "Ошибка: не удалось найти цель '%s': %s\n", triple, error);
        LLVMDisposeMessage(error);
        return 0;
    }

    cg->target_machine = LLVMCreateTargetMachine(
        target, triple, "generic", "",
        LLVMCodeGenLevelDefault,
        LLVMRelocPIC,
        LLVMCodeModelDefault
    );

    LLVMTargetDataRef data_layout = LLVMCreateTargetDataLayout(cg->target_machine);
    LLVMSetModuleDataLayout(cg->module, data_layout);
    LLVMDisposeTargetData(data_layout);

    return 1;
}

int codegen_generate(Codegen *cg, ASTNode *program) {
    if (!program || program->kind != NODE_PROGRAM) return 0;

    declare_runtime(cg);

    /* Генерация всех алгоритмов */
    for (int i = 0; i < program->data.program.algorithms.count; i++) {
        gen_algorithm(cg, program->data.program.algorithms.items[i]);
    }

    /* Генерация main() */
    gen_main_wrapper(cg, program);

    /* Верификация модуля */
    char *error = NULL;
    if (LLVMVerifyModule(cg->module, LLVMPrintMessageAction, &error)) {
        fprintf(stderr, "Ошибка верификации модуля: %s\n", error);
        LLVMDisposeMessage(error);
        return 0;
    }
    if (error) LLVMDisposeMessage(error);

    return cg->error_count == 0;
}

int codegen_optimize(Codegen *cg, OptLevel level) {
    if (level == OPT_O0) return 1;

    const char *passes;
    switch (level) {
        case OPT_O1: passes = "default<O1>"; break;
        case OPT_O2: passes = "default<O2>"; break;
        case OPT_O3: passes = "default<O3>"; break;
        default: passes = "default<O0>"; break;
    }

    LLVMPassBuilderOptionsRef opts = LLVMCreatePassBuilderOptions();
    LLVMErrorRef err = LLVMRunPasses(cg->module, passes, cg->target_machine, opts);
    LLVMDisposePassBuilderOptions(opts);

    if (err) {
        char *msg = LLVMGetErrorMessage(err);
        fprintf(stderr, "Ошибка оптимизации: %s\n", msg);
        LLVMDisposeErrorMessage(msg);
        return 0;
    }

    return 1;
}

int codegen_emit_ir(Codegen *cg, const char *filename) {
    char *ir = LLVMPrintModuleToString(cg->module);
    FILE *f = fopen(filename, "w");
    if (!f) {
        fprintf(stderr, "Не удалось открыть файл '%s' для записи\n", filename);
        LLVMDisposeMessage(ir);
        return 0;
    }
    fputs(ir, f);
    fclose(f);
    LLVMDisposeMessage(ir);
    return 1;
}

int codegen_emit_bitcode(Codegen *cg, const char *filename) {
    if (LLVMWriteBitcodeToFile(cg->module, filename)) {
        fprintf(stderr, "Не удалось записать bitcode в '%s'\n", filename);
        return 0;
    }
    return 1;
}

int codegen_emit_object(Codegen *cg, const char *filename) {
    char *error = NULL;
    if (LLVMTargetMachineEmitToFile(cg->target_machine, cg->module,
                                     (char *)filename,
                                     LLVMObjectFile, &error)) {
        fprintf(stderr, "Ошибка генерации объектного файла: %s\n", error);
        LLVMDisposeMessage(error);
        return 0;
    }
    return 1;
}

int codegen_emit_asm(Codegen *cg, const char *filename) {
    char *error = NULL;
    if (LLVMTargetMachineEmitToFile(cg->target_machine, cg->module,
                                     (char *)filename,
                                     LLVMAssemblyFile, &error)) {
        fprintf(stderr, "Ошибка генерации ассемблера: %s\n", error);
        LLVMDisposeMessage(error);
        return 0;
    }
    return 1;
}

void codegen_free(Codegen *cg) {
    if (cg->current_scope) {
        cg_scope_free(cg->current_scope);
        cg->current_scope = NULL;
    }
    if (cg->builder) {
        LLVMDisposeBuilder(cg->builder);
        cg->builder = NULL;
    }
    if (cg->target_machine) {
        LLVMDisposeTargetMachine(cg->target_machine);
        cg->target_machine = NULL;
    }
    if (cg->module) {
        LLVMDisposeModule(cg->module);
        cg->module = NULL;
    }
    if (cg->context) {
        LLVMContextDispose(cg->context);
        cg->context = NULL;
    }
}
