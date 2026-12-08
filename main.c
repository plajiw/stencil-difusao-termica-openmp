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

#define PASSOS_POR_VARREDURA 8
#define FAIXAS_POR_THREAD 4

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

void calcular_linha(const double *acima, const double *linha, const double *abaixo, double *saida, int n)
{
    saida[0] = linha[0];
    saida[n - 1] = linha[n - 1];

    for (int j = 1; j < n - 1; j++)
        saida[j] = (acima[j] + abaixo[j] + linha[j - 1] + linha[j + 1]) / 4.0;
}

const double *linha_no_passo(const double *origem, const double *rascunho, int n, int passo, int i)
{
    if (passo == 0 || i == 0 || i == n - 1)
        return &origem[i * n];

    return &rascunho[((passo - 1) * 3 + i % 3) * n];
}

void avancar_faixa(const double *origem, double *destino, double *rascunho,
                   int n, int passos, int inicio, int fim)
{
    for (int r = inicio - (passos - 1); r < fim + (passos - 1); r++)
    {
        for (int passo = 1; passo <= passos; passo++)
        {
            int i = r - (passo - 1);
            int folga = passos - passo;

            if (i < inicio - folga || i >= fim + folga || i < 1 || i > n - 2)
                continue;

            const double *acima = linha_no_passo(origem, rascunho, n, passo - 1, i - 1);
            const double *linha = linha_no_passo(origem, rascunho, n, passo - 1, i);
            const double *abaixo = linha_no_passo(origem, rascunho, n, passo - 1, i + 1);

            double *saida = passo == passos
                                ? &destino[i * n]
                                : &rascunho[((passo - 1) * 3 + i % 3) * n];

            calcular_linha(acima, linha, abaixo, saida, n);
        }
    }
}

int thread_atual(void)
{
#ifdef _OPENMP
    return omp_get_thread_num();
#else
    return 0;
#endif
}

void avancar(const double *atual, double *nova, double *rascunho, int n, int passos, int threads)
{
    size_t rascunho_por_thread = (size_t)(PASSOS_POR_VARREDURA - 1) * 3 * (size_t)n;
    int faixas = threads * FAIXAS_POR_THREAD;

#pragma omp parallel for schedule(dynamic)
    for (int f = 0; f < faixas; f++)
    {
        int inicio = 1 + (n - 2) * f / faixas;
        int fim = 1 + (n - 2) * (f + 1) / faixas;
        double *meu_rascunho = &rascunho[(size_t)thread_atual() * rascunho_por_thread];

        avancar_faixa(atual, nova, meu_rascunho, n, passos, inicio, fim);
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
    size_t linhas_rascunho = (size_t)threads * (PASSOS_POR_VARREDURA - 1) * 3;
    double *atual = malloc(celulas * sizeof(double));
    double *nova = malloc(celulas * sizeof(double));
    double *rascunho = malloc((linhas_rascunho * (size_t)n + 1) * sizeof(double));
    if (atual == NULL || nova == NULL || rascunho == NULL)
    {
        fprintf(stderr, "Erro: memoria insuficiente\n");
        free(atual);
        free(nova);
        free(rascunho);
        return 1;
    }

    inicializar_placa(atual, n, semente);
    memcpy(nova, atual, celulas * sizeof(double));

    double inicio = agora();
    for (int t = 0; t < iteracoes; t += PASSOS_POR_VARREDURA)
    {
        int passos = iteracoes - t < PASSOS_POR_VARREDURA ? iteracoes - t : PASSOS_POR_VARREDURA;
        avancar(atual, nova, rascunho, n, passos, threads);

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
    free(rascunho);
    return 0;
}
