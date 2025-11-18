# Repository Guidelines
ignore this: codex resume 019a3bce-63ed-79c1-8973-0b2927b635f5
## Project Structure & Module Organization
- `src/`: três arquivos enxutos.
  - `game.h`: constantes, tipos compartilhados, protótipos e globals.
  - `logic.c`: estado global, semáforos, threads loader/spawner/physics.
  - `main.c`: inicialização SDL2, loop principal, input/render e coordenação.
- `docs/`: notas de arquitetura (`architecture.md`, `overview.txt`).
- `Makefile`: comandos de build/execução.

## Build & Run Commands
- `make`: compila o binário `game` (C11, SDL2, pthreads) em `build/`.
- `make run [ARGS="--mode=medio"]`: executa o jogo na dificuldade escolhida (`facil`, `medio`, `dificil`).
- `make clean`: remove artefatos (`build/`, `game`). Não há testes automatizados.

## Coding Style & Constraints
- Código em C enxuto (meta: 350–600 linhas totais); evite reintroduzir abstrações pesadas.
- Sem alocação dinâmica: use os arrays fixos (`MAX_ALIENS`, `MAX_ROCKETS`) e swap-delete.
- Apenas quatro threads (main, loader, spawner, physics) e dois semáforos (`slotsLivres`, `foguetesProntos`); siga o modelo produtor/consumidor.
- Indente com 4 espaços, mantenha warnings zero (`-Wall -Wextra -Wpedantic`).

## Feature & Testing Expectations
- Requisitos obrigatórios: disparo com cinco direções, vitória ≥50% abatidas, derrota >50% chegadas, HUD no título via `SDL_SetWindowTitle`.
- Após mudanças em física ou sincronização, rode `make run` em todos os modos para validar equilíbrio.

## Commit & Pull Request Guidelines
- Commits curtos/objetivos (ex.: `Ajusta tamanho das naves e trilhas fixas`).
- PRs: inclua resumo, passos de verificação (comandos executados), issues vinculadas e destaque impactos na concorrência.
- Evite importar bibliotecas extras ou aumentar significativamente o número de linhas sem consenso.

## Architecture Notes
- O jogo existe em duas camadas: SDL/main loop e lógica concorrente. Centralize novas funções em um desses blocos para preservar o design simples.
- Qualquer alteração que toque semáforos ou mutex deve manter a compatibilidade macOS (wrapper `game_sem_*`).
