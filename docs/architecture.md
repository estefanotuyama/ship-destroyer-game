# Arquitetura do jogo

## Visão Geral
Jogo implementado em C com SDL2 para renderização/entrada e pthreads + semáforos POSIX para concorrência. O objetivo é destacar o padrão produtor/consumidor: o carregador repõe foguetes, o jogador consome quando atira, e a física garante vitória/derrota conforme o enunciado.

## Threads
- **Main**: inicializa SDL, trata teclado, altera a direção atual, tenta disparar foguetes, atualiza o título da janela e desenha naves/foguetes. Também coordena o encerramento ao definir `running = 0` e aguardar os `pthread_join`.
- **Loader**: enquanto há slots livres, aguarda `sem_wait(slotsLivres)`, dorme `reload_ms` e faz `sem_post(foguetesProntos)`. Para automaticamente quando o jogo termina.
- **Spawner**: gera até `m` naves. A cada iteração escolhe `x` aleatório, insere no vetor fixo de naves (protegido por mutex) e dorme um intervalo constante.
- **Updater**: executa a física. Move naves verticalmente, move foguetes segundo a direção selecionada no momento do disparo, aplica colisão retângulo vs retângulo, contabiliza abatidas/chegadas, remove entidades inativas via swap-delete e verifica condições de vitória/derrota.

## Sincronização
- **Semáforos**: `slotsLivres` (inicia com `k`) e `foguetesProntos` (inicia em 0) implementam o fluxo produtor/consumidor entre loader e jogador. Um contador atômico (`readyRockets`) mantém o valor exibido no HUD. Há um wrapper pequeno para usar `sem_open` no macOS quando `sem_init` não está disponível.
- **Mutex**: `mEntities` protege os arrays fixos `aliens[]` e `rockets[]`, bem como os contadores `nAliens`, `nRockets`, `hits`, `arrivals` e `spawned`.
- **Flags atômicas**: `running` (estado global) e `readyRockets` (munição pronta exibida no HUD).

## Estruturas Principais
- `Alien { float x, y; }` e `Rocket { float x, y, vx, vy; }` com tamanhos fixos `MAX_ALIENS` e `MAX_ROCKETS` (256 cada). Remoção usa swap-delete (`arr[i] = arr[--count]`).
- `Mode` define os parâmetros de cada dificuldade: `slots`, `reload_ms`, `total`, `alien_speed`.
- `Dir` armazena vetores unitários das cinco direções possíveis; o disparo usa uma tabela para converter índice -> `(vx, vy)`.

## Fluxo de Disparo
1. Jogador pressiona `Espaço`.
2. Main thread faz `sem_trywait(foguetesProntos)`.
3. Em sucesso: consome o primeiro lançador carregado, cria foguete na respectiva posição da base com velocidade alinhada à direção atual, insere no vetor protegido por mutex e faz `sem_post(slotsLivres)` liberando o lançador.
4. Em falha: nenhum foguete disponível → nada acontece.

## Regras de Vitória/Derrota
- Vitória: `hits >= (total + 1) / 2` (≥ 50 % abatidas).
- Derrota: `arrivals > total / 2` (> 50 % chegaram ao solo).
- Updater ajusta `result` e chama `set_running(0)` para sinalizar o término ao restante das threads.

## Estrutura dos Arquivos
- `src/game.h`: constantes, tipos, variáveis globais e protótipos compartilhados.
- `src/logic.c`: implementa estado global, wrappers de semáforo e as três threads auxiliares.
- `src/main.c`: laço SDL (input/render), criação das threads e shutdown ordenado.
- `docs/overview.txt`: resumo textual das responsabilidades.
- `Makefile`: build simples (usa `pkg-config`/`sdl2-config` quando disponíveis).

Essa abordagem mantém todas as funcionalidades exigidas, porém com código enxuto (≈ 420 linhas) e sem alocação dinâmica ou subsistemas opcionais.
