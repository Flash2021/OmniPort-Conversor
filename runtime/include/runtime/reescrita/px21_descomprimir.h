#pragma once
// PX21 V80yx (etapa 21, defeito "quadros dobrados"): DESCOMPRESSAO DOS DADOS DO JOGO (rotina 0x1973E8) em codigo nativo.
// O medidor (PX21_AMOSTRAS) mostrou a rotina com metade das amostras dentro dos quadros dobrados: quando a luta carrega algo novo
// (efeito, transformacao), a thread do jogo descompacta byte a byte no codigo recompilado e o quadro estoura.
// Formato (o mesmo das ferramentas_wad/bigb.py): byte de controle b
//   0x00-0x3F  b+1 literais;   0x40-0x7F  o byte seguinte repetido b-0x3E vezes;
//   0x80-0xFF  v = (b<<8)|proximo: (v&15)+2 bytes copiados de tras, a distancia 1-(sext16(v)>>4) (2..2049), byte a byte (sobrepoe).
// Estado (a0): +0x04 fim do buffer, +0x3C bytes comprimidos restantes, +0x40 saida, +0x44 entrada. Ao fim, com dado restante, o
// jogo empurra o resto da entrada 64 KB para tras com o memcpy dele (0x1F927C: para frente, destino antes da origem = memmove).
// Mesmo resultado byte a byte (literais = memcpy, repeticao = memset, copia de tras = memcpy sem sobrepor / laco com sobreposicao).
// PX21_DESCOMP: 0 = rotina original, 1 = nativa (padrao), 2 = confere (a nativa numa copia, a original na RAM, compara no fim).
// Recusa (vai a original): enderecos fora da RAM normal ou entrada e saida se sobrepondo. Escritas nativas passam pelo rastreador de
// paginas (px21_paginas.h: a 1a escrita em pagina vigiada cai no tratador). Portavel (so C++17).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <unordered_map>
#include <vector>
#include "ps2_runtime.h"
#include "ps2_runtime_macros.h"

namespace px21descomp {

constexpr uint32_t kRamFim = 32u << 20;
inline int modo() { static const int m = [] { const int v = 1; return v; }(); return m; }
struct Contas { std::atomic<uint64_t> chamadas{0}, bytes{0}, recusas{0}, iguais{0}, diferentes{0}; };
inline Contas &contas() { static Contas c; return c; }
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + a, 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + a, &v, 4); }

// decodifica a janela s[0..n) em d (d tem historico valido antes: as copias de tras leem o que ja foi escrito). Devolve os bytes
// produzidos; 'usados' = bytes da entrada lidos (o ultimo pedaco pode passar de n: o jogo deixa 0x41 de folga, como o original)
inline uint32_t decodificar(const uint8_t *s0, uint32_t n, uint8_t *d0, uint32_t &usados) {
    const uint8_t *s = s0, *const fim = s0 + n; uint8_t *d = d0;
    while (s < fim) {
        const uint32_t b = s[0];
        if (b < 0x40u) { const uint32_t k = b + 1u; std::memcpy(d, s + 1, k); s += 1u + k; d += k; }
        else if (b < 0x80u) { const uint32_t k = b - 0x3Eu; std::memset(d, s[1], k); s += 2; d += k; }
        else {
            const uint32_t v = (b << 8) | s[1]; s += 2;
            const int32_t dist = (int32_t(int16_t(uint16_t(v))) >> 4) - 1; const uint32_t k = (v & 15u) + 2u;
            const uint8_t *r = d + dist;
            if (uint32_t(-dist) >= k) std::memcpy(d, r, k); else for (uint32_t i = 0; i < k; ++i) d[i] = r[i]; // sobrepoe: repete o padrao
            d += k;
        }
    }
    usados = uint32_t(s - s0); return uint32_t(d - d0);
}
inline bool naRam(uint32_t a, uint32_t tam) { return a < kRamFim && tam <= kRamFim - a && !PS2Runtime::isSpecialAddress(a); }

struct Pendente { uint32_t saida = 0, entradaFinal = 0, saidaFinal = 0, resto = 0; std::vector<uint8_t> bytes; };
inline std::unordered_map<uint32_t, Pendente> &pendentes() { static std::unordered_map<uint32_t, Pendente> p; return p; }

// entrada da rotina 0x1973E8: true = feita aqui (ctx->pc = ra); false = segue a original
inline bool tentar(uint8_t *ram, R5900Context *ctx) {
    const int m = modo(); if (m == 0) return false;
    const uint32_t st = GPR_U32(ctx, 4);
    if (!naRam(st, 0x48u)) { contas().recusas.fetch_add(1); return false; }
    const uint32_t in0 = r32(ram, st + 0x44u), fimB = r32(ram, st + 0x04u), resto = r32(ram, st + 0x3Cu), out0 = r32(ram, st + 0x40u);
    const uint32_t t4 = fimB - (in0 - 0x10000u);
    const uint32_t n = int32_t(t4) < int32_t(resto) ? t4 - 0x41u : resto;
    const uint32_t lim = in0 + n; const uint32_t janela = in0 < lim ? lim - in0 : 0u;
    const uint64_t maxSaida = uint64_t(janela) * 33u + 66u; // pior caso: repeticao (2 bytes -> 65)
    if (!naRam(in0, janela + 0x41u) || maxSaida > kRamFim || !naRam(out0, uint32_t(maxSaida)) || out0 < 2049u) { contas().recusas.fetch_add(1); return false; }
    if (uint64_t(out0) < uint64_t(in0) + janela + 0x41u && uint64_t(in0) < uint64_t(out0) + maxSaida) { contas().recusas.fetch_add(1); return false; } // sobrepoe
    uint32_t usados = 0, feitos = 0;
    if (m == 2) { // confere: a nativa numa copia (com o historico de 2049 bytes antes da saida); a original roda na RAM
        Pendente p; p.saida = out0; p.bytes.assign(ram + out0 - 2049u, ram + out0 - 2049u + 2049u); p.bytes.resize(2049u + size_t(maxSaida));
        if (janela) feitos = decodificar(ram + in0, janela, p.bytes.data() + 2049u, usados);
        p.bytes.erase(p.bytes.begin(), p.bytes.begin() + 2049); p.bytes.resize(feitos);
        p.saidaFinal = out0 + feitos; p.resto = resto - usados;
        p.entradaFinal = p.resto == 0u ? in0 + usados : fimB - (t4 - usados);
        pendentes()[st] = std::move(p);
        return false;
    }
    if (janela) feitos = decodificar(ram + in0, janela, ram + out0, usados);
    const uint32_t in = in0 + usados, out = out0 + feitos, resto2 = resto - usados, s0 = t4 - usados;
    w32(ram, st + 0x40u, out); w32(ram, st + 0x3Cu, resto2);
    uint32_t novaEntrada = in;
    if (resto2 != 0u) {
        novaEntrada = fimB - s0;
        if (s0 != 0u) { if (!naRam(novaEntrada, s0) || !naRam(in, s0)) { contas().recusas.fetch_add(1); return false; } std::memmove(ram + novaEntrada, ram + in, s0); }
    }
    w32(ram, st + 0x44u, novaEntrada);
    SET_GPR_U32(ctx, 2, novaEntrada); SET_GPR_U32(ctx, 3, out); // v0 e v1 como a original deixa
    contas().chamadas.fetch_add(1); contas().bytes.fetch_add(feitos);
    ctx->pc = GPR_U32(ctx, 31);
    return true;
}
// fim da original (modo 2): compara o que a original escreveu com o que a nativa calculou
inline void conferir(const uint8_t *ram, const R5900Context *ctx) {
    if (modo() != 2) return;
    const uint32_t st = GPR_U32(ctx, 17); auto &P = pendentes(); auto it = P.find(st); if (it == P.end()) return;
    const Pendente &p = it->second;
    const bool ok = r32(ram, st + 0x40u) == p.saidaFinal && r32(ram, st + 0x3Cu) == p.resto && r32(ram, st + 0x44u) == p.entradaFinal &&
                    (p.bytes.empty() || std::memcmp(ram + p.saida, p.bytes.data(), p.bytes.size()) == 0);
    (ok ? contas().iguais : contas().diferentes).fetch_add(1); contas().chamadas.fetch_add(1); contas().bytes.fetch_add(p.bytes.size());
    P.erase(it);
}

} // namespace px21descomp
