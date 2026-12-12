/* primos_paralelo.c - Conteo de números primos en una matriz (Paralelo)
 *
 * Cómo compilar:
 *   mpicc -O3 -std=c99 -o primos_paralelo primos_paralelo.c -lm
 *
 * Uso:
 *   mpiexec -n P ./primos_paralelo archivo.bin peso_master 
 *
 * Parámetros:
 *   P           : cantidad de procesos (1 master + P-1 workers)
 *   archivo.bin : matriz serializada en binario (cabecera: int filas, int columnas; datos: filas*columnas ints)
 *   peso_master : peso relativo asignado al master, en [0.0, 1.0] (1.0 = igual que un worker)
 *
 * Salida:
 *   - Cantidad de primos encontrados
 *   - Tiempo total paralelo T_p (el último proceso en terminar el Reduce)
 *   - Tiempos de distribución, cómputo y reducción por proceso
 */

#define _POSIX_C_SOURCE 200112L

#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <mpi.h>

static inline int es_primo(int n)
{
    if (n <= 1) return 0;
    if (n == 2) return 1;
    if (n % 2 == 0) return 0;

    int limite_divisor = (int)sqrt((double)n);
    for (int divisor = 3; divisor <= limite_divisor; divisor += 2) {
        if (n % divisor == 0) return 0;
    }
    return 1;
}

static int dimensiones_validas(int filas, int columnas)
{
    return filas > 0 && columnas > 0 && (long long)filas * columnas <= INT_MAX;
}

int main(int argc, char *argv[])
{
    int rank, size;
    MPI_Init(&argc, &argv);
    MPI_Comm_rank(MPI_COMM_WORLD, &rank);
    MPI_Comm_size(MPI_COMM_WORLD, &size);

    if (size < 2) {
        if (rank == 0) {
            fprintf(stderr, "Error: se requieren al menos 2 procesos (1 master + 1 worker)\n");
        }
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }

    int filas = 0, columnas = 0, total_elementos = 0;
    double peso_master = 1.0;
    int *carga_por_proceso = malloc((size_t)size * sizeof(int));
    int *desplazamientos = malloc((size_t)size * sizeof(int));
    int *matriz_completa = NULL;
    if (!carga_por_proceso || !desplazamientos) {
        fprintf(stderr, "Error: fallo malloc en tablas de distribución (rank %d)\n", rank);
        MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
    }

    /* Preparación del programa */
    if (rank == 0) {
        const char *nombre_archivo = NULL;

        if (argc == 3) {
            nombre_archivo = argv[1];
            peso_master = atof(argv[2]);
        } else {
            fprintf(stderr, "Uso: mpiexec -n P %s archivo.bin peso_master\n", argv[0]);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        if (peso_master < 0.0 || peso_master > 1.0) {
            fprintf(stderr, "Error: peso_master debe estar en [0.0, 1.0]\n");
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        FILE *archivo = fopen(nombre_archivo, "rb");
        if (!archivo) {
            fprintf(stderr, "Error: no se pudo abrir '%s'\n", nombre_archivo);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        if (fread(&filas, sizeof(int), 1, archivo) != 1 || fread(&columnas, sizeof(int), 1, archivo) != 1 || !dimensiones_validas(filas, columnas)) {
            fprintf(stderr, "Error: cabecera inválida en '%s'\n", nombre_archivo);
            fclose(archivo);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        total_elementos = filas * columnas;
        matriz_completa = malloc((size_t)total_elementos * sizeof(*matriz_completa));
        if (!matriz_completa) {
            fprintf(stderr, "Error: el master se quedó sin memoria para matriz_completa\n");
            fclose(archivo);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        if (fread(matriz_completa, sizeof(int), (size_t)total_elementos, archivo) != (size_t)total_elementos) {
            fprintf(stderr, "Error: lectura incompleta del archivo\n");
            fclose(archivo);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }

        fclose(archivo);
    }

    /* Sincronizamos todos los procesos */
    MPI_Barrier(MPI_COMM_WORLD);
    double t_inicio_total = MPI_Wtime();

    /* El master reparte la carga entre los workers */
    if (rank == 0) {
        int cant_workers = size - 1;

        /* Carga del master según su peso relativo */
        int carga_master = (int)((double)total_elementos * peso_master / (peso_master + (double)cant_workers));
        carga_por_proceso[0] = carga_master;

        /* El resto se reparte en partes iguales entre los workers */
        int carga_workers = total_elementos - carga_master;
        int carga_base_worker = carga_workers / cant_workers;
        int carga_sobrante = carga_workers % cant_workers;

        desplazamientos[0] = 0;
        for (int i = 1; i < size; i++) {
            carga_por_proceso[i] = carga_base_worker + (i <= carga_sobrante ? 1 : 0);
            desplazamientos[i] = desplazamientos[i - 1] + carga_por_proceso[i - 1];
        }
    }

    /* Cada proceso recibe cuántos elementos le tocan */
    int elementos_locales = 0;
    MPI_Scatter(carga_por_proceso, 1, MPI_INT, &elementos_locales, 1, MPI_INT, 0, MPI_COMM_WORLD);

    /* Se distribuyen los datos a cada proceso */
    int *buffer_local = NULL;
    if (rank == 0) {
        /* El master usa su porción directamente en matriz_completa así no se duplica la memoria */
        buffer_local = matriz_completa;
        MPI_Scatterv(matriz_completa, carga_por_proceso, desplazamientos, MPI_INT,
                     MPI_IN_PLACE, elementos_locales, MPI_INT, 0, MPI_COMM_WORLD);
    } else {
        /* Evitamos malloc(0) si un worker no recibe elementos */
        int tam_buffer = elementos_locales > 0 ? elementos_locales : 1;
        buffer_local = malloc((size_t)tam_buffer * sizeof(int));
        if (!buffer_local) {
            fprintf(stderr, "Error: fallo malloc en rank %d\n", rank);
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }
        MPI_Scatterv(NULL, NULL, NULL, MPI_INT,
                     buffer_local, elementos_locales, MPI_INT, 0, MPI_COMM_WORLD);
    }

    /* Cómputo local */
    double t_inicio_computo = MPI_Wtime();
    double dur_distribucion_local = t_inicio_computo - t_inicio_total;   /* Scatter + Scatterv */

    int cant_primos_local = 0;
    for (int i = 0; i < elementos_locales; i++) {
        if (es_primo(buffer_local[i])) {
            cant_primos_local++;
        }
    }

    double t_fin_computo = MPI_Wtime();
    double dur_computo_local = t_fin_computo - t_inicio_computo;

    /* Reducción */
    int cant_primos_total = 0;
    MPI_Reduce(&cant_primos_local, &cant_primos_total, 1, MPI_INT, MPI_SUM, 0, MPI_COMM_WORLD);

    double t_fin_reduce = MPI_Wtime();

    /* Desde que terminó de calcular hasta que completó el Reduce (incluye espera a los demás) */
    double dur_reduce_espera_local = t_fin_reduce - t_fin_computo;

    /* Tiempo total de este proceso dentro de la sección paralela */
    double dur_total_local = t_fin_reduce - t_inicio_total;

    /* T_p - el del último proceso en terminar */
    double dur_total_maximo = 0.0;
    MPI_Reduce(&dur_total_local, &dur_total_maximo, 1, MPI_DOUBLE, MPI_MAX, 0, MPI_COMM_WORLD);

    /* Recolectamos los tiempos de todos los procesos (ya fuera del cronómetro) */
    double *durs_distribucion = NULL;
    double *durs_computo = NULL;
    double *durs_reduce_espera = NULL;

    if (rank == 0) {
        durs_distribucion = malloc((size_t)size * sizeof(*durs_distribucion));
        durs_computo = malloc((size_t)size * sizeof(*durs_computo));
        durs_reduce_espera = malloc((size_t)size * sizeof(*durs_reduce_espera));
        if (!durs_distribucion || !durs_computo || !durs_reduce_espera) {
            fprintf(stderr, "Error: fallo malloc en buffers de métricas\n");
            MPI_Abort(MPI_COMM_WORLD, EXIT_FAILURE);
        }
    }
    MPI_Gather(&dur_distribucion_local, 1, MPI_DOUBLE, durs_distribucion, 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    MPI_Gather(&dur_computo_local, 1, MPI_DOUBLE, durs_computo, 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);
    MPI_Gather(&dur_reduce_espera_local, 1, MPI_DOUBLE, durs_reduce_espera, 1, MPI_DOUBLE, 0, MPI_COMM_WORLD);

    /* Mostramos los resultados obtenidos */
    if (rank == 0) {
        double dur_computo_maximo = 0.0;
        double dur_computo_suma = 0.0;

        printf("\n--- DETALLE POR PROCESO ---\n");
        for (int i = 0; i < size; i++) {
            printf("[Rank %d] Elem: %d | Dist (Scatter): %.6f s | Cómputo: %.6f s | Reduce+Espera: %.6f s\n",
                   i, carga_por_proceso[i], durs_distribucion[i], durs_computo[i], durs_reduce_espera[i]);

            if (durs_computo[i] > dur_computo_maximo) {
                dur_computo_maximo = durs_computo[i];
            }
            dur_computo_suma += durs_computo[i];
        }

        double dur_computo_promedio = dur_computo_suma / size;

        printf("\n--- RESULTADOS CÁLCULO PARALELO (filas=%d, columnas=%d, P=%d, peso_master=%.2f) ---\n",
               filas, columnas, size, peso_master);
        printf("Cantidad de primos:                %d\n", cant_primos_total);
        printf("Tiempo Total Paralelo (T_p):       %.6f s\n", dur_total_maximo);
        printf("  - Distribución (Master):         %.6f s\n", durs_distribucion[0]);
        printf("  - Cómputo Máximo (cuello bot.):  %.6f s\n", dur_computo_maximo);
        printf("  - Cómputo Promedio:              %.6f s\n", dur_computo_promedio);

        printf("CSV_PARALELO,%d,%d,%d,%.2f,%d,%.6f,%.6f,%.6f,%.6f\n",
               filas, columnas, size, peso_master, cant_primos_total, dur_total_maximo,
               durs_distribucion[0], dur_computo_maximo, dur_computo_promedio);

        free(durs_distribucion);
        free(durs_computo);
        free(durs_reduce_espera);
        free(matriz_completa);
    } else {
        free(buffer_local);
    }

    free(desplazamientos);
    free(carga_por_proceso);
    MPI_Finalize();
    return EXIT_SUCCESS;
}