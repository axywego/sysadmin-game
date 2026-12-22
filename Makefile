CXX      ?= g++
CXXFLAGS ?= -std=c++17 -O2 -Wall -Wextra
RAY_CFLAGS := $(shell pkg-config --cflags raylib)
RAY_LIBS   := $(shell pkg-config --libs raylib)
INC        := -Isrc

# Модули прототипа (см. README.md → «Архитектура»)
SRC := main.cpp \
       src/network.cpp \
       src/cli.cpp \
       src/config.cpp \
       src/tickets.cpp \
       src/world.cpp \
       src/player.cpp \
       src/app.cpp \
       src/ui.cpp \
       src/laptop.cpp
OBJ := $(SRC:.cpp=.o)
DEP := $(OBJ:.o=.d)

all: sao

sao: $(OBJ)
	$(CXX) $(CXXFLAGS) $(OBJ) -o sao $(RAY_LIBS) -lm -lpthread -ldl

%.o: %.cpp
	$(CXX) $(CXXFLAGS) $(INC) $(RAY_CFLAGS) -MMD -MP -c $< -o $@

-include $(DEP)

run: sao
	./sao

selftest: sao
	./sao --selftest

clean:
	rm -f sao $(OBJ) $(DEP)

.PHONY: all run selftest clean
