CXX      ?= c++
CXXFLAGS ?= -std=c++17 -Wall -Wextra -O2
PYTHON   ?= python3
TARGET   := calc

.PHONY: all run test clean
all: $(TARGET)

$(TARGET): calculator.cpp Makefile
	$(CXX) $(CPPFLAGS) $(CXXFLAGS) $(LDFLAGS) -o $@ $< $(LDLIBS)

run: $(TARGET)
	./$(TARGET)

test: $(TARGET)
	$(PYTHON) test_function.py

clean:
	rm -f $(TARGET)
