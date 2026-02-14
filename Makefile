# ============================================================
# Makefile для компилятора КоМир (komirc)
# Русскоязычный школьный алгоритмический язык на базе LLVM
# ============================================================

CC       = cc
LLVM_CONFIG ?= $(shell \
  for cfg in llvm-config llvm-config-20 llvm-config-19 llvm-config-18 llvm-config-17 llvm-config-16 llvm-config-15; do \
    if command -v $$cfg >/dev/null 2>&1; then echo $$cfg; break; fi; \
  done)

# Флаги LLVM
LLVM_CFLAGS  = $(shell $(LLVM_CONFIG) --cflags)
LLVM_LDFLAGS = $(shell $(LLVM_CONFIG) --ldflags --libs core analysis bitwriter target native)
LLVM_SYSLIBS = $(shell $(LLVM_CONFIG) --system-libs 2>/dev/null)

# Флаги компиляции
CFLAGS   = -Wall -Wextra -std=c11 -g -Iinclude $(LLVM_CFLAGS)
LDFLAGS  = $(LLVM_LDFLAGS) $(LLVM_SYSLIBS) -lm

# Директории
SRCDIR   = src
INCDIR   = include
BUILDDIR = build
BINDIR   = .

# Исходные файлы
SRCS     = $(SRCDIR)/lexer.c \
           $(SRCDIR)/ast.c \
           $(SRCDIR)/parser.c \
           $(SRCDIR)/semantic.c \
           $(SRCDIR)/codegen.c \
           $(SRCDIR)/main.c

RUNTIME_SRC = $(SRCDIR)/runtime.c

OBJS     = $(patsubst $(SRCDIR)/%.c,$(BUILDDIR)/%.o,$(SRCS))
RUNTIME_OBJ = $(BUILDDIR)/runtime.o

# Имя исполняемого файла компилятора
TARGET   = $(BINDIR)/komirc

# ============================================================
# Цели
# ============================================================

.PHONY: all clean run emit-ir test help

all: $(TARGET)
	@echo "Сборка komirc завершена."

$(TARGET): $(OBJS) | $(BINDIR)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(BUILDDIR)/%.o: $(SRCDIR)/%.c | $(BUILDDIR)
	$(CC) $(CFLAGS) -c $< -o $@

$(RUNTIME_OBJ): $(RUNTIME_SRC) | $(BUILDDIR)
	$(CC) -Wall -Wextra -std=c11 -g -c $< -o $@

$(BUILDDIR):
	mkdir -p $(BUILDDIR)

# Компиляция и запуск примера
run: $(TARGET)
	@if [ -f examples/hello.km ]; then \
		./$(TARGET) examples/hello.km -o /tmp/komir_program && /tmp/komir_program; \
	else \
		echo "Файл examples/hello.km не найден"; \
	fi

# Генерация LLVM IR для примера
emit-ir: $(TARGET)
	@if [ -f examples/hello.km ]; then \
		./$(TARGET) examples/hello.km --emit-ir -o examples/hello.ll; \
		echo "=== LLVM IR ==="; \
		cat examples/hello.ll; \
	else \
		echo "Файл examples/hello.km не найден"; \
	fi

# Тесты
test: $(TARGET) $(RUNTIME_OBJ)
	@echo "=== Запуск тестов ==="
	@passed=0; failed=0; \
	for f in tests/*.km; do \
		[ -f "$$f" ] || continue; \
		name=$$(basename "$$f" .km); \
		echo -n "Тест $$name... "; \
		if ./$(TARGET) "$$f" --emit-ir -o /tmp/komir_test_$$name.ll 2>/tmp/komir_test_err_$$name; then \
			echo "OK (IR)"; \
			passed=$$((passed + 1)); \
		else \
			echo "ОШИБКА"; \
			cat /tmp/komir_test_err_$$name; \
			failed=$$((failed + 1)); \
		fi; \
	done; \
	echo "=== Результат: $$passed пройдено, $$failed провалено ==="

# Очистка
clean:
	rm -rf $(BUILDDIR) $(TARGET)
	rm -f examples/*.ll examples/*.o examples/*.s

# Справка
help:
	@echo "Цели Makefile:"
	@echo "  all       — собрать компилятор komirc"
	@echo "  clean     — удалить артефакты сборки"
	@echo "  run       — собрать и запустить examples/hello.km"
	@echo "  emit-ir   — показать LLVM IR для examples/hello.km"
	@echo "  test      — запустить тесты из tests/"
	@echo "  help      — показать эту справку"
