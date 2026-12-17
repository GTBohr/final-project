CXX      ?= clang++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2 -I src
LDFLAGS  ?=

SRC := $(wildcard *.cpp) $(wildcard src/*.cpp)
TARGET := calc

.PHONY: all run clean

all: $(TARGET)

$(TARGET): $(SRC)
	$(CXX) $(CXXFLAGS) -o $@ $(SRC) $(LDFLAGS)

run: $(TARGET)
	./$(TARGET)

clean:
	rm -f $(TARGET)
