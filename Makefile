CXX ?= g++
CXXFLAGS ?= -std=c++17 -D_POSIX_C_SOURCE=200809L -Wall -Wextra -Wpedantic -Iinclude

CONFIG ?= debug
ifeq ($(CONFIG),release)
	CXXFLAGS += -O2 -DNDEBUG
else
	CXXFLAGS += -g -O0
endif

BUILD_DIR = build/$(CONFIG)
BIN = $(BUILD_DIR)/msh
TEST_BIN = $(BUILD_DIR)/test_shell

SHELL_SRCS = \
	src/lexer.cpp \
	src/parser.cpp \
	src/expander.cpp \
	src/jobs.cpp \
	src/builtins.cpp \
	src/executor.cpp \
	src/shell.cpp

SHELL_OBJS = $(patsubst src/%.cpp,$(BUILD_DIR)/%.o,$(SHELL_SRCS))
MAIN_OBJ = $(BUILD_DIR)/main.o
TEST_OBJ = $(BUILD_DIR)/test_shell.o

.PHONY: all debug release run test clean help

all: $(BIN)

debug:
	$(MAKE) CONFIG=debug all

release:
	$(MAKE) CONFIG=release all

$(BUILD_DIR):
	mkdir -p $(BUILD_DIR)

$(BUILD_DIR)/%.o: src/%.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BUILD_DIR)/test_shell.o: tests/test_shell.cpp | $(BUILD_DIR)
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(BIN): $(SHELL_OBJS) $(MAIN_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

$(TEST_BIN): $(SHELL_OBJS) $(TEST_OBJ)
	$(CXX) $(CXXFLAGS) $^ -o $@

run: $(BIN)
	./$(BIN)

test: $(BIN) $(TEST_BIN)
	./$(TEST_BIN)
	bash tests/run_integration.sh ./$(BIN)

clean:
	rm -rf build

help:
	@echo "Targets: all, debug, release, run, test, clean, help"
	@echo "Example: make CONFIG=release && make test"