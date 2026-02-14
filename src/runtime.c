/*
 * runtime.c — Библиотека времени выполнения для КоМир
 *
 * Содержит функции ввода/вывода и стандартную математическую библиотеку.
 * Линкуется с результирующей программой.
 */

#include <stdio.h>
#include <stdlib.h>
#include <math.h>

/* ===== Функции вывода ===== */

void komir_print_int(long long value) {
    printf("%lld", value);
}

void komir_print_float(double value) {
    printf("%g", value);
}

void komir_print_string(const char *s) {
    printf("%s", s);
}

void komir_print_bool(int value) {
    printf("%s", value ? "да" : "нет");
}

void komir_print_newline(void) {
    printf("\n");
}

/* ===== Функции ввода ===== */

long long komir_input_int(void) {
    long long val;
    if (scanf("%lld", &val) != 1) {
        fprintf(stderr, "Ошибка ввода: ожидалось целое число\n");
        exit(1);
    }
    return val;
}

double komir_input_float(void) {
    double val;
    if (scanf("%lf", &val) != 1) {
        fprintf(stderr, "Ошибка ввода: ожидалось вещественное число\n");
        exit(1);
    }
    return val;
}

/* ===== Утверждения ===== */

void komir_assert(int condition, int line) {
    if (!condition) {
        fprintf(stderr, "Утверждение не выполнено в строке %d\n", line);
        exit(2);
    }
}

/* ===== Математические функции (обёртки) ===== */

double komir_sqrt(double x) { return sqrt(x); }
double komir_abs(double x) { return fabs(x); }
long long komir_iabs(long long x) { return x < 0 ? -x : x; }
double komir_sin(double x) { return sin(x); }
double komir_cos(double x) { return cos(x); }
double komir_tg(double x) { return tan(x); }
double komir_ctg(double x) { return 1.0 / tan(x); }
double komir_arcsin(double x) { return asin(x); }
double komir_arccos(double x) { return acos(x); }
double komir_arctg(double x) { return atan(x); }
double komir_ln(double x) { return log(x); }
double komir_lg(double x) { return log10(x); }
double komir_exp(double x) { return exp(x); }
long long komir_int(double x) { return (long long)x; }
double komir_max(double a, double b) { return a > b ? a : b; }
double komir_min(double a, double b) { return a < b ? a : b; }
double komir_pow(double base, double exp_val) { return pow(base, exp_val); }
