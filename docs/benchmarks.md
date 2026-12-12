# Evaluación experimental y análisis de rendimiento

Este documento detalla el entorno de pruebas, las mediciones completas y el análisis de cuellos de botella del algoritmo paralelo (`src/primos_paralelo.c`) frente a la referencia secuencial (`src/primos_secuencial.c`). Los registros crudos están en [`results/csv/`](../results/csv/).

## Entorno y protocolo

- **Clúster:** 6 nodos Linux (Debian) con procesadores AMD Athlon 64 mononúcleo (2,0 GHz), entre 0,93 GB y 1,92 GB de RAM por nodo e interconexión Ethernet local dedicada.
- **Conjuntos de prueba:** 7 matrices cuadradas generadas con semilla fija y enteros uniformes en `[0, 10^8)`, desde `4000 x 4000` (16 millones de elementos, 64 MB) hasta `16000 x 16000` (256 millones, 1024 MB). El tamaño máximo estuvo acotado por la RAM física disponible en los nodos para evitar paginación en disco (swap).
- **Repeticiones:** 3 corridas por tamaño para la línea base secuencial (coeficiente de variación < 0,02% en todos los casos) y 1 corrida por cada una de las 21 configuraciones paralelas (`P = 2, 4, 6` en los 7 tamaños). En todas las ejecuciones se verificó coincidencia exacta en la cantidad de primos respecto de la versión secuencial.

## Calibración del balanceo heterogéneo

En mediciones preliminares ([`asimetria_master.csv`](../results/csv/asimetria_master.csv)), el nodo maestro tardó ~1,67 veces más que los workers al procesar la misma cantidad de datos, debido a los servicios compartidos que atiende (NFS y monitoreo del clúster).

Para compensarlo sin introducir planificación dinámica, se fijó el parámetro `peso_master = 0.60` (`1 / 1.67 ≈ 0.60`), asignando al maestro una porción proporcional a su rendimiento efectivo:

```text
N_master = floor(N * W / (W + P - 1))
N_worker = floor((N - N_master) / (P - 1))
```

Con esta asignación, el techo físico estimado de speedup para 6 nodos pasa de `6,0x` a `5,60x` (`0,60 + 5`). En las corridas medidas, el desbalance aritmético de tiempo de CPU entre procesos quedó por debajo del 0,4%.

## Resultados completos

| Dimensión | T_seq (s) | P | T_par (s) | Speedup | Eficiencia | T_red (s) | T_comp máx (s) |
| :--- | ---: | :---: | ---: | ---: | ---: | ---: | ---: |
| 4000 x 4000 | 81,79 | 2 | 52,23 | 1,57x | 78,3% | 0,86 | 51,37 |
| | | 4 | 23,94 | 3,42x | 85,4% | 1,14 | 22,80 |
| | | 6 | 16,60 | 4,93x | 82,1% | 1,94 | 14,65 |
| 8000 x 8000 | 327,09 | 2 | 208,72 | 1,57x | 78,4% | 3,66 | 205,06 |
| | | 4 | 96,06 | 3,40x | 85,1% | 4,90 | 91,16 |
| | | 6 | 66,67 | 4,91x | 81,8% | 8,06 | 58,61 |
| 12000 x 12000 | 735,49 | 2 | 469,68 | 1,57x | 78,3% | 8,46 | 461,22 |
| | | 4 | 216,29 | 3,40x | 85,0% | 11,39 | 204,90 |
| | | 6 | 150,15 | 4,90x | 81,6% | 18,36 | 131,80 |
| 16000 x 16000 | 1307,51 | 2 | 836,28 | 1,56x | 78,2% | 15,12 | 821,14 |
| | | 4 | 384,76 | 3,40x | 85,0% | 20,36 | 364,39 |
| | | 6 | 268,99 | 4,86x | 81,0% | 34,82 | 234,17 |

Los tamaños intermedios (`6000`, `10000`, `14000`) mantienen el mismo comportamiento y se encuentran en [`paralelo.csv`](../results/csv/paralelo.csv) (junto con las 3 repeticiones secuenciales por tamaño en [`secuencial.csv`](../results/csv/secuencial.csv)).

<p align="center">
  <img src="../results/figures/speedup_hardware_vs_red.png" width="660" alt="Escalabilidad fuerte: speedup frente al límite físico del clúster">
</p>

## Cuello de botella de red y desfase temporal

En `P = 6`, el tiempo de `MPI_Scatterv` sobre la red local representó entre el 11,7% y el 14,0% del tiempo total (1,94 s en `4000 x 4000` y 34,82 s en `16000 x 16000`). Al descontar la red, el speedup de cómputo puro alcanzó `5,58x`, equivalente al 99,6% del límite físico heterogéneo (`5,60x`).

<p align="center">
  <img src="../results/figures/desglose_computo_vs_red.png" width="660" alt="Desglose de tiempo paralelo en P=6 entre cómputo y red">
</p>

Además de la fracción secuencial prevista por la Ley de Amdahl, la transmisión secuencial desde `Rank 0` desfasa el inicio del cálculo entre workers. En `16000 x 16000` con `P = 6`, `Rank 1` recibe su bloque cerca del segundo 4 y termina alrededor del segundo 238, quedando ocioso ~31 s hasta que el maestro finaliza en el segundo 269 y completa `MPI_Reduce`. Ese desfase introduce entre un 11,6% y un 14,0% de tiempo muerto sobre el tiempo total en los primeros workers pese al balanceo de CPU:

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

## Limitaciones y posibles mejoras

- **Memoria centralizada en `Rank 0`:** el maestro carga la matriz completa antes de distribuirla, por lo que el tamaño máximo queda limitado a la RAM de un único nodo. Para superar ese límite corresponde migrar a lectura paralela con `MPI-IO`.
- **Asignación estática y comunicación bloqueante:** la partición fija asume costo homogéneo por bloque y rendimiento estable por worker. Para matrices sesgadas o carga variable, un esquema Master/Worker dinámico con bloques pequeños (o comunicaciones no bloqueantes `MPI_Isend`/`MPI_Irecv` para solapar transferencia y cálculo) reduciría el tiempo ocioso.
