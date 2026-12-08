# Any C++17 compiler works (tested with Apple clang 12, recent clang and g++).
# `make CXX=g++` to choose one; the default is the system's c++.
ifeq ($(origin CXX),default)
CXX := c++
endif
CXXFLAGS := -std=c++17 -O3 -Wall -Wextra -Wpedantic -MMD -MP -pthread
BUILD    := build

# On macOS, ad-hoc re-sign after linking: binaries from older Apple linkers (e.g. clang 12)
# are otherwise killed on launch by current macOS. A no-op elsewhere.
ifeq ($(shell uname -s),Darwin)
SIGN = codesign -s - -f $@ 2>/dev/null
else
SIGN = @true
endif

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
	$(SIGN)

$(BUILD)/ur_tests: $(OBJ_TESTS) $(OBJ_LIB)
	$(CXX) $(CXXFLAGS) $^ -o $@
	$(SIGN)

# -iquote (not -I): src/features.h must not shadow glibc's <features.h>.
$(BUILD)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -iquote src -c $< -o $@

test: $(BUILD)/ur_tests
	./$(BUILD)/ur_tests

clean:
	rm -rf $(BUILD)

-include $(OBJ_LIB:.o=.d) $(OBJ_MAIN:.o=.d) $(OBJ_TESTS:.o=.d)
