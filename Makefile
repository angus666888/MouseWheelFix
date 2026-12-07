CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Werror -fsanitize=address,undefined -Iinclude

.PHONY: all test clean

all: test

build_tests/test_scroll_inverter: src/core/ScrollDescriptorParser.cpp tests/test_scroll_inverter.cpp
	@mkdir -p build_tests
	$(CXX) $(CXXFLAGS) $^ -o $@

test: build_tests/test_scroll_inverter
	./build_tests/test_scroll_inverter

clean:
	rm -rf build_tests build
