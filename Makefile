# Short wrapper over CMake: ./Makefile keeps the daily commands short.
BUILD  ?= build
PARENT := $(BUILD)/parent
CHILD  := $(BUILD)/child

all:
	cmake -S . -B $(BUILD) -DCMAKE_BUILD_TYPE=Debug > /dev/null
	cmake --build $(BUILD) -j

run: all
	./$(PARENT)

test: all
	bash ./tests/smoke_test.sh $(abspath $(PARENT)) $(abspath $(CHILD))

clean:
	rm -rf $(BUILD)

.PHONY: all run test clean
