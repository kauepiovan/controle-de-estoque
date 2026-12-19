CC       := gcc
CFLAGS   := -std=c11 -Wall -Wextra -Wpedantic -Werror -Wshadow \
            -Wconversion -Wsign-conversion -Wformat=2 \
            -Wstrict-prototypes -Wnull-dereference -Iinclude -g
DEPFLAGS := -MMD -MP
SANFLAGS := -fsanitize=address,undefined -fno-omit-frame-pointer
ANFLAGS  := -fanalyzer

GTK_PKG    := gtk4
GTK_CFLAGS := $(subst -I,-isystem ,$(shell pkg-config --cflags $(GTK_PKG) 2>/dev/null))
GTK_LIBS   := $(shell pkg-config --libs $(GTK_PKG) 2>/dev/null)

BIN_DIR  := bin
OBJ_DIR  := obj

APP_BIN  := $(BIN_DIR)/crud_estoque
GUI_BIN  := $(BIN_DIR)/crud_estoque_gui
TEST_BIN := $(BIN_DIR)/test_inventory
SAN_BIN  := $(BIN_DIR)/test_inventory_san

CORE_SRCS := src/inventory.c src/storage.c
APP_SRCS  := $(CORE_SRCS) src/cli.c src/main.c
GUI_SRCS  := $(CORE_SRCS) src/gui.c src/main_gui.c
TEST_SRCS := $(CORE_SRCS) tests/test_inventory.c

APP_OBJS  := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(APP_SRCS))
CORE_OBJS := $(patsubst src/%.c,$(OBJ_DIR)/%.o,$(CORE_SRCS))
GUI_OBJS  := $(CORE_OBJS) $(OBJ_DIR)/gui.o $(OBJ_DIR)/main_gui.o
DEPS      := $(APP_OBJS:.o=.d) $(OBJ_DIR)/gui.d $(OBJ_DIR)/main_gui.d

.PHONY: all run gui run-gui check-gui-deps test analyze analyze-gui test-san clean

all: $(APP_BIN)

$(BIN_DIR) $(OBJ_DIR):
	mkdir -p $@

$(OBJ_DIR)/%.o: src/%.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) $(DEPFLAGS) -c $< -o $@

$(OBJ_DIR)/gui.o: src/gui.c | $(OBJ_DIR)
	$(CC) $(CFLAGS) $(DEPFLAGS) $(GTK_CFLAGS) -c $< -o $@

$(APP_BIN): $(APP_OBJS) | $(BIN_DIR)
	$(CC) $(CFLAGS) $^ -o $@

run: $(APP_BIN)
	./$(APP_BIN)

check-gui-deps:
	@pkg-config --exists $(GTK_PKG) || ( \
		echo "[Erro] Pacote de desenvolvimento '$(GTK_PKG)' nao encontrado via pkg-config."; \
		echo "       Instale no Fedora:        sudo dnf install gtk4-devel"; \
		echo "       Instale no Ubuntu/Debian: sudo apt install libgtk-4-dev"; \
		exit 1 )

$(GUI_BIN): check-gui-deps $(GUI_OBJS) | $(BIN_DIR)
	$(CC) $(CFLAGS) $(GUI_OBJS) -o $@ $(GTK_LIBS)

gui: $(GUI_BIN)

run-gui: $(GUI_BIN)
	./$(GUI_BIN)

$(TEST_BIN): $(TEST_SRCS) include/inventory.h include/storage.h | $(BIN_DIR)
	$(CC) $(CFLAGS) $(TEST_SRCS) -o $@

test: $(TEST_BIN)
	./$(TEST_BIN)

analyze:
	$(CC) $(CFLAGS) $(ANFLAGS) -fsyntax-only $(APP_SRCS) src/main_gui.c tests/test_inventory.c
	@echo "[OK] Analise estatica GCC (-fanalyzer) concluida sem alertas."

analyze-gui: check-gui-deps
	$(CC) $(CFLAGS) $(ANFLAGS) $(GTK_CFLAGS) -fsyntax-only src/gui.c
	@echo "[OK] Analise estatica GCC (-fanalyzer) da GUI concluida sem alertas."

test-san: | $(BIN_DIR)
	$(CC) $(CFLAGS) $(SANFLAGS) $(TEST_SRCS) -o $(SAN_BIN)
	./$(SAN_BIN)

clean:
	rm -rf $(BIN_DIR) $(OBJ_DIR)

-include $(DEPS)
