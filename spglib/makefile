DEPS_DIR ?= ../deps
LIB_DIR  := $(DEPS_DIR)/lib
INCLUDE_DIR := $(DEPS_DIR)/include

CC := g++
CFLAGS := -O2 -fPIC -I$(INCLUDE_DIR)

SRCS := $(wildcard *.c)
OBJS := $(SRCS:.c=.o)

TARGET := libspg.a

.PHONY: all clean install

all: $(TARGET)

$(TARGET): $(OBJS)
	ar -cr $@ $^

%.o: %.c
	$(CC) $(CFLAGS) -c $< -o $@

install: $(TARGET)
	@mkdir -p $(LIB_DIR) $(INCLUDE_DIR)/spglib
	cp $(TARGET) $(LIB_DIR)/
	cp -r *.h $(INCLUDE_DIR)/spglib/

clean:
	rm -f $(OBJS) $(TARGET)

