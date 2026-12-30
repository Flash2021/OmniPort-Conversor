// PX21 V80ex (etapa 5b, caminho direto): texturas GUARDADAS NA PLACA pela chave do conteudo.
// Chave = FNV-1a dos bytes do envio da textura (+ FNV da paleta) + formato: a mesma do indice.tsv e do
// paletas_registro.tsv (px21_hash_rapido.h faz a conta sem refazer quando o envio se repete). A imagem e
// decodificada (px21_textura_direta.h) e enviada UMA vez; depois, o mesmo conteudo devolve o mesmo id, sem
// tocar na VRAM imitada nem decodificar de novo. Ex.: as 90..190 miniaturas do menu de selecao, que hoje vao
// e voltam pela VRAM imitada a cada quadro, viram 0 envios depois do primeiro quadro.
// Limite de memoria: ao passar de 'limite' texturas, descarta as nao usadas ha mais tempo (nunca as do quadro
// atual: um desenho ja pedido pode estar usando). Os ids seguem a ordem da fila do dispositivo.
// Ainda NAO ligado ao jogo (V80ex): sera usado pelo 2D nativo (px21_desenho_2d.h) quando o formato for conferido.
#pragma once
#include <algorithm>
#include <cstdint>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "runtime/gfx/px21_gfx.h"
#include "runtime/reescrita/px21_textura_direta.h"
#include "runtime/reescrita/px21_memoria.h" // PX21 V80we
#include "runtime/reescrita/px21_tempo_pc.h"
#include <cstdio>

namespace px21texchave {

struct Chave {
    uint64_t textura = 0, paleta = 0; // FNV-1a dos envios (paleta 0 = sem paleta)
    uint32_t psm = 0, cpsm = 0, csm = 0, csa = 0, texa = 0, largura = 0, altura = 0, cou = 0; // sem preenchimento
    uint32_t cov = 0, pad = 0;
    bool operator==(const Chave &o) const { return std::memcmp(this, &o, sizeof(Chave)) == 0; }
};
static_assert(sizeof(Chave) == 56, "Chave sem bytes de preenchimento");
struct HashChave {
    size_t operator()(const Chave &k) const {
        return size_t(k.textura ^ (k.paleta * 0x9E3779B97F4A7C15ull) ^ (uint64_t(k.psm) << 56) ^ (uint64_t(k.largura) << 20) ^ k.altura);
    }
};

// Chave completa para um formato: TEXA so entra quando muda a cor (24/16 bits, paleta que nao e CT32).
inline Chave montarChave(uint64_t fnvTextura, uint64_t fnvPaleta, const px21texdireta::Formato &f, uint32_t largura, uint32_t altura) {
    using namespace px21texdireta;
    Chave k;
    k.textura = fnvTextura;
    k.psm = f.psm;
    k.largura = largura;
    k.altura = altura;
    const bool paleta = f.psm == kT8 || f.psm == kT4;
    if (paleta) { k.paleta = fnvPaleta; k.cpsm = f.cpsm; k.csm = f.csm; k.csa = f.csa; if (f.csm) { k.cou = f.cou; k.cov = f.cov; } }
    const bool usaTexa = f.psm == kCT24 || f.psm == kCT16 || f.psm == kCT16S || (paleta && f.cpsm != kCT32);
    if (usaTexa) k.texa = uint32_t(f.ta0) | (uint32_t(f.ta1) << 8) | (uint32_t(f.aem) << 16);
    return k;
}

class Guarda {
public:
    explicit Guarda(size_t limite = 3000) : limite_(std::max<size_t>(limite, 64)) {}

    // Marca o comeco de um quadro (as texturas usadas no quadro atual nao sao descartadas).
    void novoQuadro() {
        ++quadro_;
        static int64_t prox = 60; const int64_t t = px21relogio::segundos(); // V80we: relatorio a cada 60 s
        if (t >= prox) { prox = t + 60; relatorio("estado"); }
    }

    // Id da textura na placa; decodifica e envia so na primeira vez. 0 = formato nao suportado ou bytes curtos.
    px21gfx::TextureId obter(px21gfx::Gravador &dev, const Chave &k, const px21texdireta::Formato &f,
                             const uint8_t *bytes, size_t n, const uint8_t *paleta, size_t nPaleta, uint32_t larguraPaleta) {
        auto it = mapa_.find(k);
        if (it != mapa_.end()) { it->second.uso = quadro_; ++acertos_; return it->second.id; }
        std::vector<uint32_t> rgba;
        if (!px21texdireta::decodificar(f, bytes, n, k.largura, k.altura, paleta, nPaleta, larguraPaleta, rgba)) { ++recusadas_; return 0; }
        if (cheia(k)) aparar(dev); // V80we: tambem pelos bytes
        Entrada e; e.bytes = uint64_t(k.largura) * k.altura * 4u; bytes_ += e.bytes;
        e.id = dev.createTexture(k.largura, k.altura, px21gfx::Format::RGBA8);
        dev.writeTexture(e.id, 0, 0, k.largura, k.altura, std::move(rgba), 1u);
        e.uso = quadro_;
        mapa_.emplace(k, e);
        ++criadas_;
        return e.id;
    }

    // V80fb: guarda uma textura ja criada na placa por quem chamou (decodificacao propria, ex.: envio CT32 lido como T8).
    void adotar(const Chave &k, px21gfx::TextureId id) {
        if (!id) return;
        if (cheia(k) && dispositivoAparar_) aparar(*dispositivoAparar_); // V80we: tambem pelos bytes
        Entrada e; e.id = id; e.uso = quadro_; e.bytes = uint64_t(k.largura) * k.altura * 4u; // (tamanho da chave: o decodificado pode arredondar)
        if (auto v = mapa_.find(k); v != mapa_.end()) bytes_ -= std::min(bytes_, v->second.bytes);
        bytes_ += e.bytes;
        mapa_[k] = e;
        ++criadas_;
    }
    // Placa usada para apagar as texturas descartadas por adotar() (definida por quem usa adotar).
    void definirPlaca(px21gfx::Gravador *d) { dispositivoAparar_ = d; }

    // So consulta (sem criar): 0 se ainda nao esta na placa.
    px21gfx::TextureId procurar(const Chave &k) {
        auto it = mapa_.find(k);
        if (it == mapa_.end()) return 0;
        it->second.uso = quadro_;
        return it->second.id;
    }

    void limpar(px21gfx::Gravador &dev) {
        for (auto &kv : mapa_) dev.destroyTexture(kv.second.id);
        mapa_.clear(); bytes_ = 0; // V80we
    }

    size_t tamanho() const { return mapa_.size(); }
    uint64_t acertos() const { return acertos_; }
    uint64_t criadas() const { return criadas_; }
    uint64_t recusadas() const { return recusadas_; }
    uint64_t descartadas() const { return descartadas_; }

private:
    struct Entrada { px21gfx::TextureId id = 0; uint64_t uso = 0; uint64_t bytes = 0; }; // bytes: V80we
    // V80we: cheia pelo numero (referencia escalada pela RAM) ou pelos bytes na placa (px21memoria::texturasPlaca)
    bool cheia(const Chave &k) const {
        return mapa_.size() >= px21memoria::entradas(limite_) || bytes_ + uint64_t(k.largura) * k.altura * 4u > px21memoria::texturasPlaca();
    }
    void relatorio(const char *quando) const {
    }

    // Descarta ~1/4 das entradas, as de uso mais antigo, nunca as do quadro atual.
    void aparar(px21gfx::Gravador &dev) {
        std::vector<std::pair<uint64_t, Chave>> antigas; // (ultimo uso, chave), sem as do quadro atual
        antigas.reserve(mapa_.size());
        for (auto &kv : mapa_) if (kv.second.uso < quadro_) antigas.emplace_back(kv.second.uso, kv.first);
        const size_t corte = std::min(antigas.size(), std::max<size_t>(mapa_.size() / 4u, 1u)); // ~1/4 abre espaco nos dois limites
        if (!corte) return; // todas em uso neste quadro: passa do limite ate o proximo
        std::nth_element(antigas.begin(), antigas.begin() + (corte - 1u), antigas.end(),
                         [](const auto &a, const auto &b) { return a.first < b.first; });
        for (size_t i = 0; i < corte; ++i) {
            auto it = mapa_.find(antigas[i].second);
            dev.destroyTexture(it->second.id);
            bytes_ -= std::min(bytes_, it->second.bytes); // V80we
            mapa_.erase(it);
            ++descartadas_;
        }
        static uint32_t vezes = 0; if (vezes++ < 8u) relatorio("descarte"); // V80we
    }

    std::unordered_map<Chave, Entrada, HashChave> mapa_;
    px21gfx::Gravador *dispositivoAparar_ = nullptr;
    size_t limite_;
    uint64_t quadro_ = 1, acertos_ = 0, criadas_ = 0, recusadas_ = 0, descartadas_ = 0, bytes_ = 0; // bytes_: V80we
};

} // namespace px21texchave
