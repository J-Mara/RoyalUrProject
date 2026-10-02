# Ad-hoc re-signing after link works around the old (clang 12) linker producing
# binaries that current macOS kills on launch. Harmless once the toolchain is updated.
CXX      := clang++
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Wpedantic -MMD -MP -pthread
BUILD    := build

SRC_LIB   := $(filter-out src/main.cpp,$(wildcard src/*.cpp))
SRC_MAIN  := src/main.cpp
SRC_TESTS := $(wildcard tests/*.cpp)

OBJ_LIB   := $(SRC_LIB:%.cpp=$(BUILD)/%.o)
OBJ_MAIN  := $(SRC_MAIN:%.cpp=$(BUILD)/%.o)
OBJ_TESTS := $(SRC_TESTS:%.cpp=$(BUILD)/%.o)

.PHONY: all test clean

all: $(BUILD)/ur $(BUILD)/ur_tests

$(BUILD)/ur: $(OBJ_MAIN) $(OBJ_LIB)
	$(CXX) $(CXXFLAGS) $^ -o $@
	codesign -s - -f $@ 2>/dev/null

$(BUILD)/ur_tests: $(OBJ_TESTS) $(OBJ_LIB)
	$(CXX) $(CXXFLAGS) $^ -o $@
	codesign -s - -f $@ 2>/dev/null

$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -Isrc -c $< -o $@

test: $(BUILD)/ur_tests
	./$(BUILD)/ur_tests

clean:
	rm -rf $(BUILD)

-include $(OBJ_LIB:.o=.d) $(OBJ_MAIN:.o=.d) $(OBJ_TESTS:.o=.d)
