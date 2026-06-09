CXX ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Wpedantic

.PHONY: all clean test ui

all: compiler

compiler: src/compiler.cpp
	$(CXX) $(CXXFLAGS) $< -o $@

test: compiler
	bash tests/run_tests.sh

ui: compiler
	python3 web/server.py

clean:
	rm -f compiler a.out *.s generated.c
	rm -rf tests/tmp
	rm -rf web/__pycache__ tests/__pycache__
