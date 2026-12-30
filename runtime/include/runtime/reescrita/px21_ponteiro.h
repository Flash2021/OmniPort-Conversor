// PX21 V80zzg (usuario 25/12/2026: "fazer o menu responder ao mouse"): MOUSE NOS MENUS DO JOGO.
// Os roteiros dos menus ja trazem o ponteiro da versao de Wii: um objeto "WiiMenuCursor" com a posicao, e em cada opcao o teste "o ponteiro
// esta em cima?", que muda o cursor da tela. No PS2 ele nunca e criado ("se plataforma != 0x20, pula") e as funcoes que leem o ponteiro sao
// vazias. Aqui: (1) as comparacoes de plataforma da criacao e do proprio ponteiro passam a aceitar a nossa (1 = PS2, lida do jogo), so nesses roteiros;
// (2) as tres funcoes (ass_WiiGetPointerPos, ass_WiiGetPointerValidPoints, ass_WiiGetControllerType) devolvem o mouse. Botao esquerdo = X,
// direito = Triangulo (voltar). As linhas que o jogo nao conhece (PC Settings, Controller 2) e o sim/nao ficam em px21_opcoes_jogo.cpp.
// A thread da janela so grava aqui; quem le e a thread do jogo. Portavel: sem SDL neste arquivo. PX21_MOUSE=0 desliga.
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace px21ponteiro {
struct Estado {
    // da janela: posicao (0..1 na area da janela), tamanho em pixels, botoes agora (bit 0 esquerdo, 1 direito), toques e giros acumulados
    std::atomic<float> nx{0.5f}, ny{0.5f}; std::atomic<int> larg{0}, alt{0};
    std::atomic<uint32_t> botoes{0}, moveu{0}, esquerdos{0}, direitos{0}; std::atomic<int> roda{0};
    std::atomic<double> menuVisto{-1e9};    // hora (s) em que um menu que aceita o mouse apareceu
    // da thread do jogo
    bool ativo = false;                     // o ultimo comando foi do mouse (o controle ou o teclado desligam ate ele se mexer)
    float x = 0.0f, y = 0.0f;               // nas unidades do texto do jogo (centro da tela = 0, 0)
    double cursorVisto = -1e9, telaVista = -1e9, tituloVisto = -1e9, testou = -1e9, acertou = -1e9, livre = -1e9;
};
inline Estado &e() { static Estado s; return s; }
inline double agora() { static const auto i = std::chrono::steady_clock::now(); return std::chrono::duration<double>(std::chrono::steady_clock::now() - i).count(); }
inline bool ligado() { static const bool v = [] { const char *t = PX21_CHAVE("PX21_MOUSE"); return !(t && t[0] == '0'); }(); return v; }
inline bool menuNaTela() { return agora() - e().menuVisto.load(std::memory_order_relaxed) < 0.25; }

// V80zzj: ultima vez que o mapa (roteiro Ben10HubScreen) rodou: la o Enter vale so X (com o Start junto, o menu de pausa nascia e morria a cada zoom)
inline std::atomic<double> &mapaVisto() { static std::atomic<double> v{-10.0}; return v; }
inline bool mapaNaTela() { return agora() - mapaVisto().load(std::memory_order_relaxed) < 0.5; }
} // namespace px21ponteiro
