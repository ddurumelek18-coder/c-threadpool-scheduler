CC      ?= gcc
CFLAGS  := -Wall -Wextra -std=c11 -O2 -Iinclude
LDFLAGS := -pthread

SRCS    := src/min_heap.c src/threadpool.c
TEST    := tests/test_concurrency.c

ifeq ($(OS),Windows_NT)
    TARGET := test_pool.exe
else
    TARGET := test_pool
endif

ifeq ($(findstring sh.exe,$(SHELL)),sh.exe)
    RM_CMD := rm -f
else ifeq ($(OS),Windows_NT)
    RM_CMD := cmd /C del /Q /F
else
    RM_CMD := rm -f
endif

.PHONY: all test tsan clean

all: $(TARGET)

$(TARGET): $(SRCS) $(TEST)
	$(CC) $(CFLAGS) $(SRCS) $(TEST) $(LDFLAGS) -o $(TARGET)

test: $(TARGET)
	./$(TARGET)

# Linux / WSL ortaminda ThreadSanitizer ile veri yarisi analizi
tsan:
	$(CC) -Wall -Wextra -std=c11 -g -O1 -fsanitize=thread -Iinclude $(SRCS) $(TEST) $(LDFLAGS) -o test_tsan
	./test_tsan

clean:
	$(RM_CMD) $(TARGET)
