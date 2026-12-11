CC      := gcc
MPICC   := mpicc
CFLAGS  := -O3 -std=c99 -Wall -Wextra
LDFLAGS := -lm

BIN_DIR := bin
SRC_DIR := src

TARGETS := $(BIN_DIR)/generar_matriz_bin $(BIN_DIR)/primos_secuencial $(BIN_DIR)/primos_paralelo

.PHONY: all clean demo

all: $(TARGETS)

$(BIN_DIR):
	mkdir -p $(BIN_DIR)

$(BIN_DIR)/generar_matriz_bin: $(SRC_DIR)/generar_matriz_bin.c | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $<

$(BIN_DIR)/primos_secuencial: $(SRC_DIR)/primos_secuencial.c | $(BIN_DIR)
	$(CC) $(CFLAGS) -o $@ $< $(LDFLAGS)

$(BIN_DIR)/primos_paralelo: $(SRC_DIR)/primos_paralelo.c | $(BIN_DIR)
	$(MPICC) $(CFLAGS) -o $@ $< $(LDFLAGS)

# Prueba rápida local (matriz 2000x2000, P=4 procesos, peso_master=1.0 en máquina homogénea)
demo: all
	./$(BIN_DIR)/generar_matriz_bin 2000 2000 100000000 matriz_demo.bin
	./$(BIN_DIR)/primos_secuencial matriz_demo.bin
	mpiexec -n 4 ./$(BIN_DIR)/primos_paralelo matriz_demo.bin 1.0
	rm -f matriz_demo.bin

clean:
	rm -rf $(BIN_DIR) *.bin
