// PX21 V81x: a musica de luta volta quando o jogador morre e recomeca a luta (caverna da 1a fase, 11_06; defeito do jogo original).
// Quem liga a musica e o objeto "MusicPlay", na porta da primeira luta. Se o ponto de volta fica depois dessa porta, ao morrer o Ben pede
// a musica de derrota e, na volta, ninguem pede a de luta outra vez. Aqui: guarda a ultima faixa pedida por um MusicPlay; se ela foi
// trocada pela derrota (ou parada pelo menu de pausa) e uma luta comeca sem ninguem pedir musica, o mesmo aviso e mandado ao tocador.
#pragma once
#include <chrono>
#include <cstdint>
#include <cstring>
namespace px21musica {
constexpr uint32_t kMandar = 0x16C660u;                                                  // nativa que manda um aviso a um objeto
constexpr uint32_t kTocar = 0xD436B967u, kParar = 0x51E02BE5u, kAtivar = 0x9B2E0D32u;    // avisos
constexpr uint32_t kTocador = 0x4C58208Eu, kMusicPlay = 0xD11FF62Bu, kLuta = 0x395D3C05u, kDerrota = 145u; // roteiros: tocador, MusicPlay, EnemyRegionLock
struct Estado { uint32_t tocador = 0, faixa = 0; bool perdida = false, pedir = false; std::chrono::steady_clock::time_point quando{}; };
inline Estado &e() { static Estado x; return x; }
inline uint32_t ler(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & 0x1FFFFFCu), 4); return v; }
inline uint32_t registro(const uint8_t *m, uint32_t ent) { const uint32_t r = ler(m, ent + 0x1E8u) & 0x1FFFFFFu; return r >= 0x100000u && r < 0x1FFFF00u ? r : 0u; }
inline uint32_t roteiro(const uint8_t *m, uint32_t ent) { const uint32_t r = registro(m, ent); return r ? ler(m, r + 0x10u) : 0u; }
inline bool chama(const uint8_t *m, uint32_t ent, const char *nome) { // o roteiro da entidade tem este nome?
    const uint32_t r = registro(m, ent), p = r ? ler(m, r + 4u) & 0x1FFFFFFu : 0u; return p >= 0x100000u && p < 0x1FFFF00u && std::strcmp(reinterpret_cast<const char *>(m + p), nome) == 0; }
inline uint32_t dono(const uint8_t *m, uint32_t numero) { // numero do objeto -> objeto (tabela do motor)
    const uint32_t t = ler(m, 0x222594u) & 0x1FFFFFFu; if (!numero || t < 0x100000u) return 0u;
    const uint32_t v = t + (numero & 0x1FFu) * 8u; return ler(m, v) == numero ? ler(m, v + 4u) & 0x1FFFFFFu : 0u; }
// todo aviso mandado por roteiro passa aqui antes de sair: a1 -> {objeto, aviso, quantos valores, valores...}
inline void aviso(const uint8_t *m, uint32_t ent, uint32_t fn, uint32_t a1) {
    if (fn != kMandar) return;
    const uint32_t msg = ler(m, a1 + 4u); if (msg != kTocar && msg != kParar && msg != kAtivar) return;
    const uint32_t para = dono(m, ler(m, a1)); if (para < 0x100000u) return;
    const uint32_t h = roteiro(m, para); Estado &E = e();
    if (msg == kAtivar) { // a area da luta fechou
        if (h == kLuta && E.perdida && E.faixa) { E.pedir = true; E.quando = std::chrono::steady_clock::now() + std::chrono::milliseconds(300); }
        return;
    }
    if (h != kTocador) return;
    const bool porta = roteiro(m, ent) == kMusicPlay;
    if (msg == kTocar) {
        // V82e (usuario 29/12/2026: "nao chamou ela quando morri e entrei em outro combate"): a derrota era reconhecida pelo nome "Ben", mas cada alien tem
        // o proprio roteiro e outro nome; morrer como alien apagava a faixa guardada. Todas as formas do jogador pedem a mesma faixa, a da derrota.
        const bool derrota = ler(m, a1 + 8u) != 0u && ler(m, a1 + 12u) == kDerrota;
        if (porta) { E.tocador = ler(m, a1); E.faixa = ler(m, a1 + 8u) ? ler(m, a1 + 12u) : 0u; E.perdida = E.pedir = false; }
        else if (derrota) E.perdida = true;
        else { E.faixa = 0; E.perdida = E.pedir = false; }                      // chefe, telas: musica propria
    } else if (!porta) {
        if (chama(m, ent, "PauseMenu")) E.perdida = true;                      // recomecar pelo menu
        else { E.faixa = 0; E.perdida = E.pedir = false; }                      // saiu para o mapa ou o menu principal
    }
}
// chamada a cada objeto; true = mandar agora (args recebe o aviso)
inline bool naHora(const uint8_t *m, uint32_t *args) {
    Estado &E = e(); if (!E.pedir || std::chrono::steady_clock::now() < E.quando) return false;
    E.pedir = E.perdida = false; const uint32_t t = dono(m, E.tocador); if (!t || roteiro(m, t) != kTocador) return false;
    args[0] = E.tocador; args[1] = kTocar; args[2] = 1u; args[3] = E.faixa; return true;
}
} // namespace px21musica
