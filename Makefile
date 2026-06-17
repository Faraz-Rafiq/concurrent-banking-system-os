# ============================================================
# Makefile — Concurrent Banking System (Windows/WSL compatible)
# ============================================================

CC      = gcc
CFLAGS  = -Wall -Wextra -g -pthread -I include
LDFLAGS = -pthread

TARGET  = bank

# ── Explicit object targets (no pattern rules) ──────────────
OBJS = src/main.o \
       src/logger.o \
       src/accounts.o \
       src/scheduler.o \
       src/banker.o \
       src/ipc.o \
       src/memory.o \
       src/customer.o

.PHONY: all clean run

all: $(TARGET)

# ── Link step ───────────────────────────────────────────────
$(TARGET): $(OBJS)
	$(CC) $(LDFLAGS) -o $(TARGET) $(OBJS)
	@echo "Build successful -> ./$(TARGET)"

# ── Compile each .c explicitly ──────────────────────────────
src/main.o: src/main.c include/banking.h
	$(CC) $(CFLAGS) -c src/main.c -o src/main.o

src/logger.o: src/logger.c include/banking.h
	$(CC) $(CFLAGS) -c src/logger.c -o src/logger.o

src/accounts.o: src/accounts.c include/banking.h
	$(CC) $(CFLAGS) -c src/accounts.c -o src/accounts.o

src/scheduler.o: src/scheduler.c include/banking.h
	$(CC) $(CFLAGS) -c src/scheduler.c -o src/scheduler.o

src/banker.o: src/banker.c include/banking.h
	$(CC) $(CFLAGS) -c src/banker.c -o src/banker.o

src/ipc.o: src/ipc.c include/banking.h
	$(CC) $(CFLAGS) -c src/ipc.c -o src/ipc.o

src/memory.o: src/memory.c include/banking.h
	$(CC) $(CFLAGS) -c src/memory.c -o src/memory.o

src/customer.o: src/customer.c include/banking.h
	$(CC) $(CFLAGS) -c src/customer.c -o src/customer.o

# ── Run ─────────────────────────────────────────────────────
run: all
	@mkdir -p logs
	./$(TARGET)

# ── Clean ───────────────────────────────────────────────────
clean:
	rm -f $(OBJS) $(TARGET)
	rm -f logs/*.log
