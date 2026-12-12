#!/usr/bin/env bash
# benchmark_local.sh - Ejecución rápida y reproducible de pruebas secuenciales y MPI en local
#
# Uso:
#   ./scripts/benchmark_local.sh [DIMENSIONES] [PROCESOS] [PESO_MASTER]
#
# Ejemplo:
#   ./scripts/benchmark_local.sh "2000 4000" "2 4" 1.0

set -euo pipefail

cd "$(dirname "$0")/.."

DIMENSIONES="${1:-2000 4000}"
PROCESOS="${2:-2 4}"
PESO_MASTER="${3:-1.0}"
VMAX=100000000

echo "==> Compilando binarios..."
make all

for dim in $DIMENSIONES; do
    MATRIZ="matriz_${dim}x${dim}.bin"
    echo ""
    echo "=========================================================="
    echo " Matriz ${dim}x${dim} (vmax=${VMAX}, peso_master=${PESO_MASTER})"
    echo "=========================================================="

    ./bin/generar_matriz_bin "$dim" "$dim" "$VMAX" "$MATRIZ"

    echo ""
    echo "--- Secuencial ---"
    ./bin/primos_secuencial "$MATRIZ"

    for p in $PROCESOS; do
        echo ""
        echo "--- Paralelo (P=${p}) ---"
        mpiexec -n "$p" ./bin/primos_paralelo "$MATRIZ" "$PESO_MASTER"
    done

    rm -f "$MATRIZ"
done

echo ""
echo "==> Benchmark finalizado."
