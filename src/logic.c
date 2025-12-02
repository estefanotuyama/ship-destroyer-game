#include "jogo.h"

#include <errno.h>
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

// Definição dos modos de dificuldade. Cada modo ajusta a quantidade de slots de mísseis,
// o tempo de recarga, o total de inimigos e a velocidade deles.
const Modo MODO_FACIL = {3, 420, 20, 100.0f};
const Modo MODO_MEDIO = {5, 750, 30, 180.0f};
const Modo MODO_DIFICIL = {7, 1050, 40, 220.0f};

// Define as 5 direções de tiro possíveis, incluindo retas e diagonais.
// Os valores são vetores normalizados (comprimento 1) para manter a velocidade constante.
const Direcao DIRECOES[5] = {
    { 0.0f, -1.0f},      // Cima
    {-0.7071f, -0.7071f}, // Diagonal Esquerda-Cima
    { 0.7071f, -0.7071f}, // Diagonal Direita-Cima
    {-1.0f, 0.0f},      // Esquerda
    { 1.0f, 0.0f}       // Direita
};

// ## Definição das Variáveis Globais ##
// Estas são as variáveis de estado do jogo, compartilhadas entre as threads.

Modo modo;
atomic_int executando = 1; // Flag para controlar a execução do jogo de forma segura entre threads.
Resultado resultado = RESULTADO_NENHUM;
pthread_mutex_t g_mutex_entidades = PTHREAD_MUTEX_INITIALIZER; // Mutex para proteger dados das entidades.

// Variáveis para o padrão produtor-consumidor (recarga de mísseis).
pthread_mutex_t pc_mutex = PTHREAD_MUTEX_INITIALIZER;
pthread_cond_t cond_slot_livre = PTHREAD_COND_INITIALIZER;
pthread_cond_t cond_foguete_pronto = PTHREAD_COND_INITIALIZER;
int foguetes_carregados;

// Arrays para armazenar ponteiros para as entidades ativas no jogo.
Alvo* alvos[MAX_ALVOS];
Foguete* foguetes[MAX_FOGUETES];
bool lancadores_carregados[MAX_LANCADORES]; // true se um lançador tem um míssil pronto.

// Contadores de estado do jogo.
int nAlvos,          // Número atual de alvos na tela.
    nFoguetes,       // Número atual de foguetes na tela.
    acertos,         // Alvos destruídos.
    chegadas,        // Alvos que chegaram à base.
    gerados,         // Total de alvos já criados.
    indice_direcao;  // Direção de tiro selecionada.

// Reinicia o estado do jogo para começar uma nova partida.
void reiniciar_estado(void){
    // Trava o mutex para limpar os vetores de entidades com segurança.
    pthread_mutex_lock(&g_mutex_entidades);
    for (int i = 0; i < nAlvos; ++i) {
        if (alvos[i]) alvos[i]->ativo = false; // Desativa para que a thread da entidade termine.
    }
    for (int i = 0; i < nFoguetes; ++i) {
        if (foguetes[i]) foguetes[i]->ativo = false;
    }
    nAlvos = nFoguetes = acertos = chegadas = gerados = 0;
    pthread_mutex_unlock(&g_mutex_entidades);

    // Zera o contador de foguetes.
    pthread_mutex_lock(&pc_mutex);
    foguetes_carregados = 0;
    pthread_mutex_unlock(&pc_mutex);

    // Reseta outras variáveis de estado.
    indice_direcao = 0;
    resultado = RESULTADO_NENHUM;
    atomic_store(&executando, 1); // Sinaliza que o jogo pode começar.
    for (int i = 0; i < MAX_LANCADORES; ++i) {
        lancadores_carregados[i] = false;
    }
}

// Define o estado de execução do jogo e acorda threads que possam estar esperando.
void definir_executando(int valor){
    atomic_store(&executando, valor);
    // Acorda todas as threads que esperam por condições de produtor/consumidor,
    // para que elas possam verificar a flag `executando` e terminar se necessário.
    pthread_mutex_lock(&pc_mutex);
    pthread_cond_broadcast(&cond_slot_livre);
    pthread_cond_broadcast(&cond_foguete_pronto);
    pthread_mutex_unlock(&pc_mutex);
}

// Encontra o próximo slot de lançador vazio e o marca como carregado.
// Retorna o índice do slot ou -1 se nenhum estiver disponível.
int carregar_proximo_lancador(void){
    for (int i = 0; i < modo.slots && i < MAX_LANCADORES; ++i) {
        if (!lancadores_carregados[i]) {
            lancadores_carregados[i] = true;
            return i;
        }
    }
    return -1;
}

// Encontra um slot carregado, o marca como vazio (disparado) e retorna seu índice.
// Retorna -1 se nenhum estiver carregado.
int disparar_slot(void)
{
    for (int i = 0; i < modo.slots && i < MAX_LANCADORES; ++i) {
        if (lancadores_carregados[i]) {
            lancadores_carregados[i] = false;
            return i;
        }
    }
    return -1;
}

// Restaura o estado de um lançador para "carregado". Usado se o disparo falhar.
void restaurar_lancador(int idx){
    if (idx < 0 || idx >= modo.slots || idx >= MAX_LANCADORES) return;
    lancadores_carregados[idx] = true;
}

// Gera um número de ponto flutuante aleatório em um intervalo.
// Usa `rand_r` para ser seguro em ambientes com threads.
float aleatorio_entre(unsigned int *seed, float min, float max){
    if (max <= min) return min;
    float t = (float)rand_r(seed) / (float)RAND_MAX;
    return min + t * (max - min);
}

// Aloca memória para um novo alvo, o inicializa e o adiciona ao vetor de alvos.
Alvo* adicionar_alvo(float x){
    if (nAlvos >= MAX_ALVOS) return NULL;
    Alvo *a = malloc(sizeof(Alvo));
    if (!a) return NULL;
    a->x = x;
    a->y = 0.0f;
    a->ativo = true;
    a->reap = false; // Inicializa a flag de "reap" para indicar que a thread ainda está ativa.
    alvos[nAlvos++] = a;
    return a;
}

// Aloca memória para um novo foguete, o inicializa e o adiciona ao vetor de foguetes.
Foguete* adicionar_foguete(float x, float y, float vx, float vy){
    if (nFoguetes >= MAX_FOGUETES) return NULL;
    Foguete *f = malloc(sizeof(Foguete));
    if (!f) return NULL;
    f->x = x;
    f->y = y;
    f->vx = vx;
    f->vy = vy;
    f->ativo = true;
    f->reap = false; // Inicializa a flag de "reap" para indicar que a thread ainda está ativa.
    foguetes[nFoguetes++] = f;
    return f;
}

// Remove um alvo do vetor de forma eficiente (troca com o último e decrementa o contador).
void remover_alvo(int idx){
    free(alvos[idx]);
    alvos[idx] = alvos[--nAlvos];
}

// Remove um foguete do vetor.
void remover_foguete(int idx){
    free(foguetes[idx]);
    foguetes[idx] = foguetes[--nFoguetes];
}

// Verifica se dois retângulos se sobrepõem (detecção de colisão AABB).
bool retangulos_sobrepostos(float ax, float ay, float aw, float ah,
                           float bx, float by, float bw, float bh){
    return !(ax + aw < bx || bx + bw < ax || ay + ah < by || by + bh < ay);
}


// ## THREADS ##

// Lógica da thread que carrega os mísseis (Produtor).
void *thread_carregador(void *arg){
    (void)arg;
    while (atomic_load(&executando)) {
        SDL_Delay((Uint32)modo.ms_recarga); // Simula o tempo de recarga.

        pthread_mutex_lock(&pc_mutex);
        // Espera até que haja um slot de lançamento livre.
        while (foguetes_carregados >= modo.slots && atomic_load(&executando)) {
            pthread_cond_wait(&cond_slot_livre, &pc_mutex);
        }

        if (!atomic_load(&executando)) {
            pthread_mutex_unlock(&pc_mutex);
            break; // Sai se o jogo terminou enquanto esperava.
        }

        // Tenta marcar um slot como carregado.
        pthread_mutex_lock(&g_mutex_entidades);
        int slot = carregar_proximo_lancador();
        pthread_mutex_unlock(&g_mutex_entidades);

        // Se conseguiu carregar, incrementa o contador e avisa o consumidor (jogador).
        if (slot >= 0) {
            foguetes_carregados++;
            pthread_cond_signal(&cond_foguete_pronto);
        }

        pthread_mutex_unlock(&pc_mutex);
    }
    return NULL;
}

// Lógica da thread que gera os alvos inimigos em intervalos.
void *thread_gerador_alvos(void *arg){
    (void)arg;
    unsigned int seed = (unsigned int)time(NULL) ^ (unsigned int)(uintptr_t)pthread_self();
    float passoPista = (JANELA_L - ALVO_L);
    if (PISTAS_ALVOS > 1) passoPista /= (float)(PISTAS_ALVOS - 1);

    while (atomic_load(&executando) && gerados < modo.total) {
        int pista = rand_r(&seed) % PISTAS_ALVOS;
        float spawnX = pista * passoPista;

        pthread_mutex_lock(&g_mutex_entidades);
        if (gerados < modo.total) {
            Alvo* a = adicionar_alvo(spawnX);
            if (a) {
                gerados++;
                // Cria uma thread dedicada para este novo alvo.
                pthread_create(&a->tid, NULL, thread_alvo, a);
            }
        }
        pthread_mutex_unlock(&g_mutex_entidades);
        SDL_Delay(700); // Intervalo entre a criação de alvos.
    }
    return NULL;
}

// Lógica da thread que controla um único alvo.
void *thread_alvo(void *arg) {
    Alvo *a = (Alvo *)arg;
    const float dt = 1.0f / 60.0f; // Delta time para movimento suave.
    const float velocidade_alvo = modo.velocidade_alvo;

    while (atomic_load(&executando) && a->ativo) {
        a->y += velocidade_alvo * dt; // Move o alvo para baixo.

        // Se o alvo atingiu o chão...
        if (a->y >= NIVEL_SOLO) {
            pthread_mutex_lock(&g_mutex_entidades);
            if (a->ativo) {
                a->ativo = false; // Desativa o alvo.
                chegadas++;       // Incrementa o contador de invasores.
            }
            pthread_mutex_unlock(&g_mutex_entidades);
            break;
        }
        SDL_Delay(16); // Aproximadamente 60 FPS.
    }
    a->reap = true; // Sinaliza que a thread terminou e o recurso pode ser liberado.
    return NULL;
}

// Lógica da thread que controla um único foguete.
void *thread_foguete(void *arg) {
    Foguete *f = (Foguete *)arg;
    const float dt = 1.0f / 60.0f;

    while (atomic_load(&executando) && f->ativo) {
        // Move o foguete de acordo com seu vetor de velocidade.
        f->x += f->vx * dt;
        f->y += f->vy * dt;

        // Se o foguete saiu da tela, desativa-o.
        if (f->x < -FOGUETE_L || f->x > JANELA_L + FOGUETE_L ||
            f->y < -FOGUETE_A || f->y > JANELA_A + FOGUETE_A) {
            f->ativo = false;
            break;
        }

        pthread_mutex_lock(&g_mutex_entidades);
        // Verifica colisão com todos os alvos ativos.
        for (int i = 0; i < nAlvos; i++) {
            Alvo *a = alvos[i];
            if (a && a->ativo) {
                if (retangulos_sobrepostos(f->x, f->y, FOGUETE_L, FOGUETE_A, a->x, a->y, ALVO_L, ALVO_A)) {
                    a->ativo = false; // Desativa o alvo.
                    f->ativo = false; // Desativa o foguete.
                    acertos++;        // Incrementa o placar.
                    break;
                }
            }
        }

        // Verifica condições de vitória ou derrota.
        bool vitoria = acertos >= (modo.total + 1) / 2;
        bool derrota = chegadas > modo.total / 2;

        pthread_mutex_unlock(&g_mutex_entidades);

        // Se o jogo acabou, define a flag global para encerrar tudo.
        if ((vitoria || derrota) && resultado == RESULTADO_NENHUM) {
            resultado = vitoria ? RESULTADO_VITORIA : RESULTADO_DERROTA;
            definir_executando(0);
        }
        SDL_Delay(16);
    }
    f->reap = true; // Sinaliza que a thread terminou e o recurso pode ser liberado.
    return NULL;
}
