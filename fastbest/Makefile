# FastBEST build. Needs a C++17 compiler and an RE2 *source tree* built with `make` (FastBEST uses RE2's parse tree,
# whose headers are not installed by distribution packages). scripts/get_re2.sh fetches and builds RE2 2023-03-01.
RE2_DIR   ?= third_party/re2
CXX       ?= g++
CXXFLAGS  ?= -O3 -march=native -DNDEBUG
CXXFLAGS  += -std=c++17 -Wall -Wextra -Wno-unused-parameter -Wno-sign-compare -Iinclude -I$(RE2_DIR)
LDLIBS     = $(RE2_DIR)/obj/libre2.a -pthread
HEADERS    = $(wildcard include/fastbest/*.hpp)

all: bin/fastbest bin/test_fastbest bin/fbbench
bin/fastbest: src/fastbest_cli.cpp $(HEADERS) | bin ; $(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)
bin/test_fastbest: tests/test_fastbest.cpp $(HEADERS) | bin ; $(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)
bin/fbbench: bench/fbbench.cpp $(HEADERS) | bin ; $(CXX) $(CXXFLAGS) $< -o $@ $(LDLIBS)
bin: ; mkdir -p bin
test: bin/test_fastbest bin/fastbest
	./bin/test_fastbest
	./tests/cli_test.sh
clean: ; rm -rf bin
.PHONY: all test clean

# Selection and preparation tests, independent of RE2.
bin/test_core: tests/test_core.cpp $(HEADERS) | bin ; $(CXX) $(CXXFLAGS) $< -o $@ -pthread
test-core: bin/test_core
	./bin/test_core
.PHONY: test-core
