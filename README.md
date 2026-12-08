# Simulação de Propagação de Calor 2D (Stencil)

**Disciplina:** Arquitetura de Computadores II  
**Integrantes:** Guilherme Lopes Leão, João Vitor de Melo, Pablo Ribeiro, Gabriel Pereira

Simulação de propagação de calor em uma placa 2D usando um stencil de 4 vizinhos, implementada em C, nas versões sequencial e paralela com OpenMP.

## Compilação

O mesmo `main.c` gera as duas versões. Com `-fopenmp` os `#pragma omp` são ativados; sem a flag eles são ignorados e o programa roda em uma única thread, mas já com a blocagem temporal descrita abaixo. A linha `sequencial` de [`resultados/openmp.csv`](resultados/openmp.csv) usa o código sequencial original, sem blocagem, disponível no histórico do git (commit `a88dfbd`).

```bash
gcc -O3 -Wall -Wextra -Wno-unknown-pragmas main.c -o calor_seq   # sequencial
gcc -O3 -Wall -Wextra -fopenmp main.c -o calor_omp               # OpenMP
```

## Execução

Formato: `./calor_seq <N> <T> [semente]` ou `./calor_omp <N> <T> [semente] [threads]`

| Parâmetro | Significado                                                                                                           | Exemplo                     |
| --------- | --------------------------------------------------------------------------------------------------------------------- | --------------------------- |
| `N`       | Tamanho da matriz: a grade tem N × N células (incluindo as bordas).                                                   | `1000` → matriz 1000 × 1000 |
| `T`       | Número de iterações (passos de tempo) da simulação. Em cada passo, toda célula interna recebe a média dos 4 vizinhos. | `500` → 500 passos          |
| `semente` | Opcional. Semente do gerador aleatório; a mesma semente reproduz a mesma matriz inicial e a mesma soma final. Se omitida, usa o relógio. | `42`                        |
| `threads` | Opcional. Quantidade de threads OpenMP. Se omitida, usa uma por processador lógico da máquina (`omp_get_num_procs()`). | `4`                         |

```bash
./calor_seq 1000 500 42
./calor_seq 2000 1000 42
./calor_seq 4000 2000 42

./calor_omp 1000 500 42      # threads = processadores da máquina
./calor_omp 1000 500 42 4    # 4 threads
```

A saída mostra os parâmetros usados (incluindo a semente sorteada e o número de threads), o tempo da simulação em segundos e a soma final da matriz.

## O problema

Uma placa metálica quadrada é discretizada em uma malha de N × N células. Cada célula guarda a temperatura daquela região da placa. As bordas ficam em contato com fontes de temperatura constante, e o interior começa com valores arbitrários.

Com o passar do tempo, o calor flui das regiões mais quentes para as mais frias, até a placa atingir o regime estacionário, em que a temperatura de cada ponto deixa de variar.

![Demonstração da propagação de calor](docs/img/propagacao-calor.png)

*Figura 1: Evolução da temperatura na placa. As bordas permanecem fixas, e o interior se suaviza a cada iteração até estabilizar.*

### Condições de contorno

| Borda    | Temperatura |
| -------- | ----------- |
| Superior | 100,0       |
| Inferior | 0,0         |
| Esquerda | 50,0        |
| Direita  | 50,0        |

Nos cantos prevalecem as bordas superior e inferior: os cantos de cima valem 100,0 e os de baixo, 0,0.

### Dados de entrada

As células internas recebem valores inteiros pseudoaleatórios entre 0 e 100 (`rand() % 101`). A semente do gerador pode ser passada como terceiro argumento para reproduzir uma execução; sem ela, é obtida do relógio (`time(NULL)`) e cada execução começa com uma matriz inicial diferente. A semente usada é impressa na saída.

Os resultados estão em [`resultados/openmp.csv`](resultados/openmp.csv). Para cada caso há uma linha `sequencial` (o código sequencial original, sem blocagem temporal) e linhas `openmp` com 1, 2, 4 e 8 threads, todas medidas na mesma sessão:

- `speedup_sequencial`: tempo do sequencial original ÷ tempo da linha (ganho total);
- `speedup_paralelo`: tempo do OpenMP com 1 thread ÷ tempo da linha (ganho só por usar mais threads);
- `eficiencia`: `speedup_paralelo` ÷ número de threads.

## O modelo: stencil de 4 vizinhos

A cada iteração, a nova temperatura de uma célula interna é a média aritmética dos seus quatro vizinhos ortogonais na iteração anterior:

$$T^{(t+1)}_{i,j} = \frac{T^{(t)}_{i-1,j} + T^{(t)}_{i+1,j} + T^{(t)}_{i,j-1} + T^{(t)}_{i,j+1}}{4}$$

```
            (i-1, j)
               │
 (i, j-1) ── (i, j) ── (i, j+1)
               │
            (i+1, j)
```

Esse padrão de acesso, em que cada ponto é atualizado a partir de uma vizinhança fixa, é chamado de **stencil**. Do ponto de vista numérico, o método corresponde à iteração de Jacobi para a equação de Laplace em uma malha discreta.

## Estratégia de implementação

- **Representação da matriz:** cada matriz é um vetor contíguo de N × N valores `double`. A célula (i, j) fica na posição `i * n + j`, o que mantém os dados sequenciais na memória.
- **Duas matrizes (`atual` e `nova`):** a iteração t + 1 depende inteiramente dos valores da iteração t. Se o resultado fosse escrito sobre a própria matriz, uma célula poderia usar um vizinho já atualizado, e o resultado passaria a depender da ordem do laço. Por isso, a leitura é feita em `atual` e a escrita em `nova`.
- **Troca de ponteiros:** ao fim de cada varredura, os ponteiros de `atual` e `nova` são trocados, sem copiar dados.
- **Bordas fixas:** `inicializar_placa` preenche `atual` e `nova` recebe uma cópia dela, então ambas começam iguais e com as bordas preenchidas. Só as linhas e colunas internas (1 a N-2) são recalculadas, então as bordas nunca mudam.
- **Medição de tempo:** o tempo é medido com `clock_gettime(CLOCK_MONOTONIC)` e cobre apenas o laço de iterações. A geração dos dados, a soma final e a impressão ficam fora da medição.
- **Verificação:** ao final, o programa imprime a soma de todas as células. A mesma matriz inicial sempre produz a mesma soma. Como a semente muda a cada execução, a soma também varia entre execuções.

## Paralelização com OpenMP

### Por que só colocar `#pragma omp parallel for` no laço não basta

A primeira versão paralelizava diretamente o laço das linhas de cada iteração. O resultado ficava correto, mas o ganho era de no máximo 1,17x. O motivo é que o stencil faz só 3 somas e uma divisão por célula, mas precisa ler e escrever 24 bytes na memória. Medindo a largura de banda do notebook, um núcleo sozinho já alcança ~14,6 GB/s, o mesmo valor obtido com 2, 4 ou 8 threads. A versão sequencial já usava ~13,5 GB/s, então mais threads só ficavam esperando a memória.

Para que as threads tenham trabalho para dividir, é preciso **ler e escrever menos na RAM**. Para isso o programa usa blocagem temporal.

### Blocagem temporal

Em vez de varrer a matriz inteira a cada iteração, cada varredura avança `PASSOS_POR_VARREDURA` (8) iterações de uma vez:

- A matriz é dividida em faixas de linhas (`avancar`).
- Dentro de uma faixa, `avancar_faixa` desce linha por linha. Quando a linha `r` do passo 1 fica pronta, já dá para calcular a linha `r-1` do passo 2, a `r-2` do passo 3, e assim por diante. Cada passo intermediário guarda só as 3 últimas linhas calculadas em um buffer circular (`rascunho`), que cabe na cache.
- Só o último passo é escrito em `nova`. Assim a matriz vai e volta da RAM uma vez a cada 8 iterações, em vez de uma vez por iteração.
- Para calcular o passo 8 de uma faixa, os passos anteriores precisam de algumas linhas além da faixa (1 linha a mais por passo restante). Cada faixa recalcula essas linhas de borda por conta própria, lendo só de `atual`. Isso custa um pouco de cálculo repetido, mas faz as faixas não dependerem umas das outras.

Cada célula continua sendo calculada com a mesma conta, sobre os mesmos valores, da versão sequencial. Por isso a soma final é idêntica à do código original para qualquer número de threads (verificado também com T que não é múltiplo de 8 e com matrizes menores que o número de threads).

### Dependências de dados

| Laço | Dependência | Decisão |
| ---- | ----------- | ------- |
| Varreduras no tempo (`t`) em `main` | A varredura seguinte lê o que a anterior escreveu. | **Sequencial.** O paralelismo fica dentro de cada varredura. |
| Faixas em `avancar` | Nenhuma: todas as faixas leem só de `atual`, escrevem só as suas linhas em `nova` e cada thread usa a sua parte do `rascunho`. | **Paralelo** com `#pragma omp parallel for schedule(dynamic)`. |
| Linhas e passos dentro de `avancar_faixa` | O passo k de uma linha precisa do passo k-1 das linhas vizinhas. | **Sequencial** dentro da faixa. |
| `inicializar_placa` | `rand()` tem estado interno: cada número depende do anterior. | **Sequencial**, para que a mesma semente gere a mesma matriz. |
| `somar_placa` | Acumulador `soma` compartilhado. | **Sequencial.** Um `reduction(+:soma)` resolveria a dependência, mas muda a ordem das somas em ponto flutuante e alteraria as últimas casas, impedindo comparar com a versão sequencial. Fica fora da medição de tempo. |

Detalhes do `#pragma omp parallel for schedule(dynamic)` em `avancar`:

- São criadas `FAIXAS_POR_THREAD` (4) faixas por thread. Com `schedule(dynamic)`, cada thread pega a próxima faixa livre quando termina a sua. Se uma thread divide o núcleo com outro programa (navegador, IDE), ela simplesmente processa menos faixas, e as outras não ficam esperando por ela.
- `inicio`, `fim` e `meu_rascunho` são declarados dentro do laço e por isso são privados de cada thread. `omp_get_thread_num()` (em `thread_atual`) escolhe a parte do `rascunho` de cada thread, então duas threads nunca escrevem no mesmo buffer.
- No fim do `parallel for` há uma barreira implícita: a troca de ponteiros só acontece depois que todas as faixas terminaram a varredura.

### Número de threads

Por padrão o programa usa `omp_get_num_procs()`, que retorna o número de processadores lógicos da máquina em que está rodando, então se adapta a qualquer computador sem recompilar. O valor pode ser trocado pelo quarto argumento, o que permite medir o speedup com 1, 2, 4 e 8 threads.

Em CPUs com Hyper-Threading, os processadores lógicos são o dobro dos núcleos físicos (no i5-8265U: 4 núcleos, 8 lógicos). Duas threads no mesmo núcleo dividem a mesma cache L2, então usar mais threads que núcleos físicos pode não trazer ganho, principalmente em matrizes grandes. Se houver outros programas pesados abertos durante a medição, o tempo também piora. Nesse caso, feche-os ou rode com `OMP_WAIT_POLICY=passive ./calor_omp ...`.
