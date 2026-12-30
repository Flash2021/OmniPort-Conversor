// PX21 V80mt (saida da VIF1, parte 1): TABELA DE NOMES DOS ALVOS DO JOGO.
// O jogo usa poucos alvos fixos (testes 104453/210331/221835: sempre os mesmos 6). O EE so conhece o endereco (FRAME: fbp em paginas,
// fbw x64, formato); o renderizador passa a chama-los pelo NOME. A conta de endereco fica so aqui (traducao FRAME -> nome), num ponto
// so. Alvo fora da tabela: aviso no log (uma vez por alvo) e nome generico (o jogo continua igual).
// Esta parte: a tabela, a traducao e o aviso (a loja de alvos registra o nome na criacao e mostra no relatorio). Os comandos da
// saida da VIF1 passam a usar o nome nas proximas partes.
// Portavel: so C++17.
#pragma once
#include <cstdint>
#include <cstdio>
#include <mutex>
#include <set>

namespace px21nomes {

enum class Id : uint8_t { Desconhecido = 0, Tela, Cena, Cg, TexturaRender, CopiaCena, Brilho };

struct Entrada { Id id; uint32_t fbp, fbw; bool c16; const char *nome; const char *uso; };
// fbp em paginas de 8 KiB; fbw em unidades de 64 pixels; c16 = formato de 16 bits
inline const Entrada *tabela(size_t &n) {
    static const Entrada t[] = {
        {Id::Tela,          0u,   10u, true,  "tela",          "tela mostrada (DISPFB), CT16S 640x448; a cena e copiada para ca no fim do quadro"},
        {Id::Cena,          80u,  10u, false, "cena",          "tela de desenho 640x448 com profundidade (modelos, cenario, 2D)"},
        {Id::Cg,            220u, 10u, false, "cg",            "imagem da CG 640x448 (envio do video) e alvo auxiliar 640x224 com profundidade"},
        {Id::TexturaRender, 361u, 2u,  false, "textura_render","textura de render 128x128 com profundidade (preparo 0210)"},
        {Id::CopiaCena,     371u, 10u, false, "copia_cena",    "copia da cena 640x224 para o brilho do power-up"},
        {Id::Brilho,        441u, 10u, false, "brilho",        "camadas do brilho 640x224 (CT24)"},
    };
    n = sizeof(t) / sizeof(t[0]);
    return t;
}
inline bool c16(uint32_t psm) { return psm == 0x02u || psm == 0x0Au || psm == 0x32u || psm == 0x3Au; }

// FRAME do EE -> nome (a unica conta de endereco do renderizador para saber QUAL alvo e)
inline const Entrada *traduzir(uint32_t fbp, uint32_t fbw, uint32_t psm) {
    size_t n = 0; const Entrada *t = tabela(n);
    const uint32_t w = fbw ? fbw : 1u;
    for (size_t i = 0; i < n; ++i) if (t[i].fbp == fbp && t[i].fbw == w && t[i].c16 == c16(psm)) return &t[i];
    return nullptr;
}
inline const char *nome(uint32_t fbp, uint32_t fbw, uint32_t psm) { const Entrada *e = traduzir(fbp, fbw, psm); return e ? e->nome : "fora_da_tabela"; }

// avisa (uma vez por alvo) quando o jogo cria um alvo que nao esta na tabela
inline void conferir(uint32_t fbp, uint32_t fbw, uint32_t psm, uint32_t largura, uint32_t altura) {
    if (traduzir(fbp, fbw, psm)) return;
    static std::mutex mx; static std::set<uint64_t> vistos;
    std::lock_guard<std::mutex> lk(mx);
    const uint64_t k = uint64_t(fbp) | (uint64_t(fbw) << 16) | (uint64_t(c16(psm)) << 32);
    if (!vistos.insert(k).second) return;
    std::fprintf(stderr, "[PX21-NOMES-ALVOS-V80mt] AVISO: alvo fora da tabela de nomes: fbp=%u fbw=%u psm=%02x %ux%u (o jogo segue igual; acrescentar na tabela)\n",
                 fbp, fbw, psm, largura, altura);
}

} // namespace px21nomes
