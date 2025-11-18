/* Loop principal do jogo: inicialização SDL, tratamento de entrada,
 * criação/junção das threads auxiliares e renderização dos elementos
 * básicos (naves/foguetes/base). Depende de game.h e logic.c.
 */

#include "game.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

static Mode parse_mode(int argc, char **argv)
{
    /* Seleciona dificuldade com base em argumento --mode=... */
    for (int i = 1; i < argc; ++i) {
        if (strncmp(argv[i], "--mode", 6) == 0) {
            const char *value = NULL;
            if (argv[i][6] == '=') value = argv[i] + 7;
            else if (i + 1 < argc) value = argv[i + 1];
            if (!value) continue;
            if (strcmp(value, "facil") == 0) return MODE_FACIL;
            if (strcmp(value, "medio") == 0) return MODE_MEDIO;
            if (strcmp(value, "dificil") == 0) return MODE_DIFIC;
        }
    }
    return MODE_FACIL;
}

static void update_window_title(SDL_Window *win)
{
    /* HUD textual exibido no título da janela. */
    int ready = 0;
    ready = atomic_load(&readyRockets);
    char title[160];
    snprintf(title, sizeof(title),
             "Munição: %d/%d | Abatidas: %d/%d | Chegadas: %d/%d",
             ready, mode.slots, hits, mode.total, arrivals, mode.total);
    SDL_SetWindowTitle(win, title);
}

static void draw_scene(SDL_Renderer *renderer)
{
    /* Render simples em 2D: limpa fundo, desenha base, foguetes e naves. */
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 18, 18, 18, 255));
    REQ0_SDL(SDL_RenderClear(renderer));

    float baseLeft = WINDOW_W * 0.5f - BASE_W * 0.5f; /* posiciona a base no centro */
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 180, 180, 180, 255));
    SDL_Rect base = {(int)baseLeft, (int)GROUND_Y, (int)BASE_W, (int)BASE_H};
    REQ0_SDL(SDL_RenderFillRect(renderer, &base));

    pthread_mutex_lock(&mEntities);
    float slotWidth = (mode.slots > 0) ? (BASE_W / (float)mode.slots) : BASE_W; /* extensão horizontal de cada tubo */
    for (int i = 0; i < mode.slots && i < MAX_LAUNCHERS; ++i) {
        float slotX = baseLeft + slotWidth * i + slotWidth * 0.25f;
        SDL_Rect tube = {(int)slotX, (int)(GROUND_Y - 12), (int)(slotWidth * 0.5f), 8};
        if (launchers_loaded[i]) {
            REQ0_SDL(SDL_SetRenderDrawColor(renderer, 90, 200, 130, 255));   /* verde = pronto */
        } else {
            REQ0_SDL(SDL_SetRenderDrawColor(renderer, 70, 80, 90, 255));     /* cinza = vazio */
        }
        REQ0_SDL(SDL_RenderFillRect(renderer, &tube));
    }
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 230, 210, 120, 255));
    for (int i = 0; i < nRockets; ++i) {
        SDL_Rect rect = {(int)rockets[i].x, (int)rockets[i].y, (int)ROCKET_W, (int)ROCKET_H};
        REQ0_SDL(SDL_RenderFillRect(renderer, &rect));
    }
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 210, 50, 50, 255));
    for (int i = 0; i < nAliens; ++i) {
        SDL_Rect rect = {(int)aliens[i].x, (int)aliens[i].y, (int)ALIEN_W, (int)ALIEN_H};
        REQ0_SDL(SDL_RenderFillRect(renderer, &rect));
    }
    pthread_mutex_unlock(&mEntities);

    SDL_RenderPresent(renderer);
}

static void handle_direction_key(SDL_Keycode key)
{
    /* Atualiza índice de direção conforme tecla utilizada. */
    if (key == SDLK_w || key == SDLK_UP) direction_index = 0;
    else if (key == SDLK_q) direction_index = 1;
    else if (key == SDLK_e) direction_index = 2;
    else if (key == SDLK_a || key == SDLK_LEFT) direction_index = 3;
    else if (key == SDLK_d || key == SDLK_RIGHT) direction_index = 4;
}

static void try_fire(void) {
    /* Tenta consumir munição e criar um novo foguete alinhado à direção atual. */
    if (game_sem_trywait(&foguetesProntos) != 0) return;
    int prev = atomic_fetch_sub(&readyRockets, 1);
    if (prev <= 0) {
        atomic_fetch_add(&readyRockets, 1);
        game_sem_post(&foguetesProntos);
        return;
    }

    Dir d = DIRS[direction_index];
    float vx = d.x * ROCKET_SPEED;
    float vy = d.y * ROCKET_SPEED;
    float baseLeft = WINDOW_W * 0.5f - BASE_W * 0.5f;         /* centro geométrico da base */
    float slotWidth = (mode.slots > 0) ? (BASE_W / (float)mode.slots) : BASE_W; /* largura útil por lançador */
    float startY = GROUND_Y - ROCKET_H;

    pthread_mutex_lock(&mEntities);
    int slot = launcher_fire_slot();
    if (slot < 0) {
        /* Corrida rara: sem slot disponível apesar do semáforo (ex.: esvaziado entre o trywait e o lock). */
        pthread_mutex_unlock(&mEntities);
        atomic_fetch_add(&readyRockets, 1);
        game_sem_post(&foguetesProntos);
        return;
    }
    float startX = baseLeft + slotWidth * (slot + 0.5f) - ROCKET_W * 0.5f;
    bool added = add_rocket(startX, startY, vx, vy); /* insere no vetor compartilhado */
    if (!added) {
        launcher_restore(slot); /* falha ao alocar foguete → devolve o slot */
    }
    pthread_mutex_unlock(&mEntities);

    if (!added) {
        atomic_fetch_add(&readyRockets, 1);
        game_sem_post(&foguetesProntos);
    } else {
        game_sem_post(&slotsLivres); /* libera espaço para o carregador */
    }
}

int main(int argc, char **argv)
{
    /* Configura estado, inicializa SDL, cria threads auxiliares e roda o loop principal. */
    mode = parse_mode(argc, argv);
    reset_state();
    srandom((unsigned)time(NULL));

    REQ0_SDL(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER));

    SDL_Window *win = SDL_CreateWindow("Bateria", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       WINDOW_W, WINDOW_H, SDL_WINDOW_SHOWN);
    REQ_SDL(win);
    SDL_Renderer *renderer = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    REQ_SDL(renderer);

    if (!game_sem_init(&slotsLivres, (unsigned int)mode.slots) ||
        !game_sem_init(&foguetesProntos, 0)) {
        fprintf(stderr, "Falha ao criar semaforos.\n");
        exit(1);
    }

    pthread_t loader, spawner, physics;
    if (pthread_create(&loader, NULL, loader_thread, NULL) ||
        pthread_create(&spawner, NULL, spawner_thread, NULL) ||
        pthread_create(&physics, NULL, physics_thread, NULL)) {
        fprintf(stderr, "Erro ao criar threads.\n");
        set_running(0);
    }

    Uint32 lastFrame = SDL_GetTicks();
    while (atomic_load(&running)) {
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                result = RESULT_NONE;
                set_running(0);
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE) {
                    result = RESULT_NONE;
                    set_running(0);
                } else if (key == SDLK_SPACE) {
                    try_fire();
                } else {
                    handle_direction_key(key);
                }
            }
        }

        Uint32 now = SDL_GetTicks();
        if (now - lastFrame >= 16) {
            draw_scene(renderer);
            update_window_title(win);
            lastFrame = now;
        } else {
            SDL_Delay(4);
        }
    }

    pthread_join(loader, NULL);
    pthread_join(spawner, NULL);
    pthread_join(physics, NULL);

    game_sem_destroy(&foguetesProntos);
    game_sem_destroy(&slotsLivres);

    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(win);
    SDL_Quit();

    if (result == RESULT_VICTORY) {
        printf("Vitória! Abatidas %d/%d, chegadas %d.\n", hits, mode.total, arrivals);
    } else if (result == RESULT_DEFEAT) {
        printf("Derrota. Abatidas %d/%d, chegadas %d.\n", hits, mode.total, arrivals);
    } else {
        printf("Jogo encerrado. Abatidas %d/%d, chegadas %d.\n", hits, mode.total, arrivals);
    }
    return 0;
}
