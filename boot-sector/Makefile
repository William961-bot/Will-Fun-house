CXX = g++
CXXFLAGS = -std=c++17 -Wall -Wextra -pedantic -O2
LDLIBS = -lsfml-graphics -lsfml-window -lsfml-system

ifeq ($(OS),Windows_NT)
EXT = .exe
endif
TARGET = BootSector$(EXT)
SRCS = $(wildcard src/*.cpp)
OBJS = $(SRCS:src/%.cpp=build/%.o)

.PHONY: all clean selftest
all: $(TARGET)

build:
	mkdir -p build

build/%.o: src/%.cpp $(wildcard src/*.hpp) | build
	$(CXX) $(CXXFLAGS) -c $< -o $@

$(TARGET): $(OBJS)
	$(CXX) $(OBJS) -o $@ $(LDLIBS)

selftest: $(TARGET)
	./$(TARGET) --selftest

clean:
	rm -rf build $(TARGET)
