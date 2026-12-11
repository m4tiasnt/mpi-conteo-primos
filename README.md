# Conteo paralelo de números primos con C y MPI

Implementación en C99 y MPI del conteo de números primos sobre matrices de enteros de gran dimensión, evaluada en un clúster Beowulf de 6 nodos Linux con red Fast Ethernet (100 Mbps). El programa aplica un esquema Master/Worker con asignación estática ponderada para compensar la asimetría de cómputo del nodo maestro.

Con 6 procesos sobre la matriz máxima evaluada (`16000 x 16000`, 256 millones de enteros), el tiempo de ejecución pasó de 1307,51 s (21,79 min) en secuencial a 268,99 s (4,48 min) en paralelo, lo que corresponde a un speedup global de 4,86x y una eficiencia del 81,0%. Al descontar el tiempo de transmisión por red (34,82 s), el speedup de cómputo puro alcanzó 5,58x frente al límite físico estimado del clúster heterogéneo (5,60x).

## Diseño e implementación

El código fuente reside en [`src/`](src/) y se compone de tres programas independientes: un generador determinista de matrices binarias (`generar_matriz_bin.c`), una referencia secuencial (`primos_secuencial.c`) y la versión paralela en MPI (`primos_paralelo.c`).

### Algoritmo de primalidad

Ambos programas evalúan cada elemento de la matriz linealizada mediante división tentativa optimizada: descartan valores menores o iguales a 1 y pares mayores a 2, y prueban divisores impares hasta $\lfloor\sqrt{n}\rfloor$. La complejidad temporal por elemento es $O(\sqrt{n})$ en el peor caso, con costo independiente entre elementos.

### Modelo paralelo y gestión de memoria

`primos_paralelo.c` sigue un patrón Master/Worker en esquema SPMD:

1. `Rank 0` lee la cabecera (`filas`, `columnas`) y los datos completos desde el archivo binario.
2. Tras una barrera de sincronización (`MPI_Barrier`), calcula la cantidad de elementos por proceso y la envía mediante `MPI_Scatter`.
3. `MPI_Scatterv` distribuye los bloques contiguos a cada worker. En `Rank 0` se emplea `MPI_IN_PLACE` como buffer de recepción para procesar la primera porción directamente sobre la matriz cargada, evitando duplicar el consumo de memoria en el nodo maestro.
4. Cada proceso cuenta los primos de su bloque y `MPI_Reduce` (`MPI_SUM`) consolida el total en `Rank 0`.

### Balanceo de carga estático ponderado

Las pruebas preliminares en el clúster ([`results/csv/asimetria_master.csv`](results/csv/asimetria_master.csv)) mostraron que el nodo maestro (`master2`) tardaba aproximadamente 1,67 veces más que los nodos worker en procesar la misma carga, debido a los servicios compartidos que ejecuta (servidor NFS y monitoreo Ganglia).

Para compensar esta asimetría sin introducir comunicación dinámica, el programa recibe un parámetro `peso_master` en $[0.0, 1.0]$. A partir del factor de ralentización medido se fijó $W_{\text{master}} = 1 / 1.6726 \approx 0.60$, asignando al maestro una fracción reducida de la matriz:

$$N_{\text{master}} = \left\lfloor N \cdot \frac{W_{\text{master}}}{W_{\text{master}} + (P - 1)} \right\rfloor$$

Los elementos restantes se dividen en partes iguales entre los $P - 1$ workers. En todas las corridas paralelas con `peso_master = 0.60`, el desbalance aritmético de CPU entre procesos se mantuvo por debajo del 0,30%.

## Entorno y metodología

- **Infraestructura:** clúster Beowulf de 6 nodos con Debian GNU/Linux, procesadores AMD Athlon 64 mononúcleo (2,0 GHz y 2,2 GHz), memoria RAM de 0,93 GB a 1,92 GB por nodo e interconexión Fast Ethernet de 100 Mbps.
- **Conjuntos de prueba:** 7 matrices cuadradas desde `4000 x 4000` (16 millones de enteros, 61 MB) hasta `16000 x 16000` (256 millones de enteros, 1024 MB), generadas con semilla fija (`12345`) y valores uniformes en $[0, 10^8)$. El límite superior de `16000 x 16000` responde a la memoria física disponible en los nodos del clúster, buscando evitar paginación en disco (swap).
- **Protocolo de medición:** la línea base secuencial se ejecutó 3 veces por tamaño sobre nodos dedicados (`nodo4` para 4k-12k y `nodo3`, con 1,92 GB de RAM, para 14k-16k), registrando un coeficiente de variación inferior al 0,01% en todos los casos. La matriz de 21 configuraciones paralelas (`P = 2, 4, 6` en las 7 dimensiones) se ejecutó en una única corrida nocturna dedicada por configuración debido al tiempo acumulado en el clúster compartido. En todas las corridas se verificó que la cantidad total de primos coincidiera exactamente con la referencia secuencial.

## Resultados

Los registros completos de todas las ejecuciones se encuentran en [`results/csv/`](results/csv/).

| Dimensión | Elementos | $T_{\text{seq}}$ (s) | $T_{\text{par}}$ $P=4$ (s) | Speedup $P=4$ | Eficiencia $P=4$ | $T_{\text{par}}$ $P=6$ (s) | Speedup $P=6$ | Eficiencia $P=6$ | $T_{\text{red}}$ $P=6$ (s) |
| :---: | :---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| 4000 x 4000 | 16 M | 81,79 | 23,94 | 3,42x | 85,4% | 16,60 | 4,93x | 82,1% | 1,94 |
| 6000 x 6000 | 36 M | 183,90 | 54,01 | 3,41x | 85,1% | 37,42 | 4,91x | 81,9% | 4,49 |
| 8000 x 8000 | 64 M | 327,09 | 96,06 | 3,40x | 85,1% | 66,67 | 4,91x | 81,8% | 8,06 |
| 10000 x 10000 | 100 M | 510,73 | 150,20 | 3,40x | 85,0% | 106,39 | 4,80x | 80,0% | 14,87 |
| 12000 x 12000 | 144 M | 735,49 | 216,29 | 3,40x | 85,0% | 150,15 | 4,90x | 81,6% | 18,36 |
| 14000 x 14000 | 196 M | 1001,28 | 294,56 | 3,40x | 85,0% | 204,54 | 4,90x | 81,6% | 25,27 |
| 16000 x 16000 | 256 M | 1307,51 | 384,76 | 3,40x | 85,0% | 268,99 | 4,86x | 81,0% | 34,82 |

Con `P = 4` se obtuvo la mayor eficiencia sostenida (85,0%-85,4%). Con `P = 6` se alcanzó la mayor reducción de tiempo total, pero la eficiencia descendió al rango 80,0%-82,1% debido al crecimiento del tiempo de distribución en `MPI_Scatterv`.

![Evaluación de speedup frente al límite de hardware e impacto de red](results/figures/speedup_hardware_vs_red.png)

![Tiempo de ejecución según volumen de datos y cantidad de procesos](results/figures/escalabilidad_tiempo_vs_tamano.png)

### Impacto de la comunicación y desfase temporal

En `P = 6`, la transferencia de datos desde `Rank 0` por Fast Ethernet representó entre el 11,7% y el 14,0% del tiempo total de ejecución (de 1,94 s en `4000 x 4000` a 34,82 s en `16000 x 16000`).

![Desglose del tiempo paralelo en P=6 entre cómputo y red](results/figures/desglose_computo_vs_red.png)

Además de la fracción secuencial prevista por la Ley de Amdahl, el envío consecutivo de bloques genera un desfase de inicio entre nodos. En la matriz de `16000 x 16000` con `P = 6`, `Rank 1` recibe sus datos a los 4,3 s y finaliza su cómputo a los 237,88 s, quedando ocioso 31,11 s hasta que el maestro termina en el segundo 268,99 y completa el `MPI_Reduce`. Si bien el desbalance de tiempo de CPU es inferior al 0,30%, este desfase de reloj de pared introduce entre un 13% y un 16% de tiempo muerto en los primeros workers:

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

## Limitaciones y trabajo futuro

La arquitectura elegida prioriza simplicidad de implementación, con dos restricciones claras al escalar:

1. **Memoria centralizada en `Rank 0`:** el nodo maestro debe alojar la matriz completa antes de repartirla, por lo que no se aprovecha la memoria agregada del clúster. Para entradas mayores a la RAM de un único nodo habría que reemplazar la lectura centralizada por I/O paralelo (`MPI-IO`).
2. **Distribución estática y bloqueante:** la partición fija asume una distribución uniforme de costos por bloque y un rendimiento constante de cada worker. Ante datos sesgados o carga fluctuante, un esquema Master/Worker dinámico con bloques pequeños (o envíos no bloqueantes `MPI_Isend`/`MPI_Irecv` para solapar red y cómputo) reduciría tanto el desbalance como el tiempo ocioso al final de la corrida.

## Estructura del repositorio

```text
mpi-conteo-primos/
├── src/
│   ├── generar_matriz_bin.c       # Generador determinista de matrices binarias
│   ├── primos_secuencial.c        # Implementación secuencial de referencia
│   └── primos_paralelo.c          # Implementación paralela en MPI
├── scripts/
│   └── benchmark_local.sh         # Script portable para pruebas locales
├── results/
│   ├── csv/                       # Mediciones originales del clúster
│   └── figures/                   # Gráficos de speedup, escalabilidad y red/CPU
├── Makefile
├── .gitignore
└── README.md
```

## Compilación y ejecución local

### Requisitos

Compilador `gcc` y una implementación de MPI (`openmpi` o `mpich`) en Linux, WSL o macOS.

### Compilación y prueba rápida

```bash
make
make demo
```

`make` genera los binarios en `bin/`. `make demo` crea una matriz temporal de `2000 x 2000`, ejecuta la referencia secuencial y la versión paralela con 4 procesos (`peso_master = 1.0`), y elimina el archivo binario al finalizar.

### Ejecución manual

```bash
./bin/generar_matriz_bin 4000 4000 100000000 matriz_4k.bin
./bin/primos_secuencial matriz_4k.bin
mpiexec -n 4 ./bin/primos_paralelo matriz_4k.bin 1.0
```

En equipos homogéneos corresponde utilizar `peso_master = 1.0`. Para correr una batería local parametrizable:

```bash
chmod +x scripts/benchmark_local.sh
./scripts/benchmark_local.sh "2000 4000" "2 4" 1.0
```

---

Proyecto desarrollado en equipo para la asignatura Computación Paralela (UTN, Facultad Regional Mendoza).
