#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#ifdef _OPENMP
#include <omp.h>
#endif

#define TEMP_CIMA 100.0
#define TEMP_BAIXO 0.0
#define TEMP_ESQUERDA 50.0
#define TEMP_DIREITA 50.0

double agora(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec + (double)ts.tv_nsec / 1e9;
}

void inicializar_placa(double *placa, int n, unsigned int semente)
{
    srand(semente);
    for (int i = 0; i < n; i++)
    {
        for (int j = 0; j < n; j++)
        {
            double valor;
            if (i == 0)
                valor = TEMP_CIMA;
            else if (i == n - 1)
                valor = TEMP_BAIXO;
            else if (j == 0)
                valor = TEMP_ESQUERDA;
            else if (j == n - 1)
                valor = TEMP_DIREITA;
            else
                valor = rand() % 101;

            placa[i * n + j] = valor;
        }
    }
}

void aplicar_stencil(const double *atual, double *nova, int n)
{
#pragma omp parallel for
    for (int i = 1; i < n - 1; i++)
    {
        const double *acima = &atual[(i - 1) * n];
        const double *linha = &atual[i * n];
        const double *abaixo = &atual[(i + 1) * n];
        double *saida = &nova[i * n];

        for (int j = 1; j < n - 1; j++)
            saida[j] = (acima[j] + abaixo[j] + linha[j - 1] + linha[j + 1]) / 4.0;
    }
}

double somar_placa(const double *placa, size_t celulas)
{
    double soma = 0.0;
    for (size_t k = 0; k < celulas; k++)
        soma += placa[k];
    return soma;
}

int configurar_threads(int pedidas)
{
#ifdef _OPENMP
    int threads = pedidas > 0 ? pedidas : omp_get_num_procs();
    omp_set_num_threads(threads);
    return threads;
#else
    (void)pedidas;
    return 1;
#endif
}

int main(int argc, char *argv[])
{
    if (argc < 3 || argc > 5)
    {
        fprintf(stderr, "Uso: %s <N> <T> [semente] [threads]\n", argv[0]);
        return 1;
    }

    int n = atoi(argv[1]);
    int iteracoes = atoi(argv[2]);
    unsigned int semente = argc >= 4
        ? (unsigned int)strtoul(argv[3], NULL, 10)
        : (unsigned int)time(NULL);
    int threads = configurar_threads(argc == 5 ? atoi(argv[4]) : 0);

    if (n < 3 || iteracoes < 1)
    {
        fprintf(stderr, "Erro: use N >= 3 e T >= 1\n");
        return 1;
    }

    size_t celulas = (size_t)n * (size_t)n;
    double *atual = malloc(celulas * sizeof(double));
    double *nova = malloc(celulas * sizeof(double));
    if (atual == NULL || nova == NULL)
    {
        fprintf(stderr, "Erro: memoria insuficiente\n");
        free(atual);
        free(nova);
        return 1;
    }

    inicializar_placa(atual, n, semente);
    memcpy(nova, atual, celulas * sizeof(double));

    double inicio = agora();
    for (int t = 0; t < iteracoes; t++)
    {
        aplicar_stencil(atual, nova, n);

        double *tmp = atual;
        atual = nova;
        nova = tmp;
    }
    double fim = agora();

    printf("N=%d  T=%d  semente=%u  threads=%d\n", n, iteracoes, semente, threads);
    printf("Tempo: %.4f segundos\n", fim - inicio);
    printf("Soma final: %.6f\n", somar_placa(atual, celulas));

    free(atual);
    free(nova);
    return 0;
}
