// PX21 V80ev (etapa 5c): FNV-1a de 64 bits dos envios de textura sem refazer a conta byte a byte quando o conteudo
// se repete. O menu de selecao de fase reenvia as mesmas miniaturas a cada quadro (90 a 190 envios de 64 KiB); o
// registro V70 e o V76/V80bi calculavam o FNV byte a byte (~0,1 ms por 64 KiB, conta em serie) duas vezes por envio.
// Aqui: chave rapida de 128 bits (8 acumuladores no estilo XXH64, ~5 us por 64 KiB) + tamanho -> FNV ja calculado.
// O resultado e o MESMO FNV-1a (a chave do indice.tsv e do paletas_registro.tsv); so muda o custo.
// PX21_HASH_CACHE_V80EV=0 desliga (volta ao FNV direto).
#pragma once
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/reescrita/px21_paginas.h" // PX21 V80vw
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <algorithm>
#include <atomic>
#include <memory>
#include <mutex>
#include <vector>
#include <unordered_map>

namespace px21hash {

constexpr uint64_t kFnvBase = 14695981039346656037ull;

inline uint64_t fnvBytes(const uint8_t *p, size_t n, uint64_t h = kFnvBase) {
    for (size_t i = 0; i < n; ++i) { h ^= p[i]; h *= 1099511628211ull; }
    return h;
}

struct Chave {
    uint64_t a = 0, b = 0, n = 0;
    bool operator==(const Chave &o) const { return a == o.a && b == o.b && n == o.n; }
};
struct HashChave {
    size_t operator()(const Chave &k) const { return size_t(k.a ^ (k.b * 0x9E3779B97F4A7C15ull) ^ k.n); }
};

inline uint64_t rotl(uint64_t x, int r) { return (x << r) | (x >> (64 - r)); }
inline uint64_t mistura(uint64_t x) {
    x ^= x >> 33; x *= 0xFF51AFD7ED558CCDull; x ^= x >> 33; x *= 0xC4CEB9FE1A85EC53ull; x ^= x >> 33;
    return x;
}

// Chave de 128 bits: dois conjuntos independentes de 4 acumuladores (rodada do XXH64 com sementes diferentes).
inline Chave rapido(const uint8_t *p, size_t n) {
    constexpr uint64_t P1 = 0x9E3779B185EBCA87ull, P2 = 0xC2B2AE3D27D4EB4Full, P3 = 0x165667B19E3779F9ull, P4 = 0x85EBCA77C2B2AE63ull;
    uint64_t a0 = P1 + P2, a1 = P2, a2 = 0, a3 = 0 - P1;
    uint64_t b0 = P3, b1 = P4, b2 = P3 ^ P4, b3 = P1 ^ P3;
    size_t i = 0;
    for (; i + 32 <= n; i += 32) {
        uint64_t v[4];
        std::memcpy(&v[0], p + i, 8); std::memcpy(&v[1], p + i + 8, 8); std::memcpy(&v[2], p + i + 16, 8); std::memcpy(&v[3], p + i + 24, 8); // V80yl: sem passar pela pilha
        a0 = rotl(a0 + v[0] * P2, 31) * P1; a1 = rotl(a1 + v[1] * P2, 31) * P1;
        a2 = rotl(a2 + v[2] * P2, 31) * P1; a3 = rotl(a3 + v[3] * P2, 31) * P1;
        b0 = rotl(b0 + v[0] * P4, 27) * P3; b1 = rotl(b1 + v[1] * P4, 27) * P3;
        b2 = rotl(b2 + v[2] * P4, 27) * P3; b3 = rotl(b3 + v[3] * P4, 27) * P3;
    }
    uint64_t ra = rotl(a0, 1) + rotl(a1, 7) + rotl(a2, 12) + rotl(a3, 18);
    uint64_t rb = rotl(b0, 3) + rotl(b1, 11) + rotl(b2, 19) + rotl(b3, 29);
    for (; i < n; ++i) { // resto (< 32 bytes), byte a byte nos dois lados
        ra = rotl(ra ^ (uint64_t(p[i]) * P1), 11) * P2;
        rb = rotl(rb ^ (uint64_t(p[i]) * P3), 13) * P4;
    }
    return {mistura(ra ^ uint64_t(n)), mistura(rb + uint64_t(n) * P1), uint64_t(n)};
}


// Cache conteudo -> FNV. Uma instancia por usuario (V70 no GS frontend, V76/V80bi no GS nativo).
class CacheFnv {
public:
    uint64_t fnv(const uint8_t *p, size_t n) {
        if (n < 256u ) return fnvBytes(p, n);
        const Chave k = rapido(p, n);
        {
            std::lock_guard<std::mutex> lk(mx_);
            auto it = m_.find(k);
            if (it != m_.end()) { ++acertos_; return it->second; }
        }
        const uint64_t h = fnvBytes(p, n);
        std::lock_guard<std::mutex> lk(mx_);
        if (m_.size() >= 65536u) m_.clear(); // limite de memoria: ~3 MiB
        m_.emplace(k, h);
        ++calculados_;
        return h;
    }
    uint64_t acertos() const { return acertos_; }
    uint64_t calculados() const { return calculados_; }

private:
    std::mutex mx_;
    std::unordered_map<Chave, uint64_t, HashChave> m_;
    uint64_t acertos_ = 0, calculados_ = 0;
};

// PX21 V80oq (5f, 8k: otimizacao do caminho novo): MEMORIA POR LUGAR. O mesmo envio/textura volta quadro a quadro com o
// mesmo conteudo; antes cada vez copiava os bytes (malloc + copia) e refazia o FNV byte a byte (~4 ciclos/byte, sem paralelo).
// Agora: o lugar (chave escolhida por quem chama: endereco/destino + tamanho) guarda a ultima copia e o FNV dela; se os bytes
// atuais forem IGUAIS a copia (memcmp, comparacao exata, sem colisao possivel) devolve a mesma copia e o mesmo FNV. Muda so o
// custo: o resultado e sempre o FNV-1a dos bytes atuais. Uma instancia por thread (sem trava). Limite de memoria por bytes.
// PX21_MEMO_LUGAR=0 desliga (volta a copiar e calcular sempre).
struct Lembrado { std::shared_ptr<const std::vector<uint8_t>> bytes; uint64_t fnv = 0; uint64_t uso = 0; uint64_t envio = 0; // envio: V80tm
                  uint64_t somaPag = 0; bool vigiado = false;
                  std::vector<uint32_t> gens; std::vector<uint8_t> iguais; }; // PX21 V80zc: geracao e comparacoes iguais, pagina a pagina
                  // PX21 V80vw: paginas vigiadas desde a copia (px21_paginas.h)
struct ContasMemo { std::atomic<uint64_t> iguais{0}, novos{0}; };
inline ContasMemo &contasMemo() { static ContasMemo c; return c; }
// PX21 V80tm (etapa 18): UMA COMPARACAO POR ENVIO. O HUD comparava a imagem inteira com a copia guardada a cada elemento (5,3% do
// processo no perf da luta). A DMA do PS2 so le os dados quando a lista e enviada; logo, entre um envio da VIF1 e o proximo, o
// jogo nao pode mudar uma imagem que um desenho ja usou (no console ela tambem sairia trocada). numeroDoEnvio() sobe a cada envio;
// dentro do mesmo envio, o lugar ja conferido volta sem percorrer os bytes. So vale quando a chave do lugar E o endereco de
// origem (verNoEnvio); as outras chaves seguem por ver(). PX21_MEMO_ENVIO=0 desliga; PX21_MEMO_ENVIO=2 confere (compara mesmo
// assim, usa o resultado exato e conta as diferencas).
inline std::atomic<uint64_t> &numeroDoEnvio() { static std::atomic<uint64_t> n{1}; return n; }
struct ContasEnvio { std::atomic<uint64_t> diferentes{0}; };
inline ContasEnvio &contasEnvio() { static ContasEnvio c; return c; }
inline int memoEnvio() {
    static const int v = [] { const int x = 1;
        return x; }();
    return v;
}
class MemoLugar {
public:
    const Lembrado &verNoEnvio(uint64_t lugar, const uint8_t *p, size_t n) { // PX21 V80tm
        const int modo = memoEnvio();
        if (!modo ) return ver(lugar, p, n);
        const uint64_t envio = numeroDoEnvio().load(std::memory_order_relaxed);
        auto it = m_.find(lugar);
        if (it != m_.end() && it->second.bytes && it->second.envio == envio && it->second.bytes->size() == n) {

            if (modo == 1) { it->second.uso = ++relogio_; return it->second; }
            if (n && std::memcmp(it->second.bytes->data(), p, n) != 0) {
                const uint64_t d = contasEnvio().diferentes.fetch_add(1, std::memory_order_relaxed) + 1u;
            }
        }
        const Lembrado &r = ver(lugar, p, n);
        const_cast<Lembrado &>(r).envio = envio; // r mora no m_ deste objeto
        return r;
    }
    // bytes atuais p[0..n) no lugar 'lugar' -> copia imutavel + FNV (reaproveitados se iguais aos da ultima vez)
    const Lembrado &ver(uint64_t lugar, const uint8_t *p, size_t n) {
        {
            auto it = m_.find(lugar);
            if (it != m_.end() && it->second.bytes && it->second.bytes->size() == n) {
                Lembrado &L = it->second;
                const bool naRam = px21paginas::dentro(p, n);
                // PX21 V80vw: nenhuma pagina escrita desde a copia -> igual, sem comparar os bytes
                if (naRam && L.vigiado && px21paginas::todasVigiadas(p, n) && px21paginas::soma(p, n) == L.somaPag) {
                    
                    contasMemo().iguais.fetch_add(1, std::memory_order_relaxed);
                    L.uso = ++relogio_;
                    return L;
                }
                const bool vig = naRam && px21paginas::vigiar(p, n); // vigia ANTES de comparar (escrita depois disto e avisada)
                const uint64_t s = vig ? px21paginas::soma(p, n) : 0u;
                if (n == 0 || (naRam ? igualPorPagina(L, p, n) : std::memcmp(L.bytes->data(), p, n) == 0)) { // PX21 V80zc
                    L.vigiado = vig; L.somaPag = s;
                    contasMemo().iguais.fetch_add(1, std::memory_order_relaxed);
                    L.uso = ++relogio_;
                    return L;
                }
            }
        }
        contasMemo().novos.fetch_add(1, std::memory_order_relaxed);
        // V80oq2 (correcao do pico a cada ~26 s: o limite apagava TUDO e o quadro seguinte recopiava e recalculava todas as
        // texturas em uso): ao passar do limite, descarta so as entradas usadas ha mais tempo, ate ~2/3 do limite.
        if (total_ > kLimiteBytes || m_.size() > kLimiteEntradas) descartarAntigas();
        Lembrado novo;
        novo.vigiado = px21paginas::dentro(p, n) && px21paginas::vigiar(p, n); // PX21 V80vw: vigia ANTES de copiar
        novo.somaPag = novo.vigiado ? px21paginas::soma(p, n) : 0u;
        novo.bytes = std::make_shared<const std::vector<uint8_t>>(p, p + n);
        novo.fnv = fnvBytes(p, n);
        novo.uso = ++relogio_;
        Lembrado &d = m_[lugar];
        if (d.bytes) total_ -= d.bytes->size();
        d = std::move(novo);
        total_ += n;
        return d;
    }
private:
    // PX21 V80zc: compara so as paginas escritas desde a ultima vez (as vigiadas com a mesma geracao nao mudaram). Chamar DEPOIS de
    // vigiar(): a geracao e lida antes de comparar, entao uma escrita no meio aparece na proxima vez. PX21_MEMO_PAGINAS=0 desliga.
    static bool igualPorPagina(Lembrado &L, const uint8_t *p, size_t n) {
        const uint8_t *g = L.bytes->data();
        constexpr uint32_t kSem = 0xFFFFFFFFu; // pagina sem vigia: compara sempre
        auto &E = px21paginas::e();
        const size_t ini = size_t(p - E.base);
        const uint32_t i0 = uint32_t(ini / px21paginas::kPag), i1 = uint32_t((ini + n - 1u) / px21paginas::kPag);
        if (L.gens.size() != i1 - i0 + 1u) { L.gens.assign(i1 - i0 + 1u, kSem); L.iguais.assign(i1 - i0 + 1u, 0u); }
        for (uint32_t i = i0; i <= i1; ++i) {
            const uint32_t k = i - i0;
            const uint32_t gen = E.prot[i].load(std::memory_order_acquire) ? E.gen[i].load(std::memory_order_acquire) : kSem;
            if (gen != kSem && L.gens[k] == gen) continue;
            const size_t a = i == i0 ? 0u : size_t(i) * px21paginas::kPag - ini;
            const size_t b = i == i1 ? n : size_t(i + 1u) * px21paginas::kPag - ini;
            if (std::memcmp(g + a, p + a, b - a) != 0) { L.gens.clear(); return false; }
            L.gens[k] = gen;
            if (gen != kSem) L.iguais[k] = 0u;
            else if (++L.iguais[k] >= px21paginas::kEsfria) { L.iguais[k] = 0u; px21paginas::esfriou(i); }
        }
        return true;
    }
    const uint64_t kLimiteBytes = px21memoria::bytes(96ull << 20);       // PX21 V80wc: pela RAM do computador
    const size_t kLimiteEntradas = px21memoria::entradas(16384u);
    void descartarAntigas() {
        std::vector<std::pair<uint64_t, uint64_t>> v; // (uso, lugar)
        v.reserve(m_.size());
        for (const auto &e : m_) v.emplace_back(e.second.uso, e.first);
        std::sort(v.begin(), v.end());
        for (const auto &x : v) {
            if (total_ <= kLimiteBytes * 2u / 3u && m_.size() <= kLimiteEntradas * 2u / 3u) break;
            auto it = m_.find(x.second);
            if (it == m_.end()) continue;
            if (it->second.bytes) total_ -= it->second.bytes->size();
            m_.erase(it);
        }
    }
    std::unordered_map<uint64_t, Lembrado> m_;
    uint64_t total_ = 0, relogio_ = 0;
};
inline MemoLugar &memoDaThread() { static thread_local MemoLugar m; return m; }

} // namespace px21hash
