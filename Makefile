CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -Wpedantic
DBGFLAGS := -std=c++20 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer
INC      := -Iinclude
HDRS     := $(wildcard include/tce/*.hpp)

all: build/stress

build/stress: tests/stress.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INC) $< -o $@

build/stress_dbg: tests/stress.cpp $(HDRS) | build
	$(CXX) $(DBGFLAGS) $(INC) $< -o $@

build:
	mkdir -p build

test: build/stress build/stress_dbg
	./build/stress_dbg 3000 1 200
	./build/stress 100000 1000000 300

clean:
	rm -rf build

.PHONY: all test clean
