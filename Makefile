CXX      ?= g++
CXXFLAGS ?= -std=c++20 -O3 -Wall -Wextra -Wpedantic
DBGFLAGS := -std=c++20 -O1 -g -Wall -Wextra -fsanitize=address,undefined -fno-omit-frame-pointer
INC      := -Iinclude
HDRS     := $(wildcard include/tce/*.hpp)

all: build/stress build/bench build/stats build/stress_bic build/bic_error

build/bench: bench/bench.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) -march=native $(INC) $< -o $@

build/stats: tools/stats.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INC) $< -o $@

build/bic_error: tools/bic_error.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INC) $< -o $@

build/stress_bic: tests/stress_bic.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INC) $< -o $@

build/stress: tests/stress.cpp $(HDRS) | build
	$(CXX) $(CXXFLAGS) $(INC) $< -o $@

build/stress_dbg: tests/stress.cpp $(HDRS) | build
	$(CXX) $(DBGFLAGS) $(INC) $< -o $@

build:
	mkdir -p build

test: build/stress build/stress_dbg build/stress_bic
	./build/stress_bic 20000 1 300
	for s in lct poec dtree hdt; do ./build/stress_dbg $$s 3000 1 200 && ./build/stress $$s 100000 1000000 300 || exit 1; done

clean:
	rm -rf build

.PHONY: all test clean
