/* primos_secuencial.c - Conteo de números primos en una matriz (Secuencial)
 *
 * Cómo compilar:
 *   gcc -O3 -std=c99 -o primos_secuencial primos_secuencial.c -lm -lrt
 *
 * Uso:
 *   ./primos_secuencial archivo.bin           
 *
 * Parámetros:
 *   archivo.bin : matriz serializada en binario (cabecera: int filas, int columnas; datos: filas*columnas ints)
 *
 * Salida:
 *   - Cantidad de primos encontrados
 *   - Tiempo de cómputo secuencial (T_seq)
 */

#define _POSIX_C_SOURCE 200112L
#include <stdio.h>
#include <stdlib.h>
#include <math.h>
#include <limits.h>
#include <time.h>
#include <fcntl.h>

static int es_primo(int n)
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

static double ahora(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec * 1e-9;
}

int main(int argc, char *argv[])
{
    const char *nombre_archivo = NULL;
    int filas = 0, columnas = 0;

    if (argc == 2)  {
        nombre_archivo = argv[1];
    } else {
        fprintf(stderr, "Uso: %s archivo.bin\n", argv[0]);
        return EXIT_FAILURE;
    }

    /* Lectura de la matriz */
    FILE *archivo = fopen(nombre_archivo, "rb");
    if (!archivo) {
        fprintf(stderr, "Error: no se pudo abrir '%s'\n", nombre_archivo);
        return EXIT_FAILURE;
    }

    if (fread(&filas, sizeof(int), 1, archivo) != 1 || fread(&columnas, sizeof(int), 1, archivo) != 1 || !dimensiones_validas(filas, columnas)) {
        fprintf(stderr, "Error: cabecera inválida en '%s'\n", nombre_archivo);
        fclose(archivo);
        return EXIT_FAILURE;
    }
    
    int total_elementos = filas * columnas;

    int *datos = malloc((size_t)total_elementos * sizeof(*datos));
    if (!datos) {
        fprintf(stderr, "Error: fallo malloc para %d ints\n", total_elementos);
        fclose(archivo);
        return EXIT_FAILURE;
    }

    if (fread(datos, sizeof(int), (size_t)total_elementos, archivo) != (size_t)total_elementos) {
        fprintf(stderr, "Error: lectura incompleta del archivo\n");
        free(datos);
        fclose(archivo);
        return EXIT_FAILURE;
    }

    fclose(archivo);

    /* Inicio del cronómetro de cómputo */
    double t_inicio_computo = ahora();

    int cant_primos = 0;
    for (int i = 0; i < total_elementos; i++) {
        if (es_primo(datos[i])) {
            cant_primos++;
        }
    }

    double t_fin_computo = ahora();
    double dur_computo = t_fin_computo - t_inicio_computo;

    printf("\n--- RESULTADOS SECUENCIAL (filas=%d, columnas=%d) ---\n", filas, columnas);
    printf("Cantidad de primos:          %d\n", cant_primos);
    printf("Tiempo Secuencial (T_seq):   %.6f s\n", dur_computo);
    printf("CSV_SECUENCIAL,%d,%d,%d,%.6f\n", filas, columnas, cant_primos, dur_computo);

    free(datos);
    return EXIT_SUCCESS;
}
