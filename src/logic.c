#include "game.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

/* Implementação das estruturas compartilhadas e threads auxiliares
 * (loader, spawner e physics), além dos utilitários de sincronização.
 */

// Mode: {quantidade de lançadores, tempo de recarga, numero de naves, velocidade}
const Mode MODE_FACIL = {3, 420, 20, 100.0f};
const Mode MODE_MEDIO = {5, 750, 30, 180.0f};
const Mode MODE_DIFIC = {7, 1050, 40, 220.0f};

const Dir DIRS[5] = {
    { 0.0f, -1.0f},
    {-0.7071f, -0.7071f},
    { 0.7071f, -0.7071f},
    {-1.0f, 0.0f},
    { 1.0f, 0.0f}
};

Mode mode;
atomic_int running = 1;
Result result = RESULT_NONE;
pthread_mutex_t mEntities = PTHREAD_MUTEX_INITIALIZER;
GameSemaphore slotsLivres;
GameSemaphore foguetesProntos;
/* Vetores principais compartilhados entre as threads. */
Alien aliens[MAX_ALIENS];
Rocket rockets[MAX_ROCKETS];
bool launchers_loaded[MAX_LAUNCHERS]; /* true = lançador carregado */
int nAliens,
    nRockets,
    hits,
    arrivals,
    spawned,
    direction_index;
atomic_int readyRockets;

// workaround pra poder rodar em macOS (macOS não implementa sem_init sem nome)
bool game_sem_init(GameSemaphore *s, unsigned int value){
    /* Cria semáforo portável. Em macOS usamos sem_open
     */
    if (!s) return false;
#if defined(__APPLE__)
    snprintf(s->name, sizeof(s->name), "/aa_sem_%d_%ld", getpid(), random());
    sem_unlink(s->name);
    s->handle = sem_open(s->name, O_CREAT | O_EXCL, 0600, value);
    if (s->handle == SEM_FAILED) {
        s->handle = NULL;
        s->name[0] = '\0';
        return false;
    }
    return true;
#else
    return sem_init(&s->handle, 0, value) == 0;
#endif
}

void game_sem_destroy(GameSemaphore *s){
    if (!s) return;
#if defined(__APPLE__)
    if (s->handle) {
        sem_close(s->handle);
        if (s->name[0]) sem_unlink(s->name);
        s->handle = NULL;
        s->name[0] = '\0';
    }
#else
    sem_destroy(&s->handle);
#endif
}

int game_sem_wait(GameSemaphore *s) {
#if defined(__APPLE__)
    return sem_wait(s->handle);
#else
    return sem_wait(&s->handle);
#endif
}

int game_sem_trywait(GameSemaphore *s) {
#if defined(__APPLE__)
    return sem_trywait(s->handle);
#else
    return sem_trywait(&s->handle);
#endif
}

int game_sem_post(GameSemaphore *s){
#if defined(__APPLE__)
    return sem_post(s->handle);
#else
    return sem_post(&s->handle);
#endif
}

int game_sem_value(GameSemaphore *s, int *v){
#if defined(__APPLE__)
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Wdeprecated-declarations"
    int rc = sem_getvalue(s->handle, v);
#pragma clang diagnostic pop
    return rc;
#else
    return sem_getvalue(&s->handle, v);
#endif
}

void reset_state(void){
    /* Restabelece contadores globais para uma nova partida. */
    nAliens = nRockets = hits = arrivals = spawned = 0;
    direction_index = 0;
    result = RESULT_NONE;
    atomic_store(&running, 1);
    atomic_store(&readyRockets, 0);
    for (int i = 0; i < MAX_LAUNCHERS; ++i) {
        launchers_loaded[i] = false;
    }
}

void set_running(int value){
    /* Atualiza flag global e acorda threads bloqueadas nos semáforos. */
    atomic_store(&running, value);
    game_sem_post(&slotsLivres);
    game_sem_post(&foguetesProntos);
}

int launcher_load_next(void){
    /* Marca o primeiro slot vazio como carregado e devolve seu índice. */
    for (int i = 0; i < mode.slots && i < MAX_LAUNCHERS; ++i) {
        if (!launchers_loaded[i]) {
            launchers_loaded[i] = true;
            return i;
        }
    }
    return -1;
}

int launcher_fire_slot(void)
{
    /* Seleciona o primeiro slot carregado para disparo. */
    for (int i = 0; i < mode.slots && i < MAX_LAUNCHERS; ++i) {
        if (launchers_loaded[i]) {
            launchers_loaded[i] = false;
            return i;
        }
    }
    return -1;
}

void launcher_restore(int idx){
    if (idx < 0) return;
    if (idx >= mode.slots || idx >= MAX_LAUNCHERS) return;
    launchers_loaded[idx] = true;
}

float frand_range(unsigned int *seed, float min, float max){
    if (max <= min) return min;
    float t = (float)rand_r(seed) / (float)RAND_MAX;
    return min + t * (max - min);
}

bool add_alien(float x){
    /* Insere nave no array fixo, caso haja espaço. */
    if (nAliens >= MAX_ALIENS) return false;
    aliens[nAliens++] = (Alien){x, 0.0f};
    return true;
}

bool add_rocket(float x, float y, float vx, float vy){
    /* Insere foguete no array fixo, caso haja espaço. */
    if (nRockets >= MAX_ROCKETS) return false;
    rockets[nRockets++] = (Rocket){x, y, vx, vy};
    return true;
}

void remove_alien(int idx){
    aliens[idx] = aliens[--nAliens];
}

void remove_rocket(int idx){
    rockets[idx] = rockets[--nRockets];
}

bool rect_overlap(float ax, float ay, float aw, float ah,
                  float bx, float by, float bw, float bh){
    /* Interseção simples AABB vs AABB. */
    return !(ax + aw < bx || bx + bw < ax || ay + ah < by || by + bh < ay);
}

void *loader_thread(void *arg){
    /* Produtor de foguetes: aguarda slot livre, recarrega, marca o
     * lançador correspondente e sinaliza munição pronta via semáforo. */
    (void)arg;
    while (atomic_load(&running)) {
        if (game_sem_wait(&slotsLivres) == -1) break;
        if (!atomic_load(&running)) {
            game_sem_post(&slotsLivres);
            break;
        }
        SDL_Delay((Uint32)mode.reload_ms);
        pthread_mutex_lock(&mEntities);
        int slot = launcher_load_next();
        pthread_mutex_unlock(&mEntities);
        if (slot >= 0) {
            atomic_fetch_add(&readyRockets, 1);
            game_sem_post(&foguetesProntos);
        } else {
            /* Não há slot livre (provável corrida com shutdown), devolve o semáforo. */
            game_sem_post(&slotsLivres);
        }
    }
    return NULL;
}

void *spawner_thread(void *arg){
    /* Geração de naves em trilhas horizontais predefinidas. */
    (void)arg;
    unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)pthread_self();
    float laneStep = (WINDOW_W - ALIEN_W);
    if (ALIEN_LANES > 1) laneStep /= (float)(ALIEN_LANES - 1);
    while (atomic_load(&running) && spawned < mode.total) {
        int lane = rand_r(&seed) % ALIEN_LANES;
        float spawnX = lane * laneStep;
        pthread_mutex_lock(&mEntities);
        if (spawned < mode.total && add_alien(spawnX)) {
            spawned++;
        }
        pthread_mutex_unlock(&mEntities);
        SDL_Delay(700);
    }
    return NULL;
}

void *physics_thread(void *arg){
    /* Atualiza posições e avalia colisões/condições de vitória/derrota. */
    (void)arg;
    const float dt = 1.0f / 60.0f;
    const float alien_speed = mode.alien_speed;
    while (atomic_load(&running)) {
        pthread_mutex_lock(&mEntities);
        for (int i = 0; i < nAliens; ) {
            Alien *a = &aliens[i];
            a->y += alien_speed * dt;
            if (a->y >= GROUND_Y) {
                remove_alien(i);
                arrivals++;
                continue;
            }
            i++;
        }
        for (int i = 0; i < nRockets; ) {
            Rocket *r = &rockets[i];
            r->x += r->vx * dt;
            r->y += r->vy * dt;
            if (r->x < -ROCKET_W || r->x > WINDOW_W + ROCKET_W ||
                r->y < -ROCKET_H || r->y > WINDOW_H + ROCKET_H) {
                remove_rocket(i);
                continue;
            }
            bool hit = false;
            for (int j = 0; j < nAliens; ++j) {
                Alien *a = &aliens[j];
                if (rect_overlap(r->x, r->y, ROCKET_W, ROCKET_H,
                                 a->x, a->y, ALIEN_W, ALIEN_H)) {
                    remove_alien(j);
                    hits++;
                    hit = true;
                    break;
                }
            }
            if (hit) {
                remove_rocket(i);
                continue;
            }
            i++;
        }
        bool victory = hits >= (mode.total + 1) / 2;
        bool defeat = arrivals > mode.total / 2;
        pthread_mutex_unlock(&mEntities);
        if (victory && result == RESULT_NONE) {
            result = RESULT_VICTORY;
            set_running(0);
        } else if (defeat && result == RESULT_NONE) {
            result = RESULT_DEFEAT;
            set_running(0);
        }
        SDL_Delay(16);
    }
    return NULL;
}
