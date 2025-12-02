#include "jogo.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

// Analisa os argumentos da linha de comando para determinar o modo de jogo.
// Procura por "--mode=<valor>" ou "--mode <valor>".
static Modo parse_modo(int argc, char **argv)
{
    for (int i = 1; i < argc; ++i) {
        if (strncmp(argv[i], "--mode", 6) == 0) {
            const char *valor = NULL;
            if (argv[i][6] == '=') valor = argv[i] + 7; // Formato --mode=valor
            else if (i + 1 < argc) valor = argv[i + 1]; // Formato --mode valor
            
            if (!valor) continue;
            if (strcmp(valor, "facil") == 0) return MODO_FACIL;
            if (strcmp(valor, "medio") == 0) return MODO_MEDIO;
            if (strcmp(valor, "dificil") == 0) return MODO_DIFICIL;
        }
    }
    return MODO_FACIL; // Padrão se nenhum modo for especificado.
}

// Atualiza o título da janela com o status atual do jogo (HUD).
static void atualizar_titulo_janela(SDL_Window *win)
{
    // Acessa o número de foguetes carregados de forma segura.
    pthread_mutex_lock(&pc_mutex);
    int prontos = foguetes_carregados;
    pthread_mutex_unlock(&pc_mutex);
    
    char titulo[160];
    snprintf(titulo, sizeof(titulo),
             "Munição: %d/%d | Abatidos: %d/%d | Invasores: %d/%d",
             prontos, modo.slots, acertos, modo.total, chegadas, modo.total);
    SDL_SetWindowTitle(win, titulo);
}

// Desenha todos os elementos do jogo na tela.
static void desenhar_cena(SDL_Renderer *renderer)
{
    // Limpa a tela com uma cor de fundo escura.
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 18, 18, 18, 255));
    REQ0_SDL(SDL_RenderClear(renderer));

    // Desenha a base do jogador.
    float base_x = JANELA_L * 0.5f - BASE_L * 0.5f;
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 180, 180, 180, 255));
    SDL_Rect base = {(int)base_x, (int)NIVEL_SOLO, (int)BASE_L, (int)BASE_A};
    REQ0_SDL(SDL_RenderFillRect(renderer, &base));

    // Protege o acesso aos dados das entidades durante o desenho.
    pthread_mutex_lock(&g_mutex_entidades);

    // Desenha os tubos dos lançadores na base.
    float largura_slot = (modo.slots > 0) ? (BASE_L / (float)modo.slots) : BASE_L;
    for (int i = 0; i < modo.slots && i < MAX_LANCADORES; ++i) {
        float slot_x = base_x + largura_slot * i + largura_slot * 0.25f;
        SDL_Rect tubo = {(int)slot_x, (int)(NIVEL_SOLO - 12), (int)(largura_slot * 0.5f), 8};
        // Muda a cor para verde se o lançador estiver carregado.
        if (lancadores_carregados[i]) {
            REQ0_SDL(SDL_SetRenderDrawColor(renderer, 90, 200, 130, 255));
        } else {
            REQ0_SDL(SDL_SetRenderDrawColor(renderer, 70, 80, 90, 255));
        }
        REQ0_SDL(SDL_RenderFillRect(renderer, &tubo));
    }
    
    // Desenha os foguetes.
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 230, 210, 120, 255));
    for (int i = nFoguetes -1; i >= 0; --i) {
        Foguete* f = foguetes[i];
        if (f->reap) { // Se a thread do foguete terminou, faz o join e libera a memória.
            pthread_join(f->tid, NULL);
            remover_foguete(i);
        } else if (f->ativo) { // Apenas desenha se o foguete ainda estiver ativo.
            SDL_Rect rect = {(int)f->x, (int)f->y, (int)FOGUETE_L, (int)FOGUETE_A};
            REQ0_SDL(SDL_RenderFillRect(renderer, &rect));
        }
    }
    
    // Desenha os alvos.
    REQ0_SDL(SDL_SetRenderDrawColor(renderer, 210, 50, 50, 255));
    for (int i = nAlvos -1; i >= 0; --i) {
        Alvo* a = alvos[i];
        if (a->reap) { // Se a thread do alvo terminou, faz o join e libera a memória.
            pthread_join(a->tid, NULL);
            remover_alvo(i);
        } else if (a->ativo) { // Apenas desenha se o alvo ainda estiver ativo.
            SDL_Rect rect = {(int)a->x, (int)a->y, (int)ALVO_L, (int)ALVO_A};
            REQ0_SDL(SDL_RenderFillRect(renderer, &rect));
        }
    }
    pthread_mutex_unlock(&g_mutex_entidades);

    // Apresenta a cena renderizada na janela.
    SDL_RenderPresent(renderer);
}

// Mapeia as teclas de direção para o índice correspondente no vetor de direções.
static void tratar_tecla_direcao(SDL_Keycode key)
{
    if (key == SDLK_w || key == SDLK_UP) indice_direcao = 0;
    else if (key == SDLK_q) indice_direcao = 1;
    else if (key == SDLK_e) indice_direcao = 2;
    else if (key == SDLK_a || key == SDLK_LEFT) indice_direcao = 3;
    else if (key == SDLK_d || key == SDLK_RIGHT) indice_direcao = 4;
}

// Tenta disparar um foguete. (Lógica do Consumidor)
static void tentar_disparar(void) {
    bool disparou = false;
    // Verifica se há um foguete carregado.
    pthread_mutex_lock(&pc_mutex);
    if (foguetes_carregados > 0) {
        foguetes_carregados--;
        disparou = true;
        pthread_cond_signal(&cond_slot_livre); // Sinaliza ao carregador que um slot está livre.
    }
    pthread_mutex_unlock(&pc_mutex);

    if (!disparou) return; // Se não havia míssil, não faz nada.

    // Prepara os dados do novo foguete.
    Direcao d = DIRECOES[indice_direcao];
    float vx = d.x * VELOCIDADE_FOGUETE;
    float vy = d.y * VELOCIDADE_FOGUETE;
    float base_x = JANELA_L * 0.5f - BASE_L * 0.5f;
    float largura_slot = (modo.slots > 0) ? (BASE_L / (float)modo.slots) : BASE_L;
    float y_inicial = NIVEL_SOLO - FOGUETE_A;

    int slot = -1;
    Foguete* f = NULL;
    bool devolver_foguete = false;

    // Adiciona o foguete ao jogo.
    pthread_mutex_lock(&g_mutex_entidades);
    slot = disparar_slot(); // Pega um slot carregado.
    if (slot < 0) {
        devolver_foguete = true; // Se nenhum slot estava pronto, devolve o "crédito" do foguete.
    } else {
        float x_inicial = base_x + largura_slot * (slot + 0.5f) - FOGUETE_L * 0.5f;
        f = adicionar_foguete(x_inicial, y_inicial, vx, vy);
        if (!f) {
            // Falha ao alocar memória, devolve o slot e o crédito.
            restaurar_lancador(slot);
            devolver_foguete = true;
        }
    }
    pthread_mutex_unlock(&g_mutex_entidades);

    // Se o disparo falhou, devolve o foguete ao contador.
    if (devolver_foguete) {
        pthread_mutex_lock(&pc_mutex);
        foguetes_carregados++;
        pthread_mutex_unlock(&pc_mutex);
        return;
    }

    // Se tudo deu certo, cria a thread que vai controlar o foguete.
    if (f) {
        pthread_create(&f->tid, NULL, thread_foguete, f);
    }
}

// Ponto de entrada principal do programa.
int main(int argc, char **argv)
{
    modo = parse_modo(argc, argv);
    reiniciar_estado();
    srandom((unsigned)time(NULL)); // Inicializa o gerador de números aleatórios.

    // Inicializa o SDL.
    REQ0_SDL(SDL_Init(SDL_INIT_VIDEO | SDL_INIT_EVENTS | SDL_INIT_TIMER));

    // Cria a janela e o renderizador.
    SDL_Window *win = SDL_CreateWindow("Bateria Antiaérea", SDL_WINDOWPOS_CENTERED, SDL_WINDOWPOS_CENTERED,
                                       JANELA_L, JANELA_A, SDL_WINDOW_SHOWN);
    REQ_SDL(win);
    SDL_Renderer *renderer = SDL_CreateRenderer(win, -1, SDL_RENDERER_ACCELERATED);
    REQ_SDL(renderer);
    
    // Cria as threads principais: carregador de mísseis e gerador de alvos.
    pthread_t carregador, gerador_alvos;
    if (pthread_create(&carregador, NULL, thread_carregador, NULL) ||
        pthread_create(&gerador_alvos, NULL, thread_gerador_alvos, NULL)) {
        fprintf(stderr, "Erro ao criar threads.\n");
        definir_executando(0);
    }

    Uint32 ultimo_quadro = SDL_GetTicks();
    // Loop principal do jogo.
    while (atomic_load(&executando)) {
        SDL_Event ev;
        // Processa todos os eventos pendentes (teclado, fechar janela, etc.).
        while (SDL_PollEvent(&ev)) {
            if (ev.type == SDL_QUIT) {
                resultado = RESULTADO_NENHUM;
                definir_executando(0);
            } else if (ev.type == SDL_KEYDOWN) {
                SDL_Keycode key = ev.key.keysym.sym;
                if (key == SDLK_ESCAPE) {
                    resultado = RESULTADO_NENHUM;
                    definir_executando(0);
                } else if (key == SDLK_SPACE) {
                    tentar_disparar();
                } else {
                    tratar_tecla_direcao(key);
                }
            }
        }

        // Controle de framerate para não sobrecarregar a CPU.
        Uint32 agora = SDL_GetTicks();
        if (agora - ultimo_quadro >= 16) { // Aproximadamente 60 FPS
            desenhar_cena(renderer);
            atualizar_titulo_janela(win);
            ultimo_quadro = agora;
        } else {
            SDL_Delay(4); // Pequena pausa para economizar CPU.
        }
    }

    // Espera as threads principais terminarem.
    pthread_join(carregador, NULL);
    pthread_join(gerador_alvos, NULL);
    
    // Libera recursos de sincronização.
    pthread_mutex_destroy(&pc_mutex);
    pthread_cond_destroy(&cond_slot_livre);
    pthread_cond_destroy(&cond_foguete_pronto);

    // Libera recursos do SDL.
    SDL_DestroyRenderer(renderer);
    SDL_DestroyWindow(win);
    SDL_Quit();

    // Imprime o resultado final do jogo no console.
    if (resultado == RESULTADO_VITORIA) {
        printf("Vitória! %d alvos abatidos de %d. %d chegaram.\n", acertos, modo.total, chegadas);
    } else if (resultado == RESULTADO_DERROTA) {
        printf("Derrota. %d alvos abatidos de %d. %d chegaram.\n", acertos, modo.total, chegadas);
    } else {
        printf("Jogo encerrado. %d alvos abatidos de %d. %d chegaram.\n", acertos, modo.total, chegadas);
    }
    return 0;
}
