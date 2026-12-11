<picture>
  <source media="(prefers-color-scheme: dark)" srcset="./assets/header-dark.svg" />
  <source media="(prefers-color-scheme: light)" srcset="./assets/header-light.svg" />
  <img alt="mpi-conteo-primos" src="./assets/header-light.svg" width="380" />
</picture>

![C99](https://img.shields.io/badge/C-C99-00599C?style=flat&logo=c&logoColor=white)
![MPI](https://img.shields.io/badge/MPI-OpenMPI%20%7C%20MPICH-2E7D32?style=flat)
![Linux](https://img.shields.io/badge/Linux-Beowulf%20Cluster-FCC624?style=flat&logo=linux&logoColor=black)

Implementación en C99 y MPI del conteo de números primos sobre matrices de enteros, evaluada sobre un clúster Beowulf de 6 nodos Linux con red Fast Ethernet (100 Mbps). Utiliza un esquema Master/Worker con asignación estática ponderada para compensar la diferencia de rendimiento entre nodos.

[Compilación y uso](#compilación-y-uso) · [Arquitectura](#arquitectura) · [Resultados](#resumen-de-resultados) · [Análisis completo](docs/benchmarks.md)

## Compilación y uso

### Requisitos

`gcc` y una implementación de MPI (`openmpi` o `mpich`) en Linux, WSL o macOS.

### Compilación y prueba rápida

```bash
make        # Compila los tres binarios en ./bin/
make demo   # Genera matriz 2000x2000, corre secuencial + MPI (P=4) y limpia
make clean  # Elimina ./bin/ y archivos .bin temporales
```

### Referencia de comandos y argumentos

| Programa | Sintaxis | Argumentos |
| :--- | :--- | :--- |
| **Generador** | `./bin/generar_matriz_bin <M> <R> <vmax> [salida.bin]` | `M`, `R`: filas y columnas (> 0)<br>`vmax`: cota superior exclusiva, genera enteros en `[0, vmax)`<br>`salida.bin`: ruta de salida (opcional, por defecto `matriz.bin`) |
| **Secuencial** | `./bin/primos_secuencial <archivo.bin>` | `archivo.bin`: matriz binaria de entrada |
| **Paralelo (MPI)** | `mpiexec -n <P> ./bin/primos_paralelo <archivo.bin> <peso_master>` | `P`: cantidad de procesos (`P >= 2`, 1 master + `P-1` workers)<br>`archivo.bin`: matriz binaria de entrada<br>`peso_master`: peso relativo del proceso raíz en `[0.0, 1.0]` |
| **Benchmark local** | `./scripts/benchmark_local.sh [dims] [procs] [peso]` | `dims`: lista de dimensiones entre comillas (por defecto `"2000 4000"`)<br>`procs`: lista de valores de `P` (por defecto `"2 4"`)<br>`peso`: valor de `peso_master` (por defecto `1.0`) |

El formato de entrada binario consta de una cabecera de dos enteros (`int M`, `int R`) seguida de `M * R` enteros `int` contiguos en orden por filas.

> [!NOTE]
> El parámetro `peso_master` ajusta la carga relativa de `Rank 0` frente a un worker (`1.0` reparte en partes iguales). En una PC o clúster homogéneo corresponde usar `1.0`; en el clúster Beowulf evaluado se usó `0.60` para compensar la sobrecarga de servicios del nodo maestro.

### Ejemplo de ejecución manual

```bash
./bin/generar_matriz_bin 4000 4000 100000000 matriz_4k.bin
./bin/primos_secuencial matriz_4k.bin
mpiexec -n 6 ./bin/primos_paralelo matriz_4k.bin 0.60
```

<details>
<summary>Ver ejemplo de salida real (4000 x 4000, P = 6, peso_master = 0.60)</summary>

```text
--- DETALLE POR PROCESO ---
[Rank 0] Elem: 1714285 | Dist (Scatter): 1.944452 s | Cómputo: 14.654562 s | Reduce+Espera: 0.000132 s
[Rank 1] Elem: 2857143 | Dist (Scatter): 0.241578 s | Cómputo: 14.594609 s | Reduce+Espera: 0.000065 s
[Rank 2] Elem: 2857143 | Dist (Scatter): 0.483445 s | Cómputo: 14.599319 s | Reduce+Espera: 0.254058 s
[Rank 3] Elem: 2857143 | Dist (Scatter): 0.734624 s | Cómputo: 14.602620 s | Reduce+Espera: 0.000066 s
[Rank 4] Elem: 2857143 | Dist (Scatter): 0.975914 s | Cómputo: 14.567168 s | Reduce+Espera: 1.050636 s
[Rank 5] Elem: 2857143 | Dist (Scatter): 1.947303 s | Cómputo: 14.646620 s | Reduce+Espera: 0.000065 s

--- RESULTADOS CÁLCULO PARALELO (filas=4000, columnas=4000, P=6, peso_master=0.60) ---
Cantidad de primos:                923828
Tiempo Total Paralelo (T_p):       16.599146 s
  - Distribución (Master):         1.944452 s
  - Cómputo Máximo (cuello bot.):  14.654562 s
  - Cómputo Promedio:              14.610816 s
CSV_PARALELO,4000,4000,6,0.60,923828,16.599146,1.944452,14.654562,14.610816
```

</details>

## Arquitectura

```mermaid
flowchart LR
    A["matriz.bin"] --> R0["Rank 0 (Master)<br/>Lectura + peso_master"]
    R0 -->|MPI_Scatter / Scatterv| R1["Rank 1 (Worker)<br/>es_primo()"]
    R0 -->|MPI_Scatter / Scatterv| R2["Rank 2..P-1 (Workers)<br/>es_primo()"]
    R0 -->|MPI_IN_PLACE| C0["Cómputo local<br/>es_primo()"]
    C0 --> RED["MPI_Reduce (MPI_SUM)<br/>en Rank 0"]
    R1 --> RED
    R2 --> RED
    RED --> OUT["Total de primos + métricas CSV"]
```

- **Primalidad (`es_primo`):** división tentativa optimizada probando divisores impares hasta `floor(sqrt(n))`, con complejidad `O(sqrt(n))` por elemento e independencia total entre celdas.
- **Distribución (`MPI_Scatter` + `MPI_Scatterv`):** `Rank 0` lee la matriz binaria, calcula los bloques y los distribuye a los workers. En el proceso raíz se pasa `MPI_IN_PLACE` como buffer de recepción para reutilizar el bloque inicial ya cargado sin duplicar memoria.
- **Balanceo heterogéneo (`peso_master`):** la porción del maestro se calcula como `N_master = floor(N * W / (W + P - 1))` y el resto se reparte equitativamente entre los `P - 1` workers. Con `W = 0.60` en el clúster, el desbalance de tiempo de CPU se mantuvo por debajo del 0,30%.
- **Consolidación (`MPI_Reduce`):** cada proceso suma sus conteos locales y reduce el total con `MPI_SUM` en `Rank 0`.

## Resumen de resultados

Evaluación sobre un clúster Beowulf de 6 nodos (`peso_master = 0.60`, matrices desde `4000 x 4000` hasta `16000 x 16000`, límite dado por la RAM física disponible en los nodos).

| Dimensión | T_seq (s) | P = 2 (s / S) | P = 4 (s / S) | P = 6 (s / S) | Red P = 6 (s) |
| :--- | ---: | ---: | ---: | ---: | ---: |
| 4000 x 4000 | 81,79 | 52,23 / 1,57x | 23,94 / 3,42x | 16,60 / 4,93x | 1,94 |
| 8000 x 8000 | 327,09 | 208,72 / 1,57x | 96,06 / 3,40x | 66,67 / 4,91x | 8,06 |
| 12000 x 12000 | 735,49 | 469,68 / 1,57x | 216,29 / 3,40x | 150,15 / 4,90x | 18,36 |
| 16000 x 16000 | 1307,51 | 836,28 / 1,56x | 384,76 / 3,40x | 268,99 / 4,86x | 34,82 |

> [!IMPORTANT]
> Con `P = 4` se registró la mayor eficiencia (85,0%-85,4%). Con `P = 6` el speedup de cómputo puro alcanzó `5,58x` (99,6% del techo físico estimado de `5,60x`), pero la transferencia secuencial por Fast Ethernet (11,7%-14,0% del tiempo total) acotó el speedup global a `4,86x-4,93x`.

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
├── assets/
│   ├── header-dark.svg            # Encabezado SVG (modo oscuro)
│   └── header-light.svg           # Encabezado SVG (modo claro)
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
