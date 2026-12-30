#pragma once
#include <algorithm>
#include <array>
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <sstream>
#include <string>
#include <unordered_map>
#include <vector>
#include <set>
#include <cstddef>
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/gfx/px21_gfx.h"
#include "runtime/gfx/px21_gravador.h" // V80ws
#include "runtime/gfx/px21_rhi.h"
#include "runtime/reescrita/px21_dono_botoes.h" // V80zzy
#include "runtime/reescrita/px21_icones.h"
#include "runtime/reescrita/px21_icones_tela.h" // V80xa
#include "runtime/reescrita/px21_memoria.h"
#include "runtime/reescrita/px21_pak.h" // V80wi
#include "runtime/reescrita/px21_fase.h"
#include "runtime/reescrita/px21_hd_fases.h" // V80zi
#include "runtime/reescrita/px21_pastas.h" // V80yy

// PX21 V80ws: BC7 dos pacotes de textura (texturas.pak versao 2, feitos por ferramentas_pak/pak_bc7.cpp). MODO 6 (um par de cores
// RGBA por bloco 4x4, 16 passos) e, V80xk, MODO 7 (dois grupos com um par cada, 4 passos: blocos com 3 cores). A placa decodifica sozinha; aqui fica o tamanho da cadeia de niveis e a decodificacao pelo processador
// para quem nao tem BC7 (celular, placa antiga). Portavel: so contas.
namespace px21bc7 {
inline uint32_t niveis(uint32_t w, uint32_t h) { uint32_t n = 1; while (w > 1u || h > 1u) { w = std::max(1u, w / 2u); h = std::max(1u, h / 2u); ++n; } return n; }
inline size_t bytesNivel(uint32_t w, uint32_t h) { return size_t((w + 3u) / 4u) * ((h + 3u) / 4u) * 16u; }
inline size_t bytesCadeia(uint32_t w, uint32_t h) { size_t t = 0; for (;;) { t += bytesNivel(w, h); if (w == 1u && h == 1u) return t; w = std::max(1u, w / 2u); h = std::max(1u, h / 2u); } }
inline constexpr uint16_t PART2[64]={0xcccc,0x8888,0xeeee,0xecc8,0xc880,0xfeec,0xfec8,0xec80,0xc800,0xffec,0xfe80,0xe800,0xffe8,0xff00,0xfff0,0xf000,0xf710,0x8e,0x7100,0x8ce,0x8c,0x7310,0x3100,0x8cce,0x88c,0x3110,0x6666,0x366c,0x17e8,0xff0,0x718e,0x399c,0xaaaa,0xf0f0,0x5a5a,0x33cc,0x3c3c,0x55aa,0x9696,0xa55a,0x73ce,0x13c8,0x324c,0x3bdc,0x6996,0xc33c,0x9966,0x660,0x272,0x4e4,0x4e40,0x2720,0xc936,0x936c,0x39c6,0x639c,0x9336,0x9cc6,0x817e,0xe718,0xccf0,0xfcc,0x7744,0xee22};
inline constexpr uint8_t ANC2[64]={15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,15,2,8,2,2,8,8,15,2,8,2,2,8,8,2,2,15,15,6,8,2,8,15,15,2,8,2,2,2,15,15,6,6,2,6,8,15,15,2,2,15,15,15,15,15,2,2,15};
// nivel 0 -> RGBA8 (R no byte 0). false: dados curtos ou bloco de outro modo
inline bool decodificar(const uint8_t *d, size_t bytes, uint32_t w, uint32_t h, std::vector<uint32_t> &out) {
    static const uint32_t W4[16] = {0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64};
    if (!w || !h || bytes < bytesNivel(w, h)) return false;
    out.resize(size_t(w) * h);
    for (uint32_t by = 0; by < (h + 3u) / 4u; ++by) for (uint32_t bx = 0; bx < (w + 3u) / 4u; ++bx, d += 16) {
        uint32_t pos = 0; const auto le = [&](uint32_t q) { uint32_t v = 0; for (uint32_t i = 0; i < q; ++i, ++pos) v |= uint32_t(d[pos >> 3] >> (pos & 7u) & 1u) << i; return v; };
        if (d[0] == 128u) { // V80xk: modo 7
            (void)le(8); const uint32_t P = le(6); static const uint32_t W2[4] = {0, 21, 43, 64}; uint32_t q[4][4], pal[2][4] = {};
            for (int c = 0; c < 4; ++c) for (int k = 0; k < 4; ++k) q[k][c] = le(5) << 1;
            for (int k = 0; k < 4; ++k) { const uint32_t p = le(1); for (int c = 0; c < 4; ++c) { q[k][c] |= p; q[k][c] = (q[k][c] << 2) | (q[k][c] >> 4); } }
            for (int g = 0; g < 2; ++g) for (int i = 0; i < 4; ++i) for (int c = 0; c < 4; ++c) pal[g][i] |= (((64u - W2[i]) * q[g * 2][c] + W2[i] * q[g * 2 + 1][c] + 32u) >> 6) << (8 * c);
            for (uint32_t k = 0; k < 16u; ++k) { const uint32_t i = le(k == 0u || k == ANC2[P] ? 1u : 2u), x = bx * 4u + (k & 3u), y = by * 4u + (k >> 2); if (x < w && y < h) out[size_t(y) * w + x] = pal[PART2[P] >> k & 1u][i]; }
            continue;
        }
        if (le(7) != 64u) return false;
        uint32_t e[2][4]; for (int c = 0; c < 4; ++c) { e[0][c] = le(7) << 1; e[1][c] = le(7) << 1; }
        for (int l = 0; l < 2; ++l) { const uint32_t p = le(1); for (int c = 0; c < 4; ++c) e[l][c] |= p; }
        uint32_t pal[16]; for (int i = 0; i < 16; ++i) { pal[i] = 0; for (int c = 0; c < 4; ++c) pal[i] |= (((64u - W4[i]) * e[0][c] + W4[i] * e[1][c] + 32u) >> 6) << (8 * c); }
        for (uint32_t k = 0; k < 16u; ++k) { const uint32_t i = le(k ? 4u : 3u), x = bx * 4u + (k & 3u), y = by * 4u + (k >> 2); if (x < w && y < h) out[size_t(y) * w + x] = pal[i]; }
    }
    return true;
}
} // namespace px21bc7

// PX21 V80mn (item 6, saida do GS nativo, parte 6): PACOTE DE TEXTURAS HD NO RENDERIZADOR.
// Antes o GS nativo lia o manifesto do preset (PX21_TEXTURAS_PRESET/manifesto.tsv, gerado pelo pacote_texturas.py), guardava as
// entradas e as texturas HD carregadas e escolhia qual PNG vale para uma textura (V76; V80fn: csa). Agora o pacote e daqui
// (renderizador): quem desenha (textura do EE dos modelos, 2D direto, e o GS como reserva) pede pela chave da textura (FNV-1a de
// 64 bits dos bytes enviados), a da paleta e o csa. Mesmas regras de antes:
//  - entrada com CSA diferente do pedido nunca serve (outra cor); com o mesmo CSA ganha da entrada sem CSA;
//  - paleta igual a pedida vale mais que 'qualquer' ('-' ou 'vram'), que vale mais que outra paleta;
//  - alfa do PNG (0..255) volta para o do GS (0x80 = opaco), como no importar_png.py.
// Portavel: so C++17 + px21gfx::Gravador. O PNG e lido por px21LoadPngRgbaV76 (px21_png_v76.cpp).

bool px21LoadPngRgbaV76(const std::string &path, std::vector<uint32_t> &rgba, uint32_t &width, uint32_t &height); // px21_png_v76.cpp

namespace px21hd {

struct Entrada { std::string png; uint64_t paleta = 0; uint32_t ow = 0, oh = 0; int csa = -1; px21pak::Registro reg{}; bool pasta = false; /* V80wq: de hud/ ou gamepad/ (png = caminho inteiro) */ int pak = -1; bool padrao = false; /* V80wu: qual .pak; padrao = hud.pak/gamepad.pak */ }; // paleta: 0 nenhuma, 1 qualquer; csa -1 = qualquer
struct Textura { px21gfx::TextureId id = 0; uint32_t ow = 0, oh = 0, nw = 0, nh = 0; bool falhou = false; bool subindo = false; /* V80zi: em fatias, ainda nao pode ser desenhada */
                 bool pedida = false; uint64_t bytes = 0; int64_t uso = 0; }; // V80ws: pedida = na fila de leitura; uso = ms do ultimo desenho

// regra de escolha (sem efeito): melhor entrada entre as da mesma chave de textura; nullptr = nenhuma serve
template <class It> inline const Entrada *escolher(It ini, It fim, uint64_t chavePaleta, int csa) {
    const Entrada *melhor = nullptr;
    auto pontos = [&](const Entrada &e) { return 2 * ((chavePaleta && e.paleta == chavePaleta ? 4 : (e.paleta <= 1u ? 2 : 0)) + (csa >= 0 && e.csa == csa ? 1 : 0) + (e.pasta ? 8 : 0)) + (e.padrao ? 0 : 1); }; // V80wu: empate = o pacote escolhido ganha do padrao
    for (It it = ini; it != fim; ++it) {
        const Entrada &e = it->second;
        if (e.csa >= 0 && csa >= 0 && e.csa != csa) continue;
        if (e.pasta && e.paleta > 1u && e.paleta != chavePaleta) continue; // V80wq: a imagem do jogador so vale para as cores dela
        if (!melhor || pontos(e) > pontos(*melhor)) melhor = &e;
    }
    return melhor;
}

class Pacote {
public:
    // le o manifesto do preset (uma vez, no inicio do GS/renderizador). Sem PX21_TEXTURAS_PRESET: pacote vazio (jogo original).
    void carregar() {
        std::lock_guard<std::mutex> lk(mx_);
        const char *dir = PX21_CHAVE("PX21_TEXTURAS_PRESET");
        if (!dir || !*dir || carregado_) return;
        carregado_ = true;
        dir_ = dir;
        { // V80wi: texturas.pak (um arquivo so) vale mais que manifesto + PNGs soltos
            const std::filesystem::path pk = std::filesystem::path(dir_) / "texturas.pak"; std::error_code ec;
            if (std::filesystem::is_regular_file(pk, ec)) {
                if (abrirPak(pk, false)) return;
            }
        }
        std::ifstream in(dir_ + "/manifesto.tsv");
        std::string linha;
        std::getline(in, linha); // cabecalho
        while (std::getline(in, linha)) {
            std::istringstream f(linha);
            std::string chave, pal, png, ow, oh;
            if (!std::getline(f, chave, '\t') || !std::getline(f, pal, '\t') || !std::getline(f, png, '\t') ||
                !std::getline(f, ow, '\t') || !std::getline(f, oh, '\t'))
                continue;
            Entrada e;
            e.png = png;
            e.paleta = pal == "-" ? 0u : pal == "vram" ? 1u : std::strtoull(pal.c_str(), nullptr, 16);
            e.ow = uint32_t(std::strtoul(ow.c_str(), nullptr, 10));
            e.oh = uint32_t(std::strtoul(oh.c_str(), nullptr, 10));
            { // V80fn: 8a coluna opcional 'csa'; '-' = qualquer
                std::string nw, nh, cs;
                if (std::getline(f, nw, '\t') && std::getline(f, nh, '\t') && std::getline(f, cs, '\t') && !cs.empty() && cs != "-")
                    e.csa = int(std::strtol(cs.c_str(), nullptr, 10));
            }
            if (e.ow && e.oh) entradas_.emplace(std::strtoull(chave.c_str(), nullptr, 16), e);
        }
    }
    // PX21 V80wq: IMAGENS DO JOGADOR em hud/ (HUD, mapa, menu) e gamepad/ (botoes): qualquer .png nas subpastas, menos em "originais"
    // (a copia das imagens do jogo, so para servir de base). O nome termina com a identificacao da imagem:
    //   <nome livre>_<largura>x<altura>_<textura 16 hex>_<paleta 16 hex ou 0>_c<csa>.png   (largura e altura da ORIGINAL; a nova pode ter qualquer tamanho)
    // Vale mais que o pacote de textures/. Imagem nova entra ao abrir o jogo.
    void carregarPastas() {
        std::lock_guard<std::mutex> lk(mx_);
        if (pastas_) return;
        pastas_ = true;
        // V80wu (decisao do usuario, 18/12): menu, HUD, mapa, fontes e botoes usam SEMPRE a versao melhorada (hud/hud.pak e gamepad/gamepad.pak);
        // so as texturas do jogo tem a escolha Original/4k. Ordem: PNG do jogador > pacote escolhido > estes > original do jogo.
        for (const auto &x : {std::pair<const char *, const char *>{"PX21_HUD_PASTA", "hud.pak"}, {"PX21_GAMEPAD_PASTA", "gamepad.pak"}}) {
            const char *d = std::getenv(x.first); std::error_code ec; if (!d || !*d) continue;
            const std::filesystem::path pk = std::filesystem::path(d) / x.second; if (std::filesystem::is_regular_file(pk, ec)) abrirPak(pk, true);
        }
        // PX21 V80xn: FUNDOS LARGOS (hud/fundos.pak): uma imagem em ate 32:9 no lugar do fundo 4:3 de uma tela; chave = a da imagem do jogo
        if (const char *d = PX21_CHAVE("PX21_HUD_PASTA"); d && *d) { const std::filesystem::path pk = std::filesystem::path(d) / "fundos.pak"; std::error_code ec; if (std::filesystem::is_regular_file(pk, ec)) abrirPak(pk, true, &fundos_); }
        // PX21 V80xa: pacotes por marca de controle (gamepad/<marca>.pak). Os botoes grandes usam a chave da imagem do jogo; os icones do
        // texto, a chave do nome (px21icones::chave). So o da marca em uso e lido do disco (a leitura e por imagem, no 1o desenho).
        if (const char *d = PX21_CHAVE("PX21_GAMEPAD_PASTA"); d && *d) for (size_t k = 0; k < marcas_.size(); ++k) {
            const std::filesystem::path pk = std::filesystem::path(d) / (std::string(px21janela::nomeMarca(px21janela::Marca(k))) + ".pak"); std::error_code ec;
            if (std::filesystem::is_regular_file(pk, ec)) abrirPak(pk, true, &marcas_[k]);
        }
        namespace fs = std::filesystem; size_t n = 0, ruins = 0;
        for (const char *var : {"PX21_HUD_PASTA", "PX21_GAMEPAD_PASTA"}) {
            const char *d = std::getenv(var); std::error_code ec; if (!d || !*d || !fs::is_directory(d, ec)) continue;
            for (fs::recursive_directory_iterator it(d, fs::directory_options::skip_permission_denied, ec), fim; !ec && it != fim; it.increment(ec)) {
                std::string nome = it->path().filename().string(); for (char &c : nome) if (c >= 'A' && c <= 'Z') c = char(c + 32);
                std::error_code e2; if (it->is_directory(e2)) { if (nome == "originais") it.disable_recursion_pending(); continue; }
                auto *destino = &entradas_; // V80xa: gamepad/<marca>/*.png (do jogador) vale so com aquele controle
                if (var[5] == 'G') { std::string pai = it->path().parent_path().filename().string(); for (char &c : pai) if (c >= 'A' && c <= 'Z') c = char(c + 32);
                    for (size_t k = 0; k < marcas_.size(); ++k) if (pai == px21janela::nomeMarca(px21janela::Marca(k))) destino = &marcas_[k]; }
                if (nome.size() < 5u || nome.compare(nome.size() - 4u, 4u, ".png") != 0) continue;
                if (const px21icones::Icone *ic = destino == &entradas_ ? nullptr : px21icones::porNome(nome.substr(0, nome.size() - 4u))) { // V80xa: icone do texto, ex.: gamepad/xbox/l1.png
                    Entrada e; e.png = it->path().string(); e.pasta = true; e.ow = uint32_t(ic->caixa[0][2]); e.oh = uint32_t(ic->caixa[0][3]); destino->emplace(px21icones::chave(ic->nome), e); ++n; continue; }
                Entrada e; uint64_t tex = 0; if (!lerNome(nome.substr(0, nome.size() - 4u), tex, e)) { if (ruins++ < 10u) std::fprintf(stderr, "[PX21-HUD-V80wq] nome sem identificacao, ignorado: %s\n", it->path().string().c_str()); continue; }
                e.png = it->path().string(); e.pasta = true; destino->emplace(tex, e); ++n;
            }
        }
        for (const auto &m : marcas_) temMarcas_ = temMarcas_ || !m.empty(); // V80xa
    }
    static bool lerNome(const std::string &s, uint64_t &tex, Entrada &e) {
        std::string p[4]; size_t fim = s.size(); // de tras para frente: csa, paleta, textura, tamanho
        for (int i = 0; i < 4; ++i) { const size_t u = s.rfind('_', fim ? fim - 1u : 0u); const size_t ini = u == std::string::npos ? 0u : u + 1u; p[i] = s.substr(ini, fim - ini); if (u == std::string::npos) { if (i < 3) return false; break; } fim = u; }
        auto hex = [](const std::string &h, uint64_t &v) { if (h.empty() || h.size() > 16u || h.find_first_not_of("0123456789abcdef") != std::string::npos) return false; v = std::strtoull(h.c_str(), nullptr, 16); return true; };
        if (p[0].size() < 2u || p[0][0] != 'c' || p[0].find_first_not_of("0123456789", 1) != std::string::npos || p[0].size() > 3u) return false;
        if (p[2].size() != 16u || !hex(p[2], tex) || !hex(p[1], e.paleta)) return false;
        const size_t x = p[3].find('x'); if (x == std::string::npos || x == 0u || x + 1u >= p[3].size() || p[3].size() > 9u || p[3].find_first_not_of("0123456789x") != std::string::npos) return false;
        e.csa = e.paleta ? std::atoi(p[0].c_str() + 1) : -1; e.ow = uint32_t(std::atoi(p[3].c_str())); e.oh = uint32_t(std::atoi(p[3].c_str() + x + 1u));
        return e.ow && e.oh && e.ow <= 1024u && e.oh <= 1024u;
    }
    bool vazio() {
        std::lock_guard<std::mutex> lk(mx_);
        return entradas_.empty();
    }
    // textura HD para a chave (carrega o PNG na primeira vez). nullptr = sem HD (usa a original)
    const Textura *achar(px21gfx::Gravador &dev, uint64_t chaveTextura, uint64_t chavePaleta, int csa) {
        std::lock_guard<std::mutex> lk(mx_);
        if (temMarcas_) for (const auto *m : emUso(chaveTextura == px21icones::kDesenhoControle, chaveTextura != px21icones::kDesenhoControle && px21dono::sequenciaDo2())) { // V80zzy: a sequencia do chefe e de quem ativou
            if (!m) break; // V80xa: botao grande ou desenho do controle da marca em uso
            auto r = m->equal_range(chaveTextura); if (const Entrada *e = escolher(r.first, r.second, chavePaleta, csa)) if (const Textura *t = carregada(dev, *e, chaveTextura)) return t; }
        auto r = entradas_.equal_range(chaveTextura);
        const Entrada *e = escolher(r.first, r.second, chavePaleta, csa);
        return e ? carregada(dev, *e, chaveTextura) : nullptr;
    }
    // PX21 V80xn: fundo largo desta imagem do jogo; nullptr = nao tem (ou ainda esta sendo lido). O 1o pedido, de qualquer tela, ja manda ler todos
    const Textura *acharFundo(px21gfx::Gravador &dev, uint64_t chave) {
        std::lock_guard<std::mutex> lk(mx_);
        if (fundos_.empty()) return nullptr;
        if (!fundosPedidos_) { fundosPedidos_ = true; for (const auto &f : fundos_) { carregada(dev, f.second, f.first); const Textura &t = texturas_[f.second.png]; if (!t.id && !t.falhou && !t.subindo) antecipadas_.emplace(f.second.png, f.second); } } // V80zw: e sobem assim que lidas (antecipar)
        auto it = fundos_.find(chave); return it == fundos_.end() ? nullptr : carregada(dev, it->second, chave);
    }
    // PX21 V80xa: icone do texto (px21icones::chave) da marca em uso; nullptr = fica a letra do jogo
    const Textura *acharIcone(px21gfx::Gravador &dev, uint64_t chave, bool controle2 = false) { // V80zzc: o do controle 2 (aviso de desconectado)
        std::lock_guard<std::mutex> lk(mx_);
        if (temMarcas_) for (const auto *m : emUso(false, controle2)) { if (!m) break; auto it = m->find(chave); if (it != m->end()) if (const Textura *t = carregada(dev, it->second, chave)) return t; }
        return nullptr;
    }
    // V80xa: a marca cujo desenho do controle esta valendo (Generico = o do jogo): os textos da tela Controller seguem as linhas dele
    px21janela::Marca marcaDoDesenho() {
        std::lock_guard<std::mutex> lk(mx_);
        if (temMarcas_) for (const auto *m : emUso(true)) { if (!m) break; if (m->count(px21icones::kDesenhoControle)) return px21janela::Marca(m - marcas_.data()); }
        return px21janela::Marca::Generico;
    }
private:
    struct Pronta; // V80yy: usada na subir() (definida mais abaixo, tambem privada)
    using Entradas = std::unordered_multimap<uint64_t, Entrada>;
    // marcas a procurar, em ordem: teclado (se foi o ultimo usado e tem imagens), o controle, e o parecido com ele
    std::array<const Entradas *, 4> emUso(bool desenho = false, bool controle2 = false) const { // V80xu: desenho = a imagem do controle inteiro, que na tela do controle 2 e a da marca dele
        using px21janela::Marca; std::array<const Entradas *, 4> r{}; size_t n = 0; const auto por = [&](Marca m) { const Entradas &e = marcas_[size_t(m)]; if (!e.empty()) r[n++] = &e; };
        const bool dois = controle2 || (desenho && px21janela::vendoControle2()); if (!dois && px21janela::tecladoEmUso()) por(Marca::Teclado);
        const Marca m = dois ? px21janela::marcaControle2() : px21janela::marcaControle(); if (m != Marca::Teclado) por(m);
        if (m == Marca::OitoBitDo2C) por(Marca::OitoBitDo); // V80zu: o que faltar no pacote do 2C
        if (m == Marca::Nintendo) por(Marca::EasySMX); // mesmos botoes nos mesmos lugares
        else if (m == Marca::Xbox360) por(Marca::Xbox); else if (m == Marca::Xbox) por(Marca::Xbox360);
        else if (m == Marca::PS5) por(Marca::PS4); else if (m == Marca::PS4) por(Marca::PS5);
        return r;
    }
    const Textura *carregada(px21gfx::Gravador &dev, const Entrada &ent, uint64_t chaveTextura) { // V80xa: era o resto da achar() (com mx_)
        const Entrada *e = &ent;
        // PX21 V80ws: LEITURA EM SEGUNDO PLANO. O 1o pedido so entra na fila e o jogo segue com a textura original; as threads leem,
        // descompactam (e decodificam, se a placa nao tem BC7); aqui a imagem pronta vai para a placa, com um teto de bytes por vez, e os
        // desenhos seguintes ja usam a melhorada. Antes o arquivo era lido e aberto no meio do quadro (picos de ate 39 ms na Radeon 610M).
        const int64_t agora = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        Textura &h = texturas_[e->png];
        if (h.falhou || h.subindo) return nullptr;
        if (!h.id) {
            if (h.pedida) furarFila(e->png); // V80zi: ja vai ser desenhada: passa na frente das antecipadas
            if (!h.pedida) { h.pedida = true; pedir(*e, dev.rhi().capacidades().bc7); anotar(e->png); } // V80yy: anotar = lista da cena
            std::unique_ptr<Pronta> p;
            { std::unique_lock<std::mutex> lf(fx_);
              auto it = prontas_.find(e->png); if (it == prontas_.end()) return nullptr;
              const uint64_t n = it->second->bytes();
              if (it->second->ok) { if (agora - janela_ >= 12) { janela_ = agora; naJanela_ = 0; } if (naJanela_ && naJanela_ + n > (3ull << 20)) return nullptr; } // V80xv: 3 MB por quadro (eram 6 a cada 8 ms)
              if (it->second->ok && !abrirEspaco(dev, n, agora)) return nullptr; // placa cheia de texturas em uso: fica a original
              naJanela_ += n; p = std::move(it->second); prontas_.erase(it); soltouPronta(*p); }
            if (!subir(dev, h, *e, *p, chaveTextura)) return nullptr;
        }
        h.uso = agora;
        ++usos_;
        return &h;
    }
    // V80yy: a imagem pronta vai para a placa (era o fim da carregada); false = nao abriu
    bool subir(px21gfx::Gravador &dev, Textura &h, const Entrada &ent, Pronta &pr, uint64_t chaveTextura) {
        const Entrada *e = &ent; Pronta *p = &pr;
        {
            if (!p->ok) { h.falhou = true; ++falhas_; std::fprintf(stderr, "[PX21-HD-V80mn] textura nao abriu: %s\n", e->png.c_str()); return false; }
            h.ow = e->ow; h.oh = e->oh; h.nw = p->w; h.nh = p->h; h.bytes = p->bytes(); h.pedida = false;
            if (!p->bc7.empty() && h.bytes > kFatia * 2u) { // V80zi: as laterais das CGs (7680x2160 = 21 MB) iam num quadro so: ~40 ms
                Grande g; g.id = dev.criarBc7Vazia(p->w, p->h, px21bc7::niveis(p->w, p->h), p->alfa); g.w = p->w; g.h = p->h; g.niveis = px21bc7::niveis(p->w, p->h);
                g.dados = std::make_shared<const std::vector<uint8_t>>(std::move(p->bc7)); grandes_[e->png] = std::move(g); h.subindo = true;
            } else if (!p->bc7.empty()) h.id = dev.createTextureBC7(p->w, p->h, px21bc7::niveis(p->w, p->h), std::move(p->bc7), &p->alfa);
            else { h.id = dev.createTexture(p->w, p->h, px21gfx::Format::RGBA8); dev.writeTexture(h.id, 0, 0, p->w, p->h, std::move(p->rgba), 1u); }
            naPlaca_ += h.bytes; maximo_ = std::max(maximo_, naPlaca_);
            if ((carregadas_ + 1u) % 50u == 0u) relatorio("andamento"); // V80wt
            ++carregadas_;
        }
        return h.id != 0; // V80zi: em fatias: ainda nao
    }
    // V80zi: IMAGENS GRANDES EM FATIAS: ate kFatia por quadro (o mesmo teto das outras); aparece quando a ultima fatia foi mandada
    static constexpr uint64_t kFatia = 3ull << 20;
    struct Grande { px21gfx::TextureId id = 0; uint32_t w = 0, h = 0, niveis = 0, nivel = 0, linha = 0; size_t pos = 0; std::shared_ptr<const std::vector<uint8_t>> dados; };
    std::unordered_map<std::string, Grande> grandes_;
    void avancarGrandes(px21gfx::Gravador &dev, int64_t agora) {
        if (grandes_.empty()) return;
        if (agora - janela_ >= 12) { janela_ = agora; naJanela_ = 0; }
        for (auto it = grandes_.begin(); it != grandes_.end();) {
            Grande &g = it->second;
            while (g.nivel < g.niveis && naJanela_ < kFatia) {
                const uint32_t w = std::max(1u, g.w >> g.nivel), h = std::max(1u, g.h >> g.nivel), nl = (h + 3u) / 4u; const size_t passo = size_t((w + 3u) / 4u) * 16u;
                const uint32_t n = uint32_t(std::min<uint64_t>(nl - g.linha, std::max<uint64_t>(1u, (kFatia - naJanela_) / passo))); const size_t b = passo * n;
                if (g.pos + b > g.dados->size()) { g.nivel = g.niveis; break; }
                dev.enviarFaixaBc7(g.id, g.nivel, g.linha, n, g.dados, g.pos, b); g.pos += b; naJanela_ += b; g.linha += n; if (g.linha >= nl) { g.linha = 0; ++g.nivel; }
            }
            if (g.nivel < g.niveis) break;
            Textura &t = texturas_[it->first]; t.id = g.id; t.subindo = false; t.uso = agora; it = grandes_.erase(it);
        }
    }
    void furarFila(const std::string &png) {
        std::lock_guard<std::mutex> lf(fx_); if (fila_.empty() || !naFilaAntes_.erase(png)) return;
        for (auto it = fila_.begin(); it != fila_.end(); ++it) if (it->e.png == png) { Pedido q = std::move(*it); fila_.erase(it); q.antes = false; fila_.push_front(std::move(q)); acorda_.notify_one(); return; }
    }
    // (com fx_; antes de mover os dados) so as antecipadas contam: as outras podem ficar prontas sem ninguem mais pedir e prenderiam a fila
    template <class P> void soltouPronta(const P &p) { if (!p.conta) return; prontosBytes_ -= std::min(prontosBytes_, p.bytes()); acorda_.notify_all(); }
public:
    // ---- PX21 V80yy: CARGA ANTECIPADA POR CENA (px21_hd_cenas.h). Uma vez por quadro, na thread do renderizador:
    //  1. chave nova (o jogo comecou a carregar uma cena): grava a lista da cena anterior e le a desta (cache/hd_cenas/<pacote>_<chave>.txt);
    //     cada textura da lista que nao esta na placa entra na fila de leitura (as mesmas threads de sempre);
    //  2. as antecipadas que ja estao prontas sobem para a placa, com o mesmo teto de bytes por quadro (3 MB); na carga os quadros sao leves.
    // A textura e a mesma de sempre, so chega antes do 1o desenho. Primeira visita (sem lista): como antes, e a lista e aprendida.
    void antecipar(px21gfx::Gravador &dev) {
        std::lock_guard<std::mutex> lk(mx_);
        const int64_t agora = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        avancarGrandes(dev, agora); // V80zi
        // PX21 V80zw (usuario 24/12/2026: no mapa "a parte azul parece que carrega com delay"): os lados do mapa eram lidos ja no menu, mas so iam para a
        // placa quando o mapa aparecia, na fila das imagens dele. Agora vao antes (antecipadas_, em acharFundo) e nao sao descartados (placas com folga).
        if (fundosPedidos_ && limite() >= (512ull << 20)) for (const auto &f : fundos_) if (auto t = texturas_.find(f.second.png); t != texturas_.end() && t->second.id) t->second.uso = agora;
        if (dir_.empty() && entradas_.empty()) return;
        pedirPacotes(dev); // V80zi
        pedirMarcas(dev, agora); // V80zy
        const uint32_t c = px21hdcena::chave().load(std::memory_order_relaxed);
        if (c != cena_) { gravarCena(); cena_ = c; lerCena(dev); }
        else if (agora - gravou_ > 10000) gravarCena();
        if (antecipadas_.empty()) return;
        std::lock_guard<std::mutex> lf(fx_);
        for (auto it = antecipadas_.begin(); it != antecipadas_.end();) {
            auto pr = prontas_.find(it->first); if (pr == prontas_.end()) { ++it; continue; }
            Textura &h = texturas_[it->first];
            if (h.id || h.falhou || h.subindo) { it = antecipadas_.erase(it); continue; }
            const uint64_t n = pr->second->bytes();
            if (pr->second->ok) { if (agora - janela_ >= 12) { janela_ = agora; naJanela_ = 0; } if (naJanela_ && naJanela_ + n > (3ull << 20)) break;
                if (naPlaca_ + n > limite() / 2u) { h.pedida = false; soltouPronta(*pr->second); prontas_.erase(pr); it = antecipadas_.erase(it); continue; } } // V80zi: antecipar so ate metade do limite; o resto vem quando for desenhado
            naJanela_ += n; std::unique_ptr<Pronta> p = std::move(pr->second); prontas_.erase(pr); soltouPronta(*p);
            if (subir(dev, h, it->second, *p, 0)) { h.uso = agora;  }
            it = antecipadas_.erase(it);
        }
    }
private:
    // V80zi: o jogo comecou a ler um pacote (px21_wad_folder_v71.h): as texturas HD dele (px21_hd_fases.h) entram na fila ja na 1a visita
    void pedirPacotes(px21gfx::Gravador &dev) {
        for (const std::string &nome : px21hdcena::tirarPacotes()) {
            const px21hdfases::Fase *f = nullptr; for (const auto &x : px21hdfases::kFases) if (nome == x.nome) { f = &x; break; }
            if (!f) continue; uint32_t n = 0;
            for (uint32_t i = 0; i < f->n; ++i) {
                const auto &k = px21hdfases::kTex[px21hdfases::kIndices[f->ini + i]]; auto r = entradas_.equal_range(k.textura);
                for (auto it = r.first; it != r.second; ++it) { const Entrada &e = it->second; if (e.paleta != k.paleta || e.pasta || antecipadas_.count(e.png)) continue;
                    Textura &h = texturas_[e.png]; if (h.id || h.falhou || h.pedida || h.subindo) continue;
                    h.pedida = true; pedir(e, dev.rhi().capacidades().bc7, true); antecipadas_.emplace(e.png, e); ++n; }
            }
            
        }
    }
    // PX21 V80zy (usuario 24/12/2026: a troca pelos botoes do controle "tem um delay"): cada icone so era lido quando ia ser desenhado pela 1a vez, e ate
    // ficar pronto aparecia a letra do jogo (START, X...). Agora as imagens do teclado e das marcas em uso entram na fila assim que a marca aparece
    // (ligou o jogo, trocou de controle) e sobem para a placa antes do 1o desenho. Uma vez por marca; de novo se a fila foi limpa (geracao_).
    void pedirMarcas(px21gfx::Gravador &dev, int64_t agora) {
        if (!temMarcas_) return;
        const auto uma = [&](const Entradas &m) {
            uint64_t &feita = marcasPedidas_[size_t(&m - marcas_.data())]; if (m.empty() || feita == geracao_ + 1u) return; feita = geracao_ + 1u;
            for (const auto &x : m) { const Entrada &e = x.second; if (antecipadas_.count(e.png)) continue;
                Textura &h = texturas_[e.png]; if (h.id || h.falhou || h.pedida || h.subindo) continue;
                h.pedida = true; pedir(e, dev.rhi().capacidades().bc7, true); antecipadas_.emplace(e.png, e); }
        };
        for (const bool desenho : {false, true}) for (const auto *m : emUso(desenho)) if (m) uma(*m);
        if (px21janela::temControle2()) for (const auto *m : emUso(false, true)) if (m) uma(*m); // V80zzc: prontos se ele cair
        uma(marcas_[size_t(px21janela::Marca::Teclado)]);
        // em uso = nao descartar (placas com folga): a volta para o controle tambem fica pronta
        if (limite() >= (512ull << 20) && agora - marcasUso_ > 1000) { marcasUso_ = agora;
            for (size_t k = 0; k < marcas_.size(); ++k) if (marcasPedidas_[k]) for (const auto &x : marcas_[k]) if (auto t = texturas_.find(x.second.png); t != texturas_.end() && t->second.id) t->second.uso = agora; }
    }
    std::string arquivoCena(uint32_t c) const {
        char nome[96]; std::snprintf(nome, sizeof nome, "hd_cenas/%s_%08x.txt", std::filesystem::path(dir_).filename().string().c_str(), c);
        return px21pastas::noCache(nome);
    }
    void anotar(const std::string &png) { if (cena_ && naLista_.insert(png).second) novos_.push_back(png); }
    void gravarCena() {
        gravou_ = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (!cena_ || novos_.empty()) return;
        const std::string a = arquivoCena(cena_); std::error_code ec; std::filesystem::create_directories(std::filesystem::path(a).parent_path(), ec);
        if (std::ofstream f(a, std::ios::app); f) for (const auto &s : novos_) f << s << '\n';
        novos_.clear();
    }
    void lerCena(px21gfx::Gravador &dev) {
        naLista_.clear(); novos_.clear(); if (!cena_) return;
        if (indice_.empty()) for (const auto &e : entradas_) indice_.emplace(e.second.png, &e.second);
        std::ifstream f(arquivoCena(cena_)); std::string s; uint32_t pedidas = 0, lidas = 0;
        while (std::getline(f, s)) {
            if (s.empty() || !naLista_.insert(s).second) continue; ++lidas;
            auto it = indice_.find(s); if (it == indice_.end()) continue;
            Textura &h = texturas_[s]; if (h.id || h.falhou || h.pedida) continue;
            h.pedida = true; pedir(*it->second, dev.rhi().capacidades().bc7, true); antecipadas_.emplace(s, *it->second); ++pedidas;
        }
        
    }
    uint32_t cena_ = 0; int64_t gravou_ = 0; 
    std::set<std::string> naLista_; std::vector<std::string> novos_;
    std::unordered_map<std::string, Entrada> antecipadas_; std::unordered_map<std::string, const Entrada *> indice_;
public:
public:
    // PX21 V80xb: opcao "Textures" na hora: sai o pacote de antes (entradas e imagens da placa) e entra o novo; hud, gamepad e marcas ficam
    void trocarPacote(px21gfx::Gravador &dev, const std::string &nome) {
        std::lock_guard<std::mutex> lk(mx_);
        if (dir_.empty() || nome.empty()) return;
        const std::filesystem::path novo = std::filesystem::path(dir_).parent_path() / nome; if (novo == std::filesystem::path(dir_)) return;
        gravarCena(); indice_.clear(); antecipadas_.clear(); naLista_.clear(); cena_ = 0; // V80yy
        for (auto it = entradas_.begin(); it != entradas_.end();) if (!it->second.padrao && !it->second.pasta) it = entradas_.erase(it); else ++it;
        { std::lock_guard<std::mutex> lf(fx_); ++geracao_; fila_.clear(); prontas_.clear(); naFilaAntes_.clear(); prontosBytes_ = 0; /* V80zi */ }
        for (auto it = texturas_.begin(); it != texturas_.end();) {
            bool fica = it->first.empty() || it->first[0] != '@';
            if (!fica) { const size_t n = size_t(std::atoi(it->first.c_str() + 1)); fica = n < doPacote_.size() && !doPacote_[n]; }
            if (fica) { it->second.pedida = false; ++it; continue; }
            if (auto g = grandes_.find(it->first); g != grandes_.end()) { dev.destroyTexture(g->second.id); naPlaca_ -= std::min(naPlaca_, it->second.bytes); grandes_.erase(g); } // V80zi
            if (it->second.id) { dev.destroyTexture(it->second.id); naPlaca_ -= std::min(naPlaca_, it->second.bytes); }
            it = texturas_.erase(it);
        }
        dir_ = novo.string(); abrirPak(novo / "texturas.pak", false);
    }
    void apagarTudo(px21gfx::Gravador &dev) { // texturas carregadas (o manifesto fica)
        std::lock_guard<std::mutex> lk(mx_);
        for (auto &t : texturas_) if (t.second.id) dev.destroyTexture(t.second.id);
        for (auto &g : grandes_) dev.destroyTexture(g.second.id); grandes_.clear(); // V80zi
        texturas_.clear(); naPlaca_ = 0; gravarCena(); antecipadas_.clear(); // V80yy
        std::lock_guard<std::mutex> lf(fx_); ++geracao_; fila_.clear(); prontas_.clear(); naFilaAntes_.clear(); prontosBytes_ = 0; /* V80zi */ // V80ws: o que estava sendo lido nao vale mais
    }
    ~Pacote() { // V80ws
        { std::lock_guard<std::mutex> lf(fx_); sair_ = true; } acorda_.notify_all(); for (auto &x : threads_) if (x.joinable()) x.join();
        if (carregadas_) relatorio("fim");
    }
    void relatorio(const char *quando) { // V80wt: tambem a cada 50 carregadas e nos descartes (ao fechar a janela o destrutor nao roda)
    }
    uint64_t usos() const { return usos_; }
    uint64_t carregadas() const { return carregadas_; }
    uint64_t falhas() const { return falhas_; }
private:
    bool abrirPak(const std::filesystem::path &pk, bool padrao, Entradas *destino = nullptr) { // V80xa: destino = pacote de uma marca // V80wu (chamar com mx_)
        auto a = std::make_unique<px21pak::Arquivo>(); std::vector<px21pak::Registro> r; std::string erro;
        if (paks_.empty()) paks_.reserve(256); if (paks_.size() == paks_.capacity()) return false; // V80xb: abre tambem no meio do jogo; a lista nao pode mudar de lugar (as threads leem dela)
        if (!a->abrir(pk, r, erro)) { std::fprintf(stderr, "[PX21-PAK-V80wi] pacote ignorado (%s): %s\n", erro.c_str(), pk.string().c_str()); return false; }
        const int n = int(paks_.size());
        for (const auto &x : r) { Entrada e; e.png = "@" + std::to_string(n) + ":" + std::to_string(x.posicao); e.paleta = x.paleta; e.ow = x.ow; e.oh = x.oh; e.csa = x.csa; e.reg = x; e.pak = n; e.padrao = padrao; (destino ? *destino : entradas_).emplace(x.textura, e); }
        doPacote_.push_back(!padrao && !destino); // V80xb
        paks_.push_back(std::move(a)); return true;
    }
    // ---- V80ws: leitura em segundo plano
    struct Pronta { bool ok = false; uint32_t w = 0, h = 0; std::vector<uint8_t> bc7; std::vector<uint32_t> rgba; px21gfx::Gravador::FaixaBc7 alfa; bool conta = false; uint64_t bytes() const { return bc7.size() + rgba.size() * 4u; } };
    struct Pedido { Entrada e; std::string arquivo; bool temBc7 = false; uint64_t geracao = 0; bool antes = false; };
    void pedir(const Entrada &e, bool temBc7, bool antes = false) {
        { std::lock_guard<std::mutex> lf(fx_); Pedido q{e, e.pasta || e.pak >= 0 ? e.png : dir_ + "/" + e.png, temBc7, geracao_, antes}; // V80zi: a que vai ser desenhada agora passa na frente
          if (antes) { naFilaAntes_.insert(e.png); fila_.push_back(std::move(q)); } else fila_.push_front(std::move(q));
          if (threads_.empty()) for (int i = 0; i < 2; ++i) threads_.emplace_back([this] { trabalhar(); }); }
        acorda_.notify_one();
    }
    void trabalhar() {
        for (;;) {
            Pedido q; { std::unique_lock<std::mutex> lf(fx_); acorda_.wait(lf, [&] { return sair_ || (!fila_.empty() && (!fila_.front().antes || prontosBytes_ < (48ull << 20))); }); if (sair_) return; q = std::move(fila_.front()); fila_.pop_front(); naFilaAntes_.erase(q.e.png); } // V80zi: no maximo ~48 MB prontos esperando a vez
            auto p = std::make_unique<Pronta>();
            try { p->ok = ler(q, *p); if (p->ok && !p->bc7.empty()) p->alfa = px21gfx::Gravador::medirAlfaBc7(p->bc7); } catch (const std::exception &) { p->ok = false; } // (sem memoria: fica a original)
            { std::lock_guard<std::mutex> lf(fx_); if (q.geracao == geracao_) { if (q.antes) { p->conta = true; prontosBytes_ += p->bytes(); } prontas_[q.e.png] = std::move(p); } }
            pronto_.notify_all();
        }
    }
    bool ler(const Pedido &q, Pronta &p) { // fora da thread do jogo
        const px21pak::Registro &r = q.e.reg;
        if (q.e.pak >= 0) {
            px21pak::Arquivo &pak = *paks_[size_t(q.e.pak)]; // (a lista so cresce ao abrir o jogo, antes do 1o pedido)
            p.w = r.nw; p.h = r.nh; std::vector<uint8_t> b;
            if (r.formato == 1u) {
                if (!pak.lerBytes(r, px21bc7::bytesCadeia(r.nw, r.nh), b)) return false;
                if (q.temBc7) { p.bc7 = std::move(b); return true; }
                return px21bc7::decodificar(b.data(), b.size(), r.nw, r.nh, p.rgba);
            }
            if (!pak.lerBytes(r, size_t(r.nw) * r.nh * 4u, b)) return false;
            p.rgba.resize(size_t(r.nw) * r.nh); std::memcpy(p.rgba.data(), b.data(), b.size()); return true; // (no .pak o alfa ja vem pronto)
        }
        if (!px21LoadPngRgbaV76(q.arquivo, p.rgba, p.w, p.h)) return false;
        for (uint32_t &c : p.rgba) { const uint32_t a = c >> 24; c = (c & 0x00FFFFFFu) | ((a >= 255u ? 0x80u : (a + 1u) / 2u) << 24); }
        return true;
    }
    // limite da placa (px21memoria::texturasPlaca): descarta as que ninguem desenha ha mais de 2 s, das mais antigas, ate 3/4 do limite
    static uint64_t limite() { // V80wu: PX21_HD_LIMITE_MB = so para testar o descarte
        return px21memoria::texturasPacote(); // V80xk4
    }
    bool abrirEspaco(px21gfx::Gravador &dev, uint64_t n, int64_t agora) {
        const uint64_t lim = limite(); if (naPlaca_ + n <= lim) return true;
        if (agora - aparou_ < 250) return false; aparou_ = agora; // (varrer a tabela no maximo 4 vezes por segundo)
        std::vector<std::pair<int64_t, Textura *>> v; for (auto &t : texturas_) if (t.second.id && agora - t.second.uso > 2000) v.push_back({t.second.uso, &t.second});
        std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.first < b.first; });
        for (auto &x : v) { if (naPlaca_ + n <= lim / 4u * 3u) break; dev.destroyTexture(x.second->id); naPlaca_ -= std::min(naPlaca_, x.second->bytes); *x.second = Textura{}; ++descartadas_; }
        static uint32_t vezes = 0; if (vezes++ < 12u) relatorio("limite"); // V80wt
        return naPlaca_ + n <= lim;
    }
    std::set<std::string> naFilaAntes_; uint64_t prontosBytes_ = 0; // V80zi (com fx_)
    std::mutex fx_; std::condition_variable acorda_, pronto_; std::deque<Pedido> fila_; std::unordered_map<std::string, std::unique_ptr<Pronta>> prontas_;
    std::vector<std::thread> threads_; bool sair_ = false; uint64_t geracao_ = 0, naPlaca_ = 0, maximo_ = 0, naJanela_ = 0, descartadas_ = 0; int64_t janela_ = 0, aparou_ = 0;
    std::mutex mx_;
    bool carregado_ = false, pastas_ = false;
    std::string dir_;
    std::vector<bool> doPacote_; // V80xb: este pak e o da opcao "Textures"?
    std::vector<std::unique_ptr<px21pak::Arquivo>> paks_; // V80wi; V80wu: varios
    std::unordered_multimap<uint64_t, Entrada> entradas_;
    std::array<Entradas, size_t(px21janela::Marca::Quantas)> marcas_; bool temMarcas_ = false; // V80xa
    std::array<uint64_t, size_t(px21janela::Marca::Quantas)> marcasPedidas_{}; int64_t marcasUso_ = 0; // V80zy
    Entradas fundos_; bool fundosPedidos_ = false; // V80xn
    std::unordered_map<std::string, Textura> texturas_;
    uint64_t usos_ = 0, carregadas_ = 0, falhas_ = 0;
};
inline Pacote &pacote() { static Pacote p; return p; }

} // namespace px21hd
inline px21janela::Marca px21icones::marcaDoDesenho() { return px21hd::pacote().marcaDoDesenho(); } // V80xa
