# snake-c - Makefile
#
#   make            编译 snake（Windows 下生成 snake.exe）
#   make test       编译并运行 tests/ 下的单元测试
#   make selftest   运行 snake --selftest
#   make demo       运行 snake --demo 3
#   make clean      删除可执行文件与目标文件
#
# 只依赖 C11 标准库与平台头文件，没有第三方依赖。

# make 自带的默认 CC 是 cc；这里改成 gcc，同时保留命令行覆盖能力。
ifeq ($(origin CC),default)
CC := gcc
endif

CFLAGS ?= -std=c11 -Wall -Wextra -O2
LDFLAGS ?=
LDLIBS ?=

SRC_DIR := src
TEST_DIR := tests
BUILD_DIR := build

# 2>&1 是为了在 cmd 下把「找不到 uname」的报错吞进变量，避免刷屏。
UNAME_S := $(shell uname -s 2>&1)

# 能拿到 uname 输出，说明有 POSIX shell（Linux / macOS / Git Bash / MSYS）。
ifneq (,$(findstring Linux,$(UNAME_S))$(findstring Darwin,$(UNAME_S))$(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S))$(findstring CYGWIN,$(UNAME_S)))
HAVE_SH := 1
else
HAVE_SH :=
endif

# Windows 上即使是 Git Bash / MSYS，gcc 产出的也是 .exe。
ifneq (,$(findstring MINGW,$(UNAME_S))$(findstring MSYS,$(UNAME_S))$(findstring CYGWIN,$(UNAME_S)))
EXE := .exe
else
EXE :=
endif

ifeq ($(OS),Windows_NT)
EXE := .exe
endif

ifeq ($(HAVE_SH),1)
MKDIR := mkdir -p $(BUILD_DIR)
RUN := ./
else
MKDIR := if not exist $(BUILD_DIR) mkdir $(BUILD_DIR)
RUN :=
endif

TARGET := snake$(EXE)
TEST_GAME := test_game$(EXE)
TEST_RENDER := test_render$(EXE)

SRCS := $(SRC_DIR)/main.c $(SRC_DIR)/game.c $(SRC_DIR)/render.c $(SRC_DIR)/input.c
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))
HEADERS := $(SRC_DIR)/game.h $(SRC_DIR)/render.h $(SRC_DIR)/input.h

.PHONY: all test selftest demo clean

all: $(TARGET)

$(TARGET): $(OBJS)
	$(CC) $(CFLAGS) $(LDFLAGS) -o $@ $(OBJS) $(LDLIBS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c $(HEADERS) | $(BUILD_DIR)
	$(CC) $(CFLAGS) -I$(SRC_DIR) -c $< -o $@

$(BUILD_DIR):
	$(MKDIR)

$(TEST_GAME): $(TEST_DIR)/test_game.c $(TEST_DIR)/test_util.h $(SRC_DIR)/game.c $(SRC_DIR)/game.h
	$(CC) $(CFLAGS) -I$(SRC_DIR) -I$(TEST_DIR) $(TEST_DIR)/test_game.c $(SRC_DIR)/game.c -o $@

$(TEST_RENDER): $(TEST_DIR)/test_render.c $(TEST_DIR)/test_util.h $(SRC_DIR)/render.c $(SRC_DIR)/render.h $(SRC_DIR)/game.c $(SRC_DIR)/game.h
	$(CC) $(CFLAGS) -I$(SRC_DIR) -I$(TEST_DIR) $(TEST_DIR)/test_render.c $(SRC_DIR)/render.c $(SRC_DIR)/game.c -o $@

test: $(TEST_GAME) $(TEST_RENDER)
	$(RUN)$(TEST_GAME)
	$(RUN)$(TEST_RENDER)

selftest: $(TARGET)
	$(RUN)$(TARGET) --selftest

demo: $(TARGET)
	$(RUN)$(TARGET) --demo 3

clean:
ifeq ($(HAVE_SH),1)
	rm -rf $(BUILD_DIR)
	rm -f $(TARGET) $(TEST_GAME) $(TEST_RENDER)
else
	-if exist $(BUILD_DIR) rmdir /s /q $(BUILD_DIR)
	-del /f /q $(TARGET) $(TEST_GAME) $(TEST_RENDER)
endif
