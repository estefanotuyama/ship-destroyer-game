# Arquitetura do Jogo

## Visão Geral
O jogo é implementado em C, utilizando SDL2 para renderização e entrada, e pthreads para concorrência. A arquitetura foi refatorada de um modelo centralizado para um design de **uma thread por entidade**, onde cada alvo e foguete gerencia seu próprio ciclo de vida. O padrão produtor-consumidor (carregador/jogador) foi implementado com um mutex e duas variáveis de condição.

## Threads
- **Main**: é responsável por inicializar o SDL, tratar a entrada do teclado, coordenar o início e o fim do jogo, e renderizar a cena. Além disso, a thread principal agora é responsável por **liberar a memória** de entidades que se tornam inativas (`ativo = false`).
- **`thread_carregador`**: atua como o produtor. Em um loop, aguarda um slot de lançamento ficar vago (sinalizado pela CV `cond_slot_livre`), simula um tempo de recarga com `SDL_Delay`, e então carrega um novo foguete, sinalizando a CV `cond_foguete_pronto`.
- **`thread_gerador_alvos`**: gera um número pré-definido de alvos em intervalos de tempo. A cada iteração, cria e destaca uma nova `thread_alvo`.
- **`thread_alvo`**: cada alvo possui sua própria thread, que o move verticalmente para baixo. Se o alvo atinge o solo, sua flag `ativo` é marcada como `false` e a thread encerra.
- **`thread_foguete`**: cada foguete também possui sua própria thread. Ela atualiza a posição do foguete e verifica colisões com todos os alvos ativos. Se uma colisão ocorre, as flags `ativo` de ambos (foguete e alvo) são marcadas como `false`, e as threads correspondentes encerram. Esta thread também verifica as condições de vitória ou derrota.

## Sincronização
- **Mutex e Variáveis de Condição**:
  - `pc_mutex`, `cond_slot_livre`, e `cond_foguete_pronto` gerenciam o padrão produtor-consumidor. O `pc_mutex` protege o contador `foguetes_carregados`.
- **Mutex Global de Entidades**:
  - `g_mutex_entidades` protege o acesso aos vetores de ponteiros `alvos` e `foguetes`, bem como os contadores associados (`nAlvos`, `nFoguetes`, `acertos`, etc.). Ele garante que a criação, remoção e verificação de entidades sejam atômicas.
- **Flags Atômicas**:
  - `executando`: uma flag global que sinaliza para todas as threads se o jogo está em execução. É definida como `0` para terminar o jogo.

## Estruturas Principais
- `Alvo { float x, y; pthread_t tid; bool ativo; }`
- `Foguete { float x, y, vx, vy; pthread_t tid; bool ativo; }`
- As entidades são alocadas dinamicamente (`malloc`) e rastreadas através de vetores de ponteiros (`Alvo*[]`, `Foguete*[]`). A flag `ativo` controla o ciclo de vida da entidade e sua thread. A remoção da memória é feita pela thread principal.

## Fluxo de Disparo
1. O jogador pressiona `Espaço`.
2. A thread principal (consumidor) bloqueia `pc_mutex` e verifica se `foguetes_carregados > 0`.
3. Se sim, decrementa o contador, sinaliza `cond_slot_livre` para o carregador e libera o mutex.
4. Com a confirmação de que um foguete pode ser disparado, a thread principal bloqueia `g_mutex_entidades`, cria a entidade do foguete, e cria sua `thread_foguete` destacada.

## Regras de Vitória/Derrota
- A verificação ocorre dentro da `thread_foguete` toda vez que um alvo é atingido, ou na `thread_alvo` quando um alvo atinge o solo.
- **Vitória**: `acertos >= (total + 1) / 2`.
- **Derrota**: `chegadas > total / 2`.
- Ao atingir uma dessas condições, a flag global `executando` é definida como `0`, sinalizando o fim do jogo para todas as threads.

## Estrutura dos Arquivos
- `src/jogo.h`: constantes, tipos, variáveis globais e protótipos.
- `src/logic.c`: implementa o estado global e a lógica de todas as threads (`carregador`, `gerador_alvos`, `alvo`, `foguete`).
- `src/main.c`: implementa o laço principal (SDL), tratamento de entrada, e funções de renderização.
- `docs/architecture.md`: este arquivo.
- `docs/overview.txt`: resumo de alto nível.
- `Makefile`: compila o projeto.
