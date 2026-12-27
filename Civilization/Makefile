# Civilization Simulator build / test
# NOTE: source files are UTF-8 encoded; build a copy in an ASCII path if your
# toolchain has trouble with non-ASCII directories.

CXX ?= g++
CXXFLAGS ?= -std=c++14 -I. -O2 -MMD -MP

BUILD_DIR := build
LIB_SRCS := $(filter-out Simulation.cpp,$(wildcard *.cpp) $(wildcard contracts/*.cpp) $(wildcard war/*.cpp))
LIB_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(LIB_SRCS))
APP_OBJS := $(LIB_OBJS) $(BUILD_DIR)/Simulation.o
TEST_SRCS := $(wildcard tests/*.cpp)
TEST_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(TEST_SRCS))
DEPS := $(APP_OBJS:.o=.d) $(TEST_OBJS:.o=.d)

.PHONY: all app test test-asan benchmark hooks-smoke clean

all: app

app: $(APP_OBJS)
	$(CXX) $(CXXFLAGS) -o $(BUILD_DIR)/civsim $(APP_OBJS)

test: $(LIB_OBJS) $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $(BUILD_DIR)/run_tests $(LIB_OBJS) $(TEST_OBJS)
	$(BUILD_DIR)/run_tests

benchmark: app
	tools/benchmark.sh 1000

hooks-smoke: app
	tools/hooks_smoke.sh

# Clean rebuild under AddressSanitizer + UndefinedBehaviorSanitizer.
test-asan:
	$(MAKE) clean
	$(MAKE) CXXFLAGS="$(CXXFLAGS) -g -fsanitize=address,undefined -fno-omit-frame-pointer" test

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	$(RM) -r $(BUILD_DIR)

-include $(DEPS)

