# Civilization Simulator build / test
# NOTE: source files are GBK encoded; build a copy in an ASCII path if your
# toolchain has trouble with non-ASCII directories.

CXX ?= g++
CXXFLAGS ?= -std=c++14 -I. -O2 -MMD -MP

BUILD_DIR := build
LIB_SRCS := $(filter-out Simulation.cpp,$(wildcard *.cpp) $(wildcard contracts/*.cpp) $(wildcard war/*.cpp))
LIB_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(LIB_SRCS))
APP_OBJS := $(LIB_OBJS) $(BUILD_DIR)/Simulation.o
SANDBOX_SRC := tests/sandbox_evolution.cpp
TEST_SRCS := $(filter-out $(SANDBOX_SRC),$(wildcard tests/*.cpp))
TEST_OBJS := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(TEST_SRCS))
SANDBOX_OBJ := $(patsubst %.cpp,$(BUILD_DIR)/%.o,$(SANDBOX_SRC))
DEPS := $(APP_OBJS:.o=.d) $(TEST_OBJS:.o=.d) $(SANDBOX_OBJ:.o=.d)

.PHONY: all app test sandbox clean

all: app

app: $(APP_OBJS)
	$(CXX) $(CXXFLAGS) -o $(BUILD_DIR)/civsim $(APP_OBJS)

test: $(LIB_OBJS) $(TEST_OBJS)
	$(CXX) $(CXXFLAGS) -o $(BUILD_DIR)/run_tests $(LIB_OBJS) $(TEST_OBJS)
	$(BUILD_DIR)/run_tests

sandbox: $(SANDBOX_OBJ)
	$(CXX) $(CXXFLAGS) -o $(BUILD_DIR)/sandbox_test $(SANDBOX_OBJ)

$(BUILD_DIR)/%.o: %.cpp
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) -c $< -o $@

clean:
	$(RM) -r $(BUILD_DIR)

-include $(DEPS)

