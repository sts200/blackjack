CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
PKGS      = gtkmm-4.0 sdl3

PKG_CFLAGS := $(shell pkg-config --cflags $(PKGS))
PKG_LIBS   := $(shell pkg-config --libs $(PKGS))

SRC_DIR   = src
TEST_DIR  = tests
BUILD_DIR = build
SRCS      = $(shell find $(SRC_DIR) -name '*.cpp')
OBJS      = $(SRCS:$(SRC_DIR)/%.cpp=$(BUILD_DIR)/%.o)

# ---------------------------------------------------------------- tests
# Test files live in tests/, mirroring src/ (src/model/card.cpp is tested by
# tests/model/card_test.cpp). Every *_test.cpp is picked up automatically.
# Tests link only the GUI-free code below, so they run without a display.
TEST_SRCS   = $(shell find $(TEST_DIR) -name '*_test.cpp')
TEST_OBJS   = $(TEST_SRCS:$(TEST_DIR)/%.cpp=$(BUILD_DIR)/tests/%.o)
TESTED_OBJS = $(filter $(BUILD_DIR)/model/%,$(OBJS))
TEST_BIN    = $(BUILD_DIR)/run_tests
GTEST_CFLAGS := $(shell pkg-config --cflags gtest_main)
GTEST_LIBS   := $(shell pkg-config --libs gtest_main)

DEPS = $(OBJS:.o=.d) $(TEST_OBJS:.o=.d)

blackjack: $(OBJS) compile_commands.json
	$(CXX) $(CXXFLAGS) $(OBJS) -o $@ $(PKG_LIBS)

$(BUILD_DIR)/tests/%.o: $(TEST_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -I$(SRC_DIR) $(GTEST_CFLAGS) -MMD -MP -c $< -o $@

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -I$(SRC_DIR) $(PKG_CFLAGS) -MMD -MP -c $< -o $@

$(TEST_BIN): $(TEST_OBJS) $(TESTED_OBJS)
	$(CXX) $(CXXFLAGS) $^ -o $@ $(GTEST_LIBS)

# Run all tests. Pass a filter to run some: make test T='Evaluate.*'
test: $(TEST_BIN) compile_commands.json
	./$(TEST_BIN) $(if $(T),--gtest_filter='$(T)')

# Compilation database for clangd (go-to-definition, completion in editors).
compile_commands.json: Makefile $(SRCS) $(TEST_SRCS)
	@echo '[' > $@
	@first=1; for f in $(SRCS); do \
		[ $$first = 1 ] || echo ',' >> $@; first=0; \
		printf '{"directory":"%s","file":"%s","command":"%s %s -I%s %s -c %s"}' \
			"$(CURDIR)" "$(CURDIR)/$$f" "$(CXX)" "$(CXXFLAGS)" "$(SRC_DIR)" "$(PKG_CFLAGS)" "$$f" >> $@; \
	done; \
	for f in $(TEST_SRCS); do \
		echo ',' >> $@; \
		printf '{"directory":"%s","file":"%s","command":"%s %s -I%s %s -c %s"}' \
			"$(CURDIR)" "$(CURDIR)/$$f" "$(CXX)" "$(CXXFLAGS)" "$(SRC_DIR)" "$(GTEST_CFLAGS)" "$$f" >> $@; \
	done
	@echo ']' >> $@
	@echo "wrote $@"

run: blackjack
	./blackjack

clean:
	rm -rf $(BUILD_DIR) blackjack

-include $(DEPS)

.PHONY: run test clean
