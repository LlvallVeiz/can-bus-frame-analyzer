CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra -Iinclude

LIB_SRC := src/frame.cpp src/candump.cpp src/dbc.cpp src/decode.cpp \
           src/stats.cpp src/json.cpp
BIN     := build/canalyzer
TESTBIN := build/test_canalyzer

all: $(BIN)

$(BIN): src/main.cpp $(LIB_SRC) $(wildcard include/can/*.hpp)
	mkdir -p build
	$(CXX) $(CXXFLAGS) src/main.cpp $(LIB_SRC) -o $@

$(TESTBIN): tests/test_main.cpp $(LIB_SRC) $(wildcard include/can/*.hpp)
	mkdir -p build
	$(CXX) $(CXXFLAGS) tests/test_main.cpp $(LIB_SRC) -o $@

test: $(TESTBIN)
	./$(TESTBIN)

demo: $(BIN)
	./$(BIN) stats examples/drive.log --bitrate 500000
	@echo
	./$(BIN) decode examples/drive.log examples/vehicle.dbc --limit 5
	@echo
	./$(BIN) signals examples/vehicle.dbc

preview: $(BIN)
	python3 tools/make_preview.py

clean:
	rm -rf build

.PHONY: all test demo preview clean
