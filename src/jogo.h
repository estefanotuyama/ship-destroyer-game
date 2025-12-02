#ifndef JOGO_H
#define JOGO_H

#if __has_include(<SDL2/SDL.h>)
#include <SDL2/SDL.h>
#else
#include <SDL.h>
#endif

#include <pthread.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdatomic.h>

// ## Constantes Globais ##
// Dimensões da janela e da área do jogo.
#define JANELA_L 960
#define JANELA_A 720
#define NIVEL_SOLO (JANELA_A - 60)

// Limites máximos de entidades ativas simultaneamente.
#define MAX_ALVOS 256
#define MAX_FOGUETES 256

// Propriedades das entidades do jogo.
#define VELOCIDADE_FOGUETE 460.0f
#define ALVO_L 64.0f
#define ALVO_A 36.0f
#define FOGUETE_L 6.0f
#define FOGUETE_A 14.0f

// Configurações da jogabilidade.
#define PISTAS_ALVOS 8      // Número de "faixas" verticais onde os alvos podem aparecer.
#define MAX_LANCADORES 8    // Limite de lançadores de mísseis na base.
#define BASE_L 80.0f
#define BASE_A 40.0f

// Macros para verificação de erros do SDL. Simplificam o tratamento de falhas.
#define REQ_SDL(expr) do { if (!(expr)) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); } } while (0)
#define REQ0_SDL(err) do { if ((err) != 0) { fprintf(stderr, "SDL: %s\n", SDL_GetError()); exit(1); } } while (0)

// ## Tipos de Dados ##
// Estrutura que define os parâmetros de um modo de dificuldade.
typedef struct {
    int slots;              // Número de lançadores disponíveis.
    int ms_recarga;         // Tempo de recarga de um foguete em milissegundos.
    int total;              // Total de alvos a serem gerados no modo.
    float velocidade_alvo;  // Velocidade com que os alvos descem.
} Modo;

// Vetor 2D simples para representar direções.
typedef struct { float x, y; } Direcao;

// Representa um alvo (inimigo).
typedef struct {
    float x, y;
    pthread_t tid;          // ID da thread que controla este alvo.
    bool ativo;             // `false` se o alvo foi destruído ou saiu da tela.
    bool reap;              // `true` se a thread do alvo terminou e o recurso está pronto para ser liberado.
} Alvo;

// Representa um foguete (projétil do jogador).
typedef struct {
    float x, y, vx, vy;     // Posição e velocidade (vetor de movimento).
    pthread_t tid;          // ID da thread que controla este foguete.
    bool ativo;             // `false` se o foguete colidiu ou saiu da tela.
    bool reap;              // `true` se a thread do foguete terminou e o recurso está pronto para ser liberado.
} Foguete;

// Enum para registrar o estado final do jogo.
typedef enum { RESULTADO_NENHUM, RESULTADO_VITORIA, RESULTADO_DERROTA } Resultado;


// ## Variáveis Globais Externas ##
// "extern" indica que estas variáveis são declaradas aqui, mas definidas em outro arquivo (logic.c).

// Modos de dificuldade pré-definidos.
extern const Modo MODO_FACIL;
extern const Modo MODO_MEDIO;
extern const Modo MODO_DIFICIL;

// Vetor de direções de lançamento possíveis.
extern const Direcao DIRECOES[5];

// Estado atual do jogo.
extern Modo modo;               // Modo de dificuldade selecionado.
extern atomic_int executando;   // Flag atômica (thread-safe) que controla o loop principal do jogo.
extern Resultado resultado;     // Armazena o resultado final (vitória/derrota).

// Mutex para proteger o acesso concorrente aos vetores de entidades (alvos/foguetes) e contadores.
extern pthread_mutex_t g_mutex_entidades;

// --- Produtor/Consumidor (Recarga de Mísseis) ---
extern pthread_mutex_t pc_mutex;            // Mutex para o sistema de recarga.
extern pthread_cond_t cond_slot_livre;      // para para sinalizar que um slot de lançamento está livre.
extern pthread_cond_t cond_foguete_pronto;  // para sinalizar que um foguete foi carregado.
extern int foguetes_carregados;             // Quantidade de foguetes prontos para disparar.

// --- Vetores de Entidades e Estado do Jogo ---
extern Alvo* alvos[MAX_ALVOS];
extern Foguete* foguetes[MAX_FOGUETES];
extern bool lancadores_carregados[MAX_LANCADORES]; // Estado de cada slot de lançamento.
extern int nAlvos,
           nFoguetes,
           acertos,
           chegadas,
           gerados,
           indice_direcao;

// ## Protótipos de Funções ##
// Funções de `logic.c` e `main.c` que são chamadas em múltiplos arquivos.

// --- Lógica de Lançamento ---
int carregar_proximo_lancador(void);
int disparar_slot(void);
void restaurar_lancador(int idx);

// --- Gerenciamento de Estado ---
void definir_executando(int valor);
void reiniciar_estado(void);

// --- Funções Auxiliares e de Entidade ---
float aleatorio_entre(unsigned int *seed, float min, float max);
Alvo* adicionar_alvo(float x);
Foguete* adicionar_foguete(float x, float y, float vx, float vy);
void remover_alvo(int idx);
void remover_foguete(int idx);
bool retangulos_sobrepostos(float ax, float ay, float aw, float ah,
                           float bx, float by, float bw, float bh);

// --- Threads ---
void *thread_carregador(void *arg);
void *thread_gerador_alvos(void *arg);
void *thread_alvo(void *arg);
void *thread_foguete(void *arg);

#endif // JOGO_H
