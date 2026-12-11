# Conteo Paralelo de Números Primos en Grandes Matrices (C + MPI)

Implementación distribuida en **C99 y MPI** (patrón **Master/Worker SPMD**) para el conteo de números primos en matrices de hasta **256 millones de enteros (1 GB)** sobre un clúster físico Beowulf de 6 nodos Linux, con **balanceo de carga heterogéneo** y análisis experimental de cuellos de botella de red y memoria.

## Resultados Clave

- **Reducción de tiempo (matriz 16.000 × 16.000 — 1 GB):** de **21,79 min** (secuencial) a **4,48 min** con 6 nodos (**Speedup global 4,86×**, hasta **4,93×** en 4k).
- **Aprovechamiento del hardware heterogéneo:** **5,58× de Speedup de cómputo puro** frente al techo físico real de **5,60×** (**99,6%** de la capacidad de CPU del clúster), con desbalance de cómputo **< 0,30%** entre nodos.
- **Punto óptimo de eficiencia:** **85,0% – 85,4%** con `P = 4` procesos y **> 81%** con `P = 6` en toda la escala.
- **Gestión de memoria sin swap:** uso de `MPI_IN_PLACE` en `MPI_Scatterv` para evitar duplicar la matriz de 1 GB en la RAM del nodo maestro.

---

## Arquitectura y Decisiones de Diseño

### 1. Modelo Master/Worker con `MPI_Scatterv` + `MPI_IN_PLACE`
El proceso maestro (`Rank 0`) lee la matriz binaria serializada, calcula las particiones y las distribuye en una sola operación colectiva:
1. `MPI_Scatter` informa a cada proceso la cantidad exacta de elementos a procesar.
2. `MPI_Scatterv` distribuye los bloques de datos. El maestro pasa `MPI_IN_PLACE` como buffer de recepción para operar directamente sobre el bloque inicial de la matriz cargada en RAM, evitando duplicar memoria en nodos con recursos limitados.
3. Cada proceso evalúa primalidad de forma independiente mediante división tentativa optimizada (descarte de pares y prueba de impares hasta $\lfloor\sqrt{n}\rfloor$).
4. `MPI_Reduce` (`MPI_SUM`) consolida el conteo total en `Rank 0`.

### 2. Balanceo de Carga Heterogéneo (`peso_master = 0.60`)
Al perfilar el clúster físico se detectó que el nodo maestro (`master2`) era **1,67× más lento** que los workers dedicados porque además atendía servicios del sistema (servidor NFS y monitoreo Ganglia).

Para evitar que el maestro actuara como cuello de botella, se implementó una asignación estática ponderada con un parámetro configurable `peso_master` $\in [0.0, 1.0]$:

$$W_{\text{master}} = \frac{1}{1.6726} \approx 0.60 \qquad \Longrightarrow \qquad N_{\text{master}} = \left\lfloor N \cdot \frac{W_{\text{master}}}{W_{\text{master}} + (P - 1)} \right\rfloor$$

Con `peso_master = 0.60`, el tiempo de cómputo puro quedó balanceado con menos de medio segundo de diferencia entre nodos (desbalance de CPU `< 0,30%`).

---

## Entorno Experimental y Metodología

- **Hardware:** Clúster Beowulf físico de 6 nodos Linux (Debian, CPUs AMD Athlon 64 mononúcleo de 2,0–2,2 GHz, 0,93–1,92 GB RAM por nodo) interconectados por **Fast Ethernet dedicada (100 Mbps)**.
- **Datasets deterministas:** Matrices cuadradas generadas con semilla fija (`12345`) y valores hasta $10^8$, desde `4.000×4.000` (16M enteros, 61 MB) hasta `16.000×16.000` (256M enteros, 1 GB), garantizando el mismo conteo exacto de primos entre la versión secuencial y la paralela.
- **Mediciones:**
  - **Línea base secuencial:** 3 repeticiones por tamaño (coeficiente de variación **< 0,01%** en todas las dimensiones, validando la estabilidad del entorno sin interferencias).
  - **Suite paralela (21 configuraciones):** corridas dedicadas en horario nocturno sobre el clúster compartido para `P = 2, 4, 6` en las 7 dimensiones.

---

## Resultados y Análisis de Rendimiento

| Dimensión | Elementos | RAM | $T_{\text{seq}}$ | $T_{\text{par}}$ ($P=4$) | Speedup ($P=4$) | Eficiencia ($P=4$) | $T_{\text{par}}$ ($P=6$) | Speedup ($P=6$) | Eficiencia ($P=6$) | $T_{\text{red}}$ ($P=6$) |
| :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: | :---: |
| 4.000 × 4.000 | 16 M | 61 MB | 81,79 s | 23,94 s | 3,42× | 85,4% | 16,60 s | **4,93×** | 82,1% | 1,94 s |
| 6.000 × 6.000 | 36 M | 137 MB | 183,90 s | 54,01 s | 3,41× | 85,1% | 37,42 s | **4,91×** | 81,9% | 4,49 s |
| 8.000 × 8.000 | 64 M | 244 MB | 327,09 s | 96,06 s | 3,40× | 85,1% | 66,67 s | **4,91×** | 81,8% | 8,06 s |
| 10.000 × 10.000 | 100 M | 381 MB | 510,73 s | 150,20 s | 3,40× | 85,0% | 106,39 s | **4,80×** | 80,0% | 14,87 s |
| 12.000 × 12.000 | 144 M | 549 MB | 735,49 s | 216,29 s | 3,40× | 85,0% | 150,15 s | **4,90×** | 81,6% | 18,36 s |
| 14.000 × 14.000 | 196 M | 748 MB | 1.001,28 s | 294,56 s | 3,40× | 85,0% | 204,54 s | **4,90×** | 81,6% | 25,27 s |
| 16.000 × 16.000 | 256 M | 1.024 MB | 1.307,51 s | 384,76 s | 3,40× | 85,0% | 268,99 s | **4,86×** | 81,0% | 34,82 s |

Los datos crudos de todas las corridas están disponibles en [`results/csv/`](results/csv/).

### Speedup: Cómputo Puro vs. Impacto de Red (Ley de Amdahl)
![Evaluación de Speedup](results/figures/speedup_hardware_vs_red.png)

### Escalabilidad Temporal por Volumen de Datos
![Tiempo de Ejecución vs Volumen de Datos](results/figures/escalabilidad_tiempo_vs_tamano.png)

### Desglose de Tiempo en `P = 6`: Cómputo vs. Distribución por Red
![Desglose de Cómputo vs Red](results/figures/desglose_computo_vs_red.png)

### El Cuello de Botella Oculto: Desfase Temporal de Red
Aunque el desbalance de CPU fue `< 0,30%`, la transmisión secuencial por Fast Ethernet (34,82 s en la matriz de 1 GB) introduce un efecto escalera: `Rank 1` recibe sus datos a los 4,3 s y termina 31,1 s antes que el maestro, quedando ocioso a la espera del `MPI_Reduce` final (`13% – 16%` de ineficiencia real de reloj de pared):

```text
Tiempo (s)  0s        35s                                      238s      269s
            |----------|----------------------------------------|----------|
Rank 0 (M)  [--Envío Red-][============== CÓMPUTO =============][R]
Rank 1      [R][==================== CÓMPUTO ===================][--- OCIO ---]
Rank 2      [--Red--][================== CÓMPUTO ===============][-- OCIO --]
Rank 3      [----Red----][================ CÓMPUTO =============][-- OCIO --]
Rank 4      [------Red------][============== CÓMPUTO ===========][- OCIO -]
Rank 5      [---------Red---------][============ CÓMPUTO =======][R]
```

---

## Trade-offs, Limitaciones y Posibles Mejoras

El diseño prioriza simplicidad y bajo mantenimiento para matrices que caben en la memoria del nodo raíz. Para escalar más allá de ese límite se identificaron tres mejoras directas:

1. **Cuello de botella de RAM en `Rank 0`:** hoy el maestro debe alojar la matriz completa antes de distribuirla. Se resuelve mediante **I/O paralelo (`MPI-IO`)**, permitiendo que cada worker lea directamente su porción del archivo.
2. **Desfase de red por `MPI_Scatterv` bloqueante:** reemplazarlo por comunicación **asíncrona / no bloqueante** (`MPI_Isend` / `MPI_Irecv`) o envío en micro-bloques (*pipelining*) para solapar transmisión y cómputo.
3. **Cargas no uniformes:** la partición estática funciona bien con datos aleatorios homogéneos; ante matrices sesgadas o nodos con carga fluctuante, convendría migrar a un esquema **Master/Worker dinámico** (cola de tareas bajo demanda).

---

## Estructura del Repositorio

```text
mpi-conteo-primos/
├── src/
│   ├── generar_matriz_bin.c       # Generador determinista de matrices binarias
│   ├── primos_secuencial.c        # Implementación secuencial de referencia (C99)
│   └── primos_paralelo.c          # Implementación paralela MPI con peso configurable
├── scripts/
│   └── benchmark_local.sh         # Script portable para correr benchmarks en local
├── results/
│   ├── csv/                       # Mediciones originales del clúster (secuencial y MPI)
│   └── figures/                   # Gráficos de speedup, escalabilidad y desglose red/CPU
├── Makefile
├── .gitignore
└── README.md
```

---

## Cómo Compilar y Ejecutar en Local

### Requisitos
- `gcc` y una implementación de MPI (`openmpi` o `mpich`) en Linux / WSL / macOS.

### Compilación y prueba rápida
```bash
# Compilar todos los binarios en ./bin/
make

# Ejecutar una demo rápida (matriz 2000x2000, secuencial + MPI con P=4)
make demo
```

### Ejecución manual
```bash
# 1. Generar una matriz binaria de 4000x4000 con valores en [0, 10^8)
./bin/generar_matriz_bin 4000 4000 100000000 matriz_4k.bin

# 2. Correr versión secuencial
./bin/primos_secuencial matriz_4k.bin

# 3. Correr versión paralela (en una PC homogénea usar peso_master = 1.0)
mpiexec -n 4 ./bin/primos_paralelo matriz_4k.bin 1.0
```

También podés ejecutar la batería local automatizada:
```bash
chmod +x scripts/benchmark_local.sh
./scripts/benchmark_local.sh "2000 4000" "2 4" 1.0
```

---

*Proyecto desarrollado en equipo para la cátedra de Computación Paralela (UTN — Facultad Regional Mendoza).*
