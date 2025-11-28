# Bateria Antiaérea — Versão Enxuta

Implementação compacta do jogo da bateria antiaérea em C, usando SDL2 para janela/renderização e pthreads + semáforos POSIX para coordenar as quatro threads exigidas no enunciado.

## Estrutura

```
src/
  jogo.h       # constantes, tipos, variáveis globais e protótipos
  logic.c      # estado compartilhado, semáforos e threads loader/spawner/physics
  main.c       # SDL (input/render), HUD e coordenação das threads
/docs
  architecture.md
  overview.txt
Makefile
README.md
```

## Dependências

- SDL2 (headers + bibliotecas de desenvolvimento)
- pthreads (fornecido no macOS/Linux)
- `pkg-config` ou `sdl2-config` para localizar as flags (opcional)

## Build e execução

```bash
make                # compila o binário `game`
make run            # executa no modo fácil (padrão)
make run ARGS="--mode=medio"   # executa em outra dificuldade
```

Se `pkg-config`/`sdl2-config` não estiverem disponíveis, o Makefile usa includes/libs padrão (`-I/usr/include/SDL2`, `-lSDL2`). Ajuste conforme necessário.

### Dificuldades

- `--mode=facil`: 3 lançadores, recarga 420ms, 20 naves, velocidade 100 px/s.
- `--mode=medio`: 5 lançadores, recarga 750 ms, 30 naves, velocidade 180 px/s.
- `--mode=dificil`: 7 lançadores, recarga 1050 ms, 40 naves, velocidade 220 px/s.

## Controles

- `ESC` ou fechar janela: encerra o jogo.
- Direção de disparo:
  - `W` ou `↑`: vertical para cima
  - `Q`: diagonal para cima/esquerda
  - `E`: diagonal para cima/direita
  - `A` ou `←`: horizontal esquerda
  - `D` ou `→`: horizontal direita
- `Espaço`: dispara um foguete a partir do primeiro lançador carregado.

A HUD no título mostra `Munição: pronto/k | Abatidas | Chegadas`. A base desenhada inclui as baterias correspondentes a cada lançador; verdes indicam slots carregados. Vitória ocorre ao derrubar ≥ 50 % das naves; derrota quando mais da metade alcança o solo.
