#ifndef GAME_H
#define GAME_H

/* Interfaces centrais do jogo da bateria antiaérea.
 * Reúne constantes, tipos, variáveis globais e protótipos
 * compartilhados entre o módulo de lógica (threads) e o
 * módulo principal (SDL/Input/Render).
 */

#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif

#include <pthread.h>
#include <semaphore.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>

#define WINDOW_W 960              /* largura da janela em pixels */
#define WINDOW_H 720              /* altura da janela em pixels  */
#define GROUND_Y (WINDOW_H - 60)  /* posição do “solo”           */
#define MAX_ALIENS 256            /* limite superior de naves    */
#define MAX_ROCKETS 256           /* limite superior de foguetes */
#define ROCKET_SPEED 460.0f       /* velocidade base do foguete  */
#define ALIEN_W 64.0f             /* largura do retângulo da nave*/
#define ALIEN_H 36.0f             /* altura da nave              */
#define ROCKET_W 6.0f             /* largura do projétil         */
#define ROCKET_H 14.0f            /* altura do projétil          */
#define ALIEN_LANES 8             /* quantidade de trilhas (x)   */
#define MAX_LAUNCHERS 8           /* k máximo suportado          */
#define BASE_W 80.0f              /* largura da base desenhada   */
#define BASE_H 40.0f              /* altura da base desenhada    */

/* Macros auxiliares para validar chamadas SDL. */
#define REQ_SDL(expr) do { if (!(expr)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); } } while (0)
#define REQ0_SDL(err) do { if ((err) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); } } while (0)

/* Parâmetros de dificuldade: slots, tempo de recarga, total de naves, velocidade das naves. */
typedef struct { int slots, reload_ms, total; float alien_speed; } Mode;

/* Vetor unitário representando direção do disparo. */
typedef struct { float x, y; } Dir;

/* Estruturas simples para naves e foguetes. */
typedef struct { float x, y; } Alien;
typedef struct { float x, y, vx, vy; } Rocket;

typedef enum { RESULT_NONE, RESULT_VICTORY, RESULT_DEFEAT } Result;

/* Wrapper portátil de semáforo (suporta sem_open no macOS). */
typedef struct {
#if defined(__APPLE__)
    sem_t *handle;
    char name[32];
#else
    sem_t handle;
#endif
} GameSemaphore;

extern const Mode MODE_FACIL;
extern const Mode MODE_MEDIO;
extern const Mode MODE_DIFIC;
extern const Dir DIRS[5];

extern Mode mode;
extern atomic_int running;
extern Result result;
extern pthread_mutex_t mEntities;
extern GameSemaphore slotsLivres;
extern GameSemaphore foguetesProntos;
extern Alien aliens[MAX_ALIENS];
extern Rocket rockets[MAX_ROCKETS];
extern bool launchers_loaded[MAX_LAUNCHERS];
extern int nAliens,
           nRockets,
           hits,
           arrivals,
           spawned,
           direction_index;
extern atomic_int readyRockets;

int launcher_load_next(void);
int launcher_fire_slot(void);
void launcher_restore(int idx);

bool game_sem_init(GameSemaphore *s, unsigned int value);
void game_sem_destroy(GameSemaphore *s);
int  game_sem_wait(GameSemaphore *s);
int  game_sem_trywait(GameSemaphore *s);
int  game_sem_post(GameSemaphore *s);
int  game_sem_value(GameSemaphore *s, int *v);

void set_running(int value);
void reset_state(void);

float frand_range(unsigned int *seed, float min, float max);
bool add_alien(float x);
bool add_rocket(float x, float y, float vx, float vy);
void remove_alien(int idx);
void remove_rocket(int idx);
bool rect_overlap(float ax, float ay, float aw, float ah,
                  float bx, float by, float bw, float bh);

void *loader_thread(void *arg);
void *spawner_thread(void *arg);
void *physics_thread(void *arg);

#endif // GAME_H
