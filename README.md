# Simulação de Propagação de Calor 2D (Stencil)

**Disciplina:** Arquitetura de Computadores II  
**Integrantes:** Guilherme Lopes Leão, João Vitor de Melo, Pablo Ribeiro, Gabriel Pereira

Simulação de propagação de calor em uma placa 2D usando um stencil de 4 vizinhos, implementada em C, nas versões sequencial e paralela com OpenMP.

## Compilação

O mesmo `main.c` gera as duas versões. Com `-fopenmp` os `#pragma omp` são ativados; sem a flag eles são ignorados e o programa é exatamente o sequencial.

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

Os resultados registrados da versão sequencial estão em [`resultados/sequencial.csv`](resultados/sequencial.csv), e a comparação com a versão OpenMP (1, 2, 4 e 8 threads, com speedup e eficiência em relação ao sequencial medido na mesma sessão) está em [`resultados/openmp.csv`](resultados/openmp.csv).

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
- **Troca de ponteiros:** ao fim de cada iteração, os ponteiros de `atual` e `nova` são trocados, sem copiar dados.
- **Bordas fixas:** `inicializar_placa` preenche `atual` e `nova` recebe uma cópia dela, então ambas começam iguais e com as bordas preenchidas. Como o laço de `aplicar_stencil` percorre apenas o interior (1 a N-2), as bordas nunca são alteradas.
- **Medição de tempo:** o tempo é medido com `clock_gettime(CLOCK_MONOTONIC)` e cobre apenas o laço de iterações. A geração dos dados, a soma final e a impressão ficam fora da medição.
- **Verificação:** ao final, o programa imprime a soma de todas as células. A mesma matriz inicial sempre produz a mesma soma. Como a semente muda a cada execução, a soma também varia entre execuções.

## Paralelização com OpenMP

Antes de paralelizar um laço é preciso verificar se uma iteração depende do resultado de outra. Cada laço do programa foi analisado:

| Laço | Dependência | Decisão |
| ---- | ----------- | ------- |
| Laço do tempo (`t`) em `main` | A iteração t + 1 lê o que a iteração t escreveu. | **Sequencial.** O paralelismo fica dentro de cada passo. |
| Linhas/colunas em `aplicar_stencil` | Nenhuma: todas as células leem de `atual` e cada uma escreve só a sua posição em `nova`. | **Paralelo** com `#pragma omp parallel for`. |
| `inicializar_placa` | `rand()` tem estado interno: cada número depende do anterior. | **Sequencial**, para que a mesma semente gere a mesma matriz. |
| `somar_placa` | Acumulador `soma` compartilhado. | **Sequencial.** Um `reduction(+:soma)` resolveria a dependência, mas muda a ordem das somas em ponto flutuante e alteraria as últimas casas, impedindo comparar com a versão sequencial. Fica fora da medição de tempo. |

Detalhes do `aplicar_stencil`:

- O pragma fica no laço externo (`i`), então cada thread recebe um bloco contíguo de linhas. Assim o trabalho de criar e sincronizar threads é diluído por linhas inteiras, e cada thread percorre a memória em sequência.
- As variáveis `i`, `j`, `acima`, `linha`, `abaixo` e `saida` são declaradas dentro do laço e por isso são privadas de cada thread. `atual`, `nova` e `n` são compartilhadas, mas `atual` só é lida e cada posição de `nova` é escrita por uma única thread, então não há condição de corrida.
- Sem a cláusula `schedule`, o GCC divide as linhas em blocos iguais, um por thread (escalonamento estático). Como toda linha custa o mesmo, essa divisão já equilibra a carga e não é preciso `dynamic`.
- No fim do `parallel for` há uma barreira implícita: a troca de ponteiros só acontece depois que todas as threads terminaram o passo.

Como as duas matrizes separam leitura e escrita, cada célula é calculada exatamente com as mesmas operações da versão sequencial, e a soma final é idêntica para qualquer número de threads.

### Número de threads

Por padrão o programa usa `omp_get_num_procs()`, que retorna o número de processadores lógicos disponíveis na máquina em que está rodando, então se adapta a qualquer notebook sem recompilar. O valor pode ser trocado pelo quarto argumento, o que permite medir o speedup com 1, 2, 4, ... threads.

Em CPUs com Hyper-Threading, os processadores lógicos são o dobro dos núcleos físicos (no i5-8265U: 4 núcleos, 8 lógicos). Como o stencil faz pouca conta por valor lido, ele é limitado pela largura de banda da memória, e usar mais threads que núcleos físicos pode não trazer ganho.

Se houver outros programas usando a CPU durante a medição (navegador, IDE), usar todos os processadores lógicos pode deixar a execução muito mais lenta. A cada iteração todas as threads esperam a mais lenta na barreira do fim do `parallel for`, e por padrão o OpenMP as deixa girando ativamente nessa espera, disputando CPU com a thread atrasada. Nesse caso, feche os outros programas, use menos threads ou rode com `OMP_WAIT_POLICY=passive ./calor_omp ...`.
