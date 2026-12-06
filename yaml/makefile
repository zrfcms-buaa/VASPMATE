DEPS_DIR ?= ../deps
LIB_DIR  := $(DEPS_DIR)/lib
INCLUDE_DIR := $(DEPS_DIR)/include

CXX := g++
CXXFLAGS := -O2 -fPIC -std=c++11 -I./include -I$(INCLUDE_DIR)

SRCS := $(wildcard src/*.cpp)
OBJS := $(SRCS:.cpp=.o)

TARGET := libyaml-cpp.a

.PHONY: all clean install

all: $(TARGET)

$(TARGET): $(OBJS)
	ar -cr $@ $^

%.o: %.cpp
	$(CXX) $(CXXFLAGS) -c $< -o $@

install: $(TARGET)
	@mkdir -p $(LIB_DIR) $(INCLUDE_DIR)
	cp $(TARGET) $(LIB_DIR)/
	cp -r include/yaml-cpp $(INCLUDE_DIR)/

clean:
	rm -f $(OBJS) $(TARGET)

