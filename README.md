# Conteo paralelo de números primos con C y MPI

Implementación en C99 y MPI del conteo de números primos sobre matrices de enteros, evaluada sobre un clúster Beowulf de 6 nodos Linux con red Fast Ethernet (100 Mbps). Utiliza un esquema Master/Worker con asignación estática ponderada para compensar nodos heterogéneos y evitar duplicación de memoria en el proceso raíz.

## Compilación y uso

### Requisitos

`gcc` y una implementación de MPI (`openmpi` o `mpich`) en Linux, WSL o macOS.

### Prueba rápida

```bash
make
make demo
```

`make` compila los tres binarios en `bin/`. `make demo` genera una matriz temporal de `2000 x 2000`, ejecuta la versión secuencial y la paralela con 4 procesos (`peso_master = 1.0`), y borra el archivo binario al terminar.

### Ejecución manual

```bash
./bin/generar_matriz_bin 4000 4000 100000000 matriz_4k.bin
./bin/primos_secuencial matriz_4k.bin
mpiexec -n 4 ./bin/primos_paralelo matriz_4k.bin 1.0
```

En máquinas homogéneas corresponde pasar `peso_master = 1.0`. El repositorio incluye además un script portable para ejecutar baterías locales:

```bash
chmod +x scripts/benchmark_local.sh
./scripts/benchmark_local.sh "2000 4000" "2 4" 1.0
```

## Arquitectura

- **Primalidad (`es_primo`):** división tentativa optimizada probando divisores impares hasta `floor(sqrt(n))`, con complejidad `O(sqrt(n))` por elemento e independencia total entre celdas.
- **Distribución (`MPI_Scatter` + `MPI_Scatterv`):** `Rank 0` lee la matriz binaria, calcula los tamaños de bloque y los envía a los workers. En el proceso raíz se pasa `MPI_IN_PLACE` como buffer de recepción para reutilizar el bloque inicial de la matriz ya cargada, sin duplicar el uso de RAM.
- **Balanceo heterogéneo (`peso_master`):** el parámetro `peso_master` en `[0.0, 1.0]` reduce la fracción asignada a `Rank 0` según su rendimiento relativo frente a los workers (`N_master = floor(N * W / (W + P - 1))`). En el clúster evaluado, fijarlo en `0.60` mantuvo el desbalance de tiempo de CPU por debajo del 0,30%.
- **Consolidación (`MPI_Reduce`):** cada proceso suma sus conteos locales y reduce el total con `MPI_SUM` en `Rank 0`.

## Resumen de resultados

Evaluación sobre un clúster Beowulf de 6 nodos (con `peso_master = 0.60` y matrices desde `4000 x 4000` hasta `16000 x 16000`, límite dado por la RAM física disponible en los nodos).

| Dimensión | T_seq (s) | P = 2 (s / S) | P = 4 (s / S) | P = 6 (s / S) | Red P = 6 (s) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| 4000 x 4000 | 81,79 | 52,23 / 1,57x | 23,94 / 3,42x | 16,60 / 4,93x | 1,94 |
| 8000 x 8000 | 327,09 | 208,72 / 1,57x | 96,06 / 3,40x | 66,67 / 4,91x | 8,06 |
| 12000 x 12000 | 735,49 | 469,68 / 1,57x | 216,29 / 3,40x | 150,15 / 4,90x | 18,36 |
| 16000 x 16000 | 1307,51 | 836,28 / 1,56x | 384,76 / 3,40x | 268,99 / 4,86x | 34,82 |

Con `P = 4` se registró la mayor eficiencia (85,0%-85,4%). Con `P = 6` el speedup de cómputo puro llegó a `5,58x` (99,6% del techo físico estimado de `5,60x`), pero la transmisión secuencial por Fast Ethernet (11,7%-14,0% del tiempo total) limitó el speedup global a `4,86x-4,93x`.

<p align="center">
  <img src="results/figures/speedup_hardware_vs_red.png" width="640" alt="Escalabilidad fuerte: speedup frente al límite físico del clúster">
</p>

El análisis completo (metodología, desglose cómputo/red, diagrama de tiempos ociosos y limitaciones de la arquitectura) está documentado en [`docs/benchmarks.md`](docs/benchmarks.md), y los datos originales en [`results/csv/`](results/csv/).

## Estructura del repositorio

```text
mpi-conteo-primos/
├── src/
│   ├── generar_matriz_bin.c       # Generador determinista de matrices binarias
│   ├── primos_secuencial.c        # Implementación secuencial de referencia
│   └── primos_paralelo.c          # Implementación paralela en MPI
├── docs/
│   └── benchmarks.md              # Metodología, análisis de red y limitaciones
├── scripts/
│   └── benchmark_local.sh         # Script portable para pruebas locales
├── results/
│   ├── csv/                       # Mediciones del clúster
│   └── figures/                   # Gráficos de speedup y desglose cómputo/red
├── Makefile
├── .gitignore
└── README.md
```

---

Proyecto desarrollado en equipo para la asignatura Computación Paralela (UTN, Facultad Regional Mendoza).
