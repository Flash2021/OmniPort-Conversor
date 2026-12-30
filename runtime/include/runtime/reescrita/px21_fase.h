// PX21 V81y: a fase do jogo que esta aberta e as cenas que vem a seguir.
#pragma once
#include <atomic>
#include <chrono>
#include <cstdint>
#include <cstdlib>
#include <mutex>
#include <string>
#include <vector>
#include "runtime/reescrita/px21_chaves.h" // V81v

// PX21 V80xx: FASE ATUAL = o ultimo pacote de fase (NN_MM.pss do GAME.WAD) que o jogo comecou a ler, como NNMM (ex.: 11_07 -> 1107);
// 0 = nenhum ainda. Escrito pelo leitor do WAD (px21_wad_folder_v71.h), lido por quem precisa saber a fase (ex.: moeda do chefe).
// Portavel (C++17), sem nada do sistema.
namespace px21fase {
inline std::atomic<int> &atual() { static std::atomic<int> f{0}; return f; }
} // namespace px21fase

// PX21 V80zzd (usuario 24/12/2026): o ajuste do fundo do painel vale so na fase da sala dele (52_05); nas outras, o original.
namespace px21fasepainel { inline std::atomic<bool> naFase{false}, naRua33{false}; /* naRua33: pacotes 33_xx (sombra do carro quebrado) */ }

// PX21 V80yy (etapa 21, defeito "quadros dobrados"): QUAL CENA O JOGO ESTA CARREGANDO, para o pacote HD carregar antes.
// O jogo le o disco por setores (um arquivo so). Uma leitura depois de 1,5 s sem ler nada abre uma "carga"; a 1a leitura grande dela
// (>= 64 KB, para a RAM do EE) da a chave: o setor onde comeca. Mesma cena = mesma leitura = mesma chave em toda partida.
// O pacote HD (px21_texturas_hd.h) anota, por chave, as texturas HD pedidas enquanto ela vale e guarda no cache; na proxima vez que a
// chave aparece, ja le e manda para a placa durante a carga, antes do 1o desenho (sem engasgo e sem a textura original aparecendo antes).
// Chave diferente ou lista vazia = como antes. Portavel (so C++17). PX21_HD_ANTES=0 desliga.
namespace px21hdcena {
inline std::atomic<uint32_t> &chave() { static std::atomic<uint32_t> c{0}; return c; } // 0 = nenhuma ainda (setor + 1)
// thread do jogo, a cada leitura do disco para a RAM do EE
inline void leitura(uint32_t lsn, uint32_t setores) {
    static int64_t ultima = -100000; static bool achou = true;
    const int64_t agora = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
    if (agora - ultima > 1500) achou = false; // carga nova
    ultima = agora;
    if (!achou && setores >= 32u) { achou = true; chave().store(lsn + 1u, std::memory_order_relaxed); }
}
// V80zi: pacotes (.pss/.psm) que o jogo comecou a ler (thread do disco -> thread do renderizador)
inline std::mutex &mxPacotes() { static std::mutex m; return m; }
inline std::vector<std::string> &pacotesLidos() { static std::vector<std::string> v; return v; }
inline void lendoPacote(const std::string &nome) { std::string n = nome; for (char &c : n) if (c >= 'A' && c <= 'Z') c = char(c + 32);
    std::lock_guard<std::mutex> l(mxPacotes()); if (pacotesLidos().size() < 64u) pacotesLidos().push_back(std::move(n)); }
inline std::vector<std::string> tirarPacotes() { std::lock_guard<std::mutex> l(mxPacotes()); std::vector<std::string> v; v.swap(pacotesLidos()); return v; }
} // namespace px21hdcena
