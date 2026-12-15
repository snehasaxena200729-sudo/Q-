# QEngine - build, test, benchmark.  See README.md.
CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -g -Wall -Wextra -Wpedantic
INCLUDES  = -Iinclude -Isrc/ds -Isrc/backends
BUILD     = build
PYTHON   ?= python3
ASANFLAGS = -std=c++17 -O1 -g -fsanitize=address,undefined -fno-sanitize-recover=all -fno-omit-frame-pointer

LIB_SRC = $(wildcard src/ds/*.cpp) $(wildcard src/backends/*.cpp) src/engine/queue_engine.cpp
LIB_OBJ = $(patsubst %.cpp,$(BUILD)/obj/%.o,$(LIB_SRC))
HEADERS = $(wildcard include/*.h src/ds/*.h src/backends/*.h)

.PHONY: all test asan demo demo-script bench bench-quick report plots wasm clean

all: $(BUILD)/demo $(BUILD)/test_structures $(BUILD)/test_differential $(BUILD)/bench

$(BUILD)/obj/%.o: %.cpp $(HEADERS)
	@mkdir -p $(dir $@)
	$(CXX) $(CXXFLAGS) $(INCLUDES) -c $< -o $@

$(BUILD)/libqengine.a: $(LIB_OBJ)
	ar rcs $@ $^

$(BUILD)/demo: src/app/demo.cpp $(BUILD)/libqengine.a
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(BUILD)/libqengine.a -o $@
$(BUILD)/test_structures: tests/test_structures.cpp $(BUILD)/libqengine.a
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(BUILD)/libqengine.a -o $@
$(BUILD)/test_differential: tests/test_differential.cpp $(BUILD)/libqengine.a
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(BUILD)/libqengine.a -o $@
$(BUILD)/bench: bench/bench.cpp $(BUILD)/libqengine.a
	$(CXX) $(CXXFLAGS) $(INCLUDES) $< $(BUILD)/libqengine.a -o $@

test: $(BUILD)/test_structures $(BUILD)/test_differential
	./$(BUILD)/test_structures
	./$(BUILD)/test_differential

# The tests rebuilt with AddressSanitizer and UndefinedBehaviorSanitizer.
asan:
	@mkdir -p $(BUILD)/asan
	$(CXX) $(ASANFLAGS) $(INCLUDES) tests/test_structures.cpp $(LIB_SRC) -o $(BUILD)/asan/test_structures
	$(CXX) $(ASANFLAGS) $(INCLUDES) tests/test_differential.cpp $(LIB_SRC) -o $(BUILD)/asan/test_differential
	./$(BUILD)/asan/test_structures
	./$(BUILD)/asan/test_differential --ops 50000

demo: $(BUILD)/demo
	./$(BUILD)/demo --backend fenwick --policy FAIR

demo-script: $(BUILD)/demo
	./$(BUILD)/demo --backend fenwick --policy FAIR --echo < src/app/demo_script.txt

bench: $(BUILD)/bench
	@mkdir -p results
	./$(BUILD)/bench --out results

bench-quick: $(BUILD)/bench
	@mkdir -p results
	./$(BUILD)/bench --quick --out results

report:
	$(PYTHON) tools/report.py results

plots:
	$(PYTHON) tools/plot.py results

# WebAssembly build of the engine for the presentation page and the website (needs Emscripten's em++).
wasm: web/qengine.js

web/qengine.js: web/bindings.cpp $(LIB_SRC) $(HEADERS)
	em++ -std=c++17 -O2 -fexceptions $(INCLUDES) web/bindings.cpp $(LIB_SRC) -lembind \
	  -sMODULARIZE=1 -sEXPORT_NAME=createQEngine -sENVIRONMENT=web,node -sALLOW_MEMORY_GROWTH=1 \
	  -sSINGLE_FILE=1 -o web/qengine.js
	mkdir -p ../public/qengine/web
	cp web/qengine.js web/index.html ../public/qengine/web/  # the copy the website serves

clean:
	rm -rf $(BUILD)
