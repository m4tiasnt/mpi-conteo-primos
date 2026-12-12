#include <stdio.h>
#include <stdlib.h>
#include <limits.h>

int main(int argc, char *argv[]) {
    if (argc < 4) {
        fprintf(stderr, "Uso: %s M R vmax [archivo_salida.bin]\n", argv[0]);
        return 1;
    }
    int M = atoi(argv[1]);
    int R = atoi(argv[2]);
    int vmax = atoi(argv[3]);
    const char *out = (argc >= 5) ? argv[4] : "matriz.bin";

    if (M <= 0 || R <= 0 || vmax <= 0 || (long long)M * R > INT_MAX) {
        fprintf(stderr, "Error: dimensiones o vmax inválidos (M=%d, R=%d, vmax=%d)\n", M, R, vmax);
        return 1;
    }
    
    FILE *fp = fopen(out, "wb");
    if (!fp) {
        perror("fopen");
        return 1;
    }
    
    fwrite(&M, sizeof(int), 1, fp);
    fwrite(&R, sizeof(int), 1, fp);
    
    srand(12345); /* semilla fija para reproducibilidad determinista */
    int total = M * R;
    int buf[16384];
    for (int i = 0; i < total; ) {
        int chunk = (total - i < 16384) ? (total - i) : 16384;
        for (int j = 0; j < chunk; j++) {
            buf[j] = rand() % vmax;
        }
        fwrite(buf, sizeof(int), (size_t)chunk, fp);
        i += chunk;
    }
    fclose(fp);
    printf("Matriz binaria generada con exito: %s (%d x %d = %d elementos)\n", out, M, R, total);
    return 0;
}
