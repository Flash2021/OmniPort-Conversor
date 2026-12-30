#pragma once
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_icones.h"
namespace px21icones {
// ---- tela "Controller Layout": o jogo escreve 12 descricoes junto das pontas das linhas do desenho do controle de PS2. Outro
// desenho tem as pontas em outros lugares; aqui cada descricao vai para a ponta da mesma acao, com a largura do texto (qualquer lingua).
constexpr uint64_t kDesenhoControle = 0xBE921060FA1244F8ull; // imagem 512x256 do controle no jogo
enum Lado : uint8_t { Esquerda, Direita, Cima, Baixo };      // de que lado da ponta fica o texto
struct Ponta { float x, y; Lado lado;                         // x, y no desenho (1600 x 800)
    void por(float largura, float esticar, float &tx, float &ty) const { // o desenho fica em (65, 102,7) com 512 x 240 pontos
        const float cx = 65.0f + x * 0.32f, cy = 102.7f + y * 0.3f; float e = cx;
        if (lado == Esquerda) e = cx - 13.0f; else if (lado == Direita) e = cx + 13.0f;
        e = 320.0f + (e - 320.0f) * esticar; // tela larga (px21larga::texto, ancora no meio)
        tx = lado == Esquerda ? e - largura : lado == Direita ? e : e - largura * 0.5f; ty = cy + (lado == Cima ? -28.0f : lado == Baixo ? 3.0f : -15.0f);
    }
};
enum Acao { OmniBaixo, OmniCima, Bloquear, Transformar, Golpes, Pausa, Luz, Forte, Especial, Pulo, Mover, Transformar2, kAcoesTela };
struct Original { float y; int8_t lado; }; // onde o jogo escreve: altura, e metade da tela quando ha duas na mesma (-1 esquerda, 1 direita)
inline constexpr Original kOriginal[kAcoesTela] = {{107.33f, -1}, {107.33f, 1}, {136.27f, -1}, {135.33f, 1}, {169.87f, -1}, {151.2f, -1}, {163.33f, 1}, {171.73f, 1}, {198.8f, 1}, {249.2f, 1}, {318.27f, -1}, {318.27f, 1}};
// EasySMX e Nintendo (mesmo desenho): roteiros/corrigir_controle_easysmx.py, LINHAS
inline constexpr Ponta kEasySMX[kAcoesTela] = {{386, 68, Esquerda}, {1182, 68, Direita}, {274, 156, Esquerda}, {1294, 156, Direita}, {556, 108, Cima}, {812, 72, Cima},
                                               {985, 108, Cima}, {1290, 268, Direita}, {1352, 362, Direita}, {1336, 500, Direita}, {250, 362, Esquerda}, {784, 700, Baixo}};
// V80xo: PS5 (desenho do usuario, roteiros/corrigir_controle_ps5.py): Create, Options e quadrado acima do controle; as outras como no PS2
inline constexpr Ponta kPS5[kAcoesTela] = {{386, 68, Esquerda}, {1205, 57, Direita}, {274, 156, Esquerda}, {1274, 150, Direita}, {572, 108, Cima}, {992, 108, Cima},
                                           {822, 72, Cima}, {1290, 275, Direita}, {1352, 362, Direita}, {1336, 528, Direita}, {553, 709, Baixo}, {1008, 709, Baixo}};
// V80zt: PS4 (DualShock 4 das duas versoes; desenho do usuario, roteiros/corrigir_controle_ps4.py): Share, quadrado e Options acima do controle
inline constexpr Ponta kPS4[kAcoesTela] = {{386, 68, Esquerda}, {1205, 57, Direita}, {274, 156, Esquerda}, {1274, 150, Direita}, {584, 108, Cima}, {980, 108, Cima},
                                           {812, 72, Cima}, {1290, 275, Direita}, {1352, 362, Direita}, {1336, 528, Direita}, {553, 709, Baixo}, {1008, 709, Baixo}};
// V80xy: Xbox (One e Series S/X; o 360 usa o mesmo) e 8BitDo, desenhos do usuario (roteiros/corrigir_controle_marca.py): Combo List,
// Pause e Light (View/Menu/X; -/+/Y) saem de dentro do controle: em cima dele (no Xbox o Light vai para a direita: em cima nao
// cabem 3 textos sem encostar); as outras como o usuario desenhou
inline constexpr Ponta kXbox[kAcoesTela] = {{386, 68, Esquerda}, {1205, 57, Direita}, {274, 156, Esquerda}, {1274, 150, Direita}, {640, 72, Cima}, {905, 72, Cima},
                                            {1290, 205, Direita}, {1290, 273, Direita}, {1352, 362, Direita}, {1336, 526, Direita}, {553, 711, Baixo}, {1008, 711, Baixo}};
inline constexpr Ponta k8BitDo[kAcoesTela] = {{388, 68, Esquerda}, {1205, 55, Direita}, {274, 156, Esquerda}, {1274, 150, Direita}, {560, 110, Cima}, {820, 110, Cima},
                                              {1000, 110, Cima}, {1290, 273, Direita}, {1352, 360, Direita}, {1336, 526, Direita}, {553, 711, Baixo}, {1008, 711, Baixo}};
// V80xu: teclado inteiro (roteiros/teclado_inteiro.py, lista K; ali em 2048 x 1024)
constexpr float kT = 1600.0f / 2048.0f;
inline constexpr Ponta kTeclado[kAcoesTela] = {
    {290 * kT, 126 * kT, Cima}, {1090 * kT, 126 * kT, Cima}, {250 * kT, 628 * kT, Esquerda}, {715 * kT, 126 * kT, Cima}, {250 * kT, 412 * kT, Esquerda}, {250 * kT, 338 * kT, Esquerda}, 
    {1360 * kT, 126 * kT, Cima}, {1600 * kT, 126 * kT, Cima}, {1900 * kT, 126 * kT, Cima}, {1340 * kT, 918 * kT, Baixo}, {560 * kT, 918 * kT, Baixo}, {960 * kT, 918 * kT, Baixo}};
inline const Ponta *pontas(px21janela::Marca m) { if (m == px21janela::Marca::Teclado) return kTeclado; if (m == px21janela::Marca::Xbox || m == px21janela::Marca::Xbox360) return kXbox; if (m == px21janela::Marca::OitoBitDo || m == px21janela::Marca::OitoBitDo2C) return k8BitDo; /* V80xy */ return m == px21janela::Marca::PS5 ? kPS5 : m == px21janela::Marca::PS4 ? kPS4 : m == px21janela::Marca::EasySMX || m == px21janela::Marca::Nintendo ? kEasySMX : nullptr; }
struct Tela {
    bool vale = false; const Ponta *p = nullptr;
    static int qual(float x, float y) { for (int i = 0; i < kAcoesTela; ++i) if (std::fabs(y - kOriginal[i].y) < 0.2f && (x < 300.0f ? -1 : 1) == kOriginal[i].lado) return i; return -1; }
    const Ponta *achar(float x, float y) const { const int i = qual(x, y); return i < 0 ? nullptr : p + i; }
};
inline px21janela::Marca marcaDoDesenho(); // px21_texturas_hd.h
// a tela esta aberta? (as 12 descricoes na mesma camada, cada uma na altura dela)
inline Tela telaControles(const uint8_t *m, uint32_t camada, float esticar) {
    Tela t; (void)esticar; t.p = pontas(marcaDoDesenho()); if (!t.p) return t;
    const auto r = [m](uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & 0x1FFFFFFu), 4); return v; }; const auto f = [&r](uint32_t a) { const uint32_t v = r(a); float x; std::memcpy(&x, &v, 4); return x; };
    uint32_t tem = 0; unsigned nf = 0;
    for (uint32_t q = r(px21end::E_255418) & 0x1FFFFFFu; q && ++nf <= 256u; q = r(q + 0x24u) & 0x1FFFFFFu) {
        if (r(q + 0x18u) != camada) continue; unsigned ns = 0;
        for (uint32_t s = r(q) & 0x1FFFFFFu; s && ++ns <= 64u; s = r(s) & 0x1FFFFFFu) if (const int i = Tela::qual(f(s + 4u), f(s + 8u)); i >= 0) tem |= 1u << i;
    }
    t.vale = tem == (1u << kAcoesTela) - 1u; return t;
}
} // namespace px21icones
