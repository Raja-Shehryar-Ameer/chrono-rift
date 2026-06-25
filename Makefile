CXX      = g++
CXXFLAGS = -Wall -Wextra -std=c++17 -pthread
LIBS     = -lncurses -lrt

COMMON_SRC = executable/shared_state.cpp executable/inventory.cpp

all: bin/arbiter bin/hip bin/asp bin/client
	@echo "=== Build complete. Run: cd bin && ./arbiter ==="

bin/arbiter: arbiter/arbiter.cpp arbiter/scheduler.cpp arbiter/game_logic.cpp \
             arbiter/renderer.cpp arbiter/deadlock.cpp $(COMMON_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LIBS)
	@chmod +x $@

bin/hip: hip/hip.cpp hip/input_handler.cpp $(COMMON_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LIBS)
	@chmod +x $@

bin/asp: asp/asp.cpp asp/npc_ai.cpp $(COMMON_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LIBS)
	@chmod +x $@

bin/client: client.cpp $(COMMON_SRC)
	@mkdir -p bin
	$(CXX) $(CXXFLAGS) $^ -o $@ $(LIBS)
	@chmod +x $@

clean:
	rm -rf bin/

.PHONY: all clean
