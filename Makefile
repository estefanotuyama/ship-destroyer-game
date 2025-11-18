CC := gcc
TARGET := game
SRC_DIR := src
BUILD_DIR := build

SRCS := $(wildcard $(SRC_DIR)/*.c)
OBJS := $(patsubst $(SRC_DIR)/%.c,$(BUILD_DIR)/%.o,$(SRCS))

SDL_CFLAGS := $(shell pkg-config --cflags sdl2 2>/dev/null)
SDL_LIBS := $(shell pkg-config --libs sdl2 2>/dev/null)

ifeq ($(strip $(SDL_CFLAGS)),)
SDL_CFLAGS := $(shell sdl2-config --cflags 2>/dev/null)
endif

ifeq ($(strip $(SDL_LIBS)),)
SDL_LIBS := $(shell sdl2-config --libs 2>/dev/null)
endif

ifeq ($(strip $(SDL_CFLAGS)),)
SDL_CFLAGS := -I/usr/include/SDL2 -I/usr/local/include/SDL2 -D_REENTRANT
$(warning Não foi possível obter SDL2 cflags automaticamente. Usando caminhos padrão.)
endif

ifeq ($(strip $(SDL_LIBS)),)
SDL_LIBS := -lSDL2
$(warning Não foi possível obter SDL2 libs automaticamente. Usando -lSDL2 como padrão.)
endif

CFLAGS := -Wall -Wextra -Wpedantic -std=c11 -D_POSIX_C_SOURCE=200809L -Isrc $(SDL_CFLAGS) -pthread
LDFLAGS := $(SDL_LIBS) -pthread

$(TARGET): $(OBJS)
	$(CC) $(OBJS) -o $@ $(LDFLAGS)

$(BUILD_DIR)/%.o: $(SRC_DIR)/%.c
	@mkdir -p $(BUILD_DIR)
	$(CC) $(CFLAGS) -c $< -o $@

.PHONY: clean run

run: $(TARGET)
	./$(TARGET) $(ARGS)

clean:
	rm -rf $(BUILD_DIR) $(TARGET)
