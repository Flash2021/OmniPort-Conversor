// PX21 V80bh — Reescrita para PC, etapa 3 (passo 5): fila de lotes da familia 5 e montagem dos indices.
// Ver include/runtime/reescrita/px21_familia5.h e REESCRITA_PC/ETAPA3_FAMILIA5.md.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/reescrita/px21_familia5.h"
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_recorte_f5.h" // V80du

#include <cstdio>
#include <cstdlib>
#include <cmath>
#include <cstring>
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#include <algorithm>
#include <atomic> // V80li
extern std::atomic<std::uint64_t> g_px21Laco1dc8V80li; // GeometryProcessor.cpp (V80li)
#include <chrono> // V80ld
#include <vector> // V80ld
#include <mutex>
#include <vector>
#include <string>
#include <unordered_map>
#include <deque> // V80fv
#include <unordered_set> // V80he
#include <filesystem> // V80he
#include <cstdint>

namespace px21render {

// V80gp: 2a e 3a luz dos lacos 07c8/11a8 (c[32..35] = direcao 2, c[36..39] = cor 2, c[40..43] = direcao 3, c[44..47] = cor 3),
// mesma conta do shader (px21_shader_familia5.h): max(0, normal/127 . direcao) x cor. Zero quando o lote so tem uma luz.
static inline double px21Luzes12V80gp(const float *c, const int32_t *qi, bool reflexo, int k) {
    if (reflexo) return 0.0;
    double d1 = 0.0, d2 = 0.0;
    for (int j = 0; j < 3; ++j) { d1 += double(qi[8 + j]) / 127.0 * c[32 + j]; d2 += double(qi[8 + j]) / 127.0 * c[40 + j]; }
    return std::max(0.0, d1) * c[36 + k] + std::max(0.0, d2) * c[44 + k];
}
namespace {
std::mutex g_mx;
std::unordered_map<uint32_t, Familia5Lote> g_lotes;
uint32_t g_proximo = 1;
Familia5Stats g_stats;
}

bool modelosGpuLigado() { return true; } // V80uw: modelos da familia 5 pela GPU sempre (valor do jogo)

Familia5Stats &familia5Stats() { return g_stats; }

// V80bq: variantes por (preparo, continuacao), levantadas nas amostras dos lotes que nao conferiam
// (vu1_gerador/achar_variante_f5.py). A continuacao e compartilhada por preparos que deixam matriz, luz e alfa em
// formatos/registradores diferentes. Fora da tabela: caminho antigo. A autoconferencia continua valendo para todas.
bool familia5EhContinuacao(uint32_t e) {
    switch (e) {
    case 0x03d0: case 0x0658: case 0x07c8: case 0x0bf8: case 0x0d90: case 0x1038: case 0x17c0:
    case 0x19c8: case 0x1ad8: case 0x2df8: case 0x3520: case 0x37b0: case 0x3828: return true;
    case 0x3bd0: case 0x1fd0: case 0x3c08: return true; // V80ce: tambem despachantes (ILW 1018 + JR), como a 2df8
    case 0x1d30: { // V80et: o 1d30 e o mesmo despachante (V80do); antes virava "preparo" e o lote seguinte ia para a VU1
        return true;
    }
    case 0x0308: case 0x0cc8: { // V80eq: 1o lote dos preparos 01c0 (0308 = B 03d8, laco do 03d0) e 01d0 (0cc8 = B 0d98, laco do 0d90)
        return true;
    }
    case 0x3210: case 0x34c8: { // V80gc: 1o lote do preparo 0200 (3120 para em 3200; o job seguinte entra no laco 3210) e o fim
        // "JR vi15" depois do laco (34c8: ILW.z vi15, 1018 -> 0220 -> 2008 -> 3210). V80gr: ligado por padrao; PX21_F5_REFLEXO=0 desliga.
        return true;
    }
    case 0x2f00: { // V80hj: 1o lote do preparo 0210 (2e10 para antes do laco; o job seguinte entra no 2f00). Sem isto a
        // autoconferencia guardava o par como "preparo 2f00" e o par do EE (0210/2f00, 0210/0230) nunca era conferido (teste
        // 161622: 0 conferencias do 0210 em duas sessoes). Mesma chave do reflexo (PX21_F5_REFLEXO=0 desliga).
        return true;
    }
    case 0x11a8: { // V80eo: 1o lote dos objetos 0090/0190 (as preparacoes 1050/1060 param em 1198 e o job seguinte entra no laco 11a8)
        return true;
    }
    default: return false;
    }
}

// V80dn: faixa de guarda do CLIP da VU1 (laco 3828 e companheiros): vf15.xy = tela - 2048, vf15.z = 1000.1 - w, CLIP com
// +-1000 (vf5.w). Vertice fora (|X-2048| > 1000 px, |Y-2048| > 1000 px ou w fora de 0.1..2000.1) descarta os triangulos
// que o tocam. Conferido nas amostras 081923/205708: 100% em 0050, 0100/3520, 0110, 0140, 0150, 11a8, 16f0, 2f00.
// V80dr: recorte da faixa de guarda feito pela placa (shader com gl_ClipDistance); PX21_F5_RECORTE_PLACA_V80DR=0 desliga.
bool familia5RecortePlaca() {
    // V80ds: DESLIGADO por padrao (teste 121934: chao/rua cobrindo a tela; a rotina 0x2028 nao equivale a "desenhar inteiro
    // e a placa recorta"). =1 liga para testes. Sem ele vale a V80dq (lote que cruza a guarda roda a VU1).
    return false;
}
static inline bool px21ForaGuarda(double xPx, double yPx, double w) {
    return std::fabs(xPx - 2048.0) > 1000.0 || std::fabs(yPx - 2048.0) > 1000.0 || std::fabs(1000.1 - w) > 1000.0;
}
bool familia5Variante(uint32_t preparo, uint32_t rotina, Familia5Lote &l) {
    const uint32_t entrada = rotina;
    if (rotina == 0x3bd0u || rotina == 0x1fd0u || rotina == 0x3c08u || rotina == 0x1d30u /* V80et */) rotina = 0x2df8u; // V80ce: mesma variante da 2df8
    struct V { uint32_t p, r; bool inteira, iluminado, costas; uint32_t alfa; uint32_t luz = 0; bool guarda = false; }; // V80dn: guarda
    // V80bx: descarte de faces (costas) por par, levantado contra o ADC da VU1 (vu1_gerador/regras_adc_f5.py):
    // frente = (area em tela > 0) xor marca 0x4000 do vertice que fecha o triangulo.
    static const V tabela[] = {
        {0x0040, 0x17c0, false, false, false, 1}, {0x0040, 0x19c8, false, false, false, 2},
        {0x0050, 0x1ad8, false, false, false, 0},
        // V80ea (4f): preparos 0000 e 0010 (nunca vistos) rodam a MESMA preparacao de 0040 (1708) e 0050 (1a20) e caem no
        // mesmo laco (17c0/19c8 e 1ad8); so muda o slot do despachante (0020 x 0060, 0030 x 0070), que salta para o mesmo laco.
        {0x0000, 0x17c0, false, false, false, 1}, {0x0000, 0x19c8, false, false, false, 2},
        {0x0010, 0x1ad8, false, false, false, 0},
        // V80et: 0050/0010 pelo despachante (2df8/1d30) com destino 0030/0070 = o mesmo laco 1ad8 (simulador: memoria final
        // identica entrando em 2df8 ou direto em 1ad8 nas 12 amostras PF5F do teste 211938). Outro destino volta a "fora da
        // tabela" (filtro no GeometryProcessor); a chave da autoconferencia ja separa pelo destino.
        {0x0050, 0x2df8, false, false, false, 0}, {0x0010, 0x2df8, false, false, false, 0},
        {0x0080, 0x07c8, false, true, false, 0},  {0x0080, 0x0bf8, false, true, false, 0},
        {0x0180, 0x07c8, false, true, true, 0},   {0x0180, 0x0bf8, false, true, true, 0},
        {0x0100, 0x3520, true, false, true, 0},   {0x0100, 0x37b0, true, false, true, 0},
        {0x0110, 0x2df8, true, false, true, 1},   {0x0110, 0x3828, true, false, true, 0},
        {0x3bd0, 0x2df8, true, false, true, 0}, // ate a V80cd a 3bd0 era tomada por preparo (fica para lotes antigos)
        {0x11a8, 0x2df8, false, true, true, 0, 1}, // V80bt/V80bv (luz 1)
        // V80eo: com o 11a8 como continuacao, o preparo passa a ser o real (0090 -> 00b0, 0190 -> 01b0): mesma variante do 11a8
        {0x0090, 0x11a8, false, true, true, 0, 1}, {0x0090, 0x2df8, false, true, true, 0, 1},
        {0x0190, 0x11a8, false, true, true, 0, 1}, {0x0190, 0x2df8, false, true, true, 0, 1},
        {0x0140, 0x03d0, false, false, true, 3},  {0x0140, 0x0658, false, false, true, 2},
        {0x0150, 0x0d90, false, false, true, 2},  {0x0150, 0x1038, false, false, true, 2},
        {0x0150, 0x2df8, false, false, true, 2},
        // V80eq: preparos nunca vistos 01c0/01d0. A preparacao (0250/0c10) e IDENTICA (instrucao a instrucao) a do 0140 (0318) e
        // do 0150 (0cd8); o laco e o do 03d0/0d90 entrando 1 instrucao depois (pula "IADDIU vi4, vi0, 0x7FFF"). Mesma variante;
        // a autoconferencia (1000 lotes contra a VU1) decide se o vi4 muda algo: se mudar, o par nunca e liberado (fica na VU1).
        {0x01c0, 0x0308, false, false, true, 3},  {0x01c0, 0x0658, false, false, true, 2},
        {0x01d0, 0x0cc8, false, false, true, 2},  {0x01d0, 0x1038, false, false, true, 2},  {0x01d0, 0x2df8, false, false, true, 2},
        // V80cw (etapa 4e): preparos que estavam fora da tabela, pelas amostras PF5F do teste 142550
        // (achar_variante_f5.py + regras_adc_f5.py). A autoconferencia contra a VU1 continua valendo por lote.
        // V80fa: o destino 00e0 salta (B) para o laco 1dc8, que NAO testa frente/costas: so copia a marca ADC da malha
        // (ILW.z vi4, 1(vi2) -> ISW.w vi4, 235(vi2)). Com "costas" a regra propria cortava faces de dois lados que a VU1
        // desenha (graves 340/177 nos testes 213233/221400; fundo do painel do botao preto conforme o objeto gira).
        // Amostras grave: 260/260 triangulos com ADC da VU1 = marca 0x8000 da malha.
        {0x1dc8, 0x2df8, true, false, false, 0},    // chefe/botao (1fd0 -> destino 00e0): inteira, cor do vertice, sem descarte
        {0x00c0, 0x1dc8, true, false, false, 0}, {0x00c0, 0x2df8, true, false, false, 0}, // V80om: preparo 00c0 -> laco 1dc8 (o mesmo)
        {0x00d0, 0x2df8, true, false, false, 0},    // 2df8/3bd0 -> 00f0: inteira, cor do vertice, dois lados
        {0x00d0, 0x3828, true, false, false, 0},
        {0x16f0, 0x2df8, false, true, false, 0, 2}, // -> 00b0: float, luz modo 2 (vf1..3.x, cor vf6, ambiente mem 1011)
        {0x2f00, 0x2df8, false, true, true, 0, 3},  // V80cx: -> 0230: float, reflexo (uv = 0.5 + normal.vf1/vf2), cor do material
        {0x3108, 0x2df8, false, true, true, 0, 3},
        // V80gc: preparo 0200 (3120) + laco 3210: reflexo como o 2f00 (uv = 0.5 + normal.eixos, cor = material), mas eixos em
        // vf15/vf16 e SEM CLIP (sem faixa de guarda); ADC = (area < 0) xor marca 0x4000, marca 0x8000 sempre ADC. 34c8 = fim JR.
        {0x0200, 0x3210, false, true, true, 0, 3}, {0x0200, 0x34c8, false, true, true, 0, 3},
        // V80hf: preparo 0210 (2e10) + laco 2f00 (e continuacao 2df8): mesma variante do 2f00 (reflexo, com faixa de guarda).
        {0x0210, 0x2f00, false, true, true, 0, 3}, {0x0210, 0x2df8, false, true, true, 0, 3},
    };
    // V80bl: chaves para isolar defeitos (PX21_MODELOS_GPU_FACES=0, PX21_MODELOS_GPU_ROTINAS=0bf8,07c8,...).
    static const std::vector<uint32_t> so = [] {
        std::vector<uint32_t> v;
        return v;
    }();
    if (!so.empty() && std::find(so.begin(), so.end(), rotina) == so.end()) return false;
    for (const V &v : tabela)
        if (v.p == preparo && v.r == rotina) {
            l.rotina = entrada; // V80ce: a entrada real (2df8, 3bd0...); a variante e a da 2df8
            l.posInteira = v.inteira;
            l.iluminado = v.iluminado;
            l.descartaCostas = v.costas ;
            l.alfaModo = v.alfa;
            l.luzModo = v.luz;
            // V80dn: pares com a faixa de guarda (ver px21ForaGuarda); 0040, 0100/37b0, 0180 e 0080 nao recortam assim.
            const bool comGuarda = v.p == 0x0050u || v.p == 0x0010u /* V80ea */ || (v.p == 0x0100u && v.r == 0x3520u) || v.p == 0x0110u || v.p == 0x3bd0u ||
                                   v.p == 0x0140u || v.p == 0x0150u || v.p == 0x11a8u || v.p == 0x0090u || v.p == 0x0190u /* V80eo */ || v.p == 0x01c0u || v.p == 0x01d0u /* V80eq */ || v.p == 0x16f0u || v.p == 0x2f00u || v.p == 0x3108u || v.p == 0x0210u /* V80hf */;
            l.guarda = comGuarda;
            return true;
        }
    return false;
}

namespace {
struct PorRotina { uint64_t ok = 0, st = 0, xy = 0, z = 0, cor = 0, alfa = 0;
                   uint64_t triIguais = 0, triGrave = 0, triExtra = 0, triExtraFora = 0; }; // V80bx: triangulos proprios x ADC; V80di
std::unordered_map<uint32_t, PorRotina> g_porRotina; // chave: preparo << 16 | rotina (V80bp)
void conferenciasCarregar();      // V80hi (definidas junto das aprovacoes salvas)
void conferenciasTalvezSalvar();
unsigned g_linhasDiverge = 0;
std::unordered_map<uint64_t, unsigned> g_amostras; // (preparo, rotina, motivo) -> quantas gravadas
unsigned g_amostrasTotal = 0;
const char *dirAmostras() {
    // V80br: coletor so por gatilho (PX21_F5_AMOSTRAS=1): guardar o estado de cada lote custa tempo.
    static const char *d = [] {
        const char *e = nullptr, *liga = nullptr;
        return (e && *e && liga && liga[0] == '1') ? e : nullptr;
    }();
    return d;
}
// Arquivo: "PF5A", preparo, rotina, motivo, vertices, tamanho do estado, tamanho do pacote; estado; crus; pacote.
void gravarAmostra(const Familia5Lote &l, const uint8_t *pk, uint32_t bytes, uint32_t motivo) {
    const char *d = dirAmostras();
    if (!d || l.estado.empty() || g_amostrasTotal >= 400u) return;
    const uint32_t rot = l.despacho ? l.despacho : l.rotina; // V80ce
    const uint64_t k = (uint64_t(l.preparo) << 40) | (uint64_t(rot) << 8) | motivo;
    unsigned &n = g_amostras[k];
    if (n >= 4u) return;
    char nome[512];
    std::snprintf(nome, sizeof nome, "%s/f5_p%04x_r%04x_m%u_%u.bin", d, l.preparo, rot, motivo, n);
    if (std::FILE *f = std::fopen(nome, "wb")) {
        const uint32_t cab[7] = {0x41354650u /*PF5A*/, l.preparo, l.rotina, motivo, l.vertices, uint32_t(l.estado.size()), bytes};
        std::fwrite(cab, 4, 7, f);
        std::fwrite(l.estado.data(), 1, l.estado.size(), f);
        std::fwrite(l.crus.data(), 1, l.crus.size(), f);
        std::fwrite(pk, 1, bytes, f);
        std::fclose(f);
        ++n; ++g_amostrasTotal;
    }
}
}

bool familia5QuerEstado() { return dirAmostras() && g_amostrasTotal < 400u; }

// Mesmas contas do shader da familia 5 (px21_shader_familia5.h), na CPU, contra o pacote da VU1.
// V80bz: a regra do alfa e o piscar vem do cabecalho do material (qw0/qw1), montado no GeometryProcessor; a
// escolha pela saida da VU1 (V80br/V80bt) saiu.
// V80el: alfa como o GS recebe: FTOI0 (entrada x fator) bruto, so o byte de baixo (PACKED: A = palavra & 0xFF), sem saturar.
static inline int px21AlfaGs(float x) {
    if (!(x == x)) return 0;
    if (x >= 2147483648.0f) return 255;          // FTOI0 satura em 0x7FFFFFFF
    if (x <= -2147483648.0f) return 0;           // 0x80000000
    return int(uint32_t(int32_t(x)) & 255u);
}
bool familia5Confere(Familia5Lote &l, const uint8_t *pk, uint32_t bytes) {
    if (bytes != 16u + 48u * l.vertices) return false;
    const float *c = l.constantes;
    int32_t modo[4];
    std::memcpy(modo, c + 28, 16);
    std::lock_guard<std::mutex> lk(g_mx);
    conferenciasCarregar(); // V80hi: soma as conferencias de sessoes anteriores (uma vez)
    conferenciasTalvezSalvar();
    PorRotina &pr = g_porRotina[familia5Chave(l)]; // V80ce: 2df8 separada pelo laco de destino
    // V80bu: vertice "usado" = faz parte de algum triangulo desenhado (fechado por um vertice sem ADC). A cor e o
    // alfa so importam nesses (lotes inteiros atras da camera tem tudo com ADC e a VU1 manda qualquer cor).
    static thread_local std::vector<uint8_t> usado;
    usado.assign(l.vertices, 0);
    for (uint32_t v = 2; v < l.vertices; ++v) {
        uint32_t w3;
        std::memcpy(&w3, pk + 16u + 48u * v + 44u, 4);
        if (!((w3 >> 15) & 1u)) usado[v] = usado[v - 1] = usado[v - 2] = 1;
    }
    // V80bx: posicao em tela e marcas por vertice, para comparar os triangulos proprios com o ADC da VU1
    // V80by: buffers reaproveitados (sem alocar por lote) e posicao SEM truncar para o teste de costas: a VU1 faz o
    // produto vetorial em ponto flutuante antes do FTOI4; com a posicao truncada, triangulos finos trocavam de lado.
    static thread_local std::vector<double> tx, ty;
    static thread_local std::vector<uint8_t> foraOuAtras;
    tx.assign(l.vertices, 0.0); ty.assign(l.vertices, 0.0); foraOuAtras.assign(l.vertices, 0);
    for (uint32_t v = 0; v < l.vertices; ++v) {
        const uint8_t *q = l.crus.data() + 48u * v;
        int32_t qi[12];
        std::memcpy(qi, q, 48);
        double p[3];
        for (int k = 0; k < 3; ++k) {
            if (modo[0] & 1) p[k] = double(qi[k]) / 16.0; // V80cx: bit 1 = reflexo
            else { float f; std::memcpy(&f, &qi[k], 4); p[k] = f; }
        }
        double clip[4];
        for (int k = 0; k < 4; ++k) clip[k] = c[k] * p[0] + c[4 + k] * p[1] + c[8 + k] * p[2] + c[12 + k];
        const uint8_t *o = pk + 16u + 48u * v;
        float ost[3]; uint32_t ocor[4], oxyz[4];
        std::memcpy(ost, o, 12); std::memcpy(ocor, o + 16, 16); std::memcpy(oxyz, o + 32, 16);
        const bool adc = (oxyz[3] >> 15) & 1u;
        // V80bo: vertices atras da camera e fora do alcance tambem sao conferidos (a VU1 desenha parte deles e o
        // shader nao os descarta mais); se a conta nao bater, o lote segue pelo caminho antigo.
        if (clip[3] == 0.0) { foraOuAtras[v] = 1; if (!adc) { ++pr.xy; gravarAmostra(l, pk, bytes, 2u); return false; } continue; }
        const double qq = 1.0 / clip[3];
        const double X = std::trunc(clip[0] * qq * 16.0), Y = std::trunc(clip[1] * qq * 16.0), Z = std::trunc(clip[2] * qq);
        tx[v] = clip[0] * qq * 16.0; ty[v] = clip[1] * qq * 16.0;
        foraOuAtras[v] = (clip[3] < 0.0 || X < 0.0 || X > 65535.0 || Y < 0.0 || Y > 65535.0 ||
                          (l.guarda && px21ForaGuarda(tx[v] / 16.0, ty[v] / 16.0, clip[3]))) ? 1 : 0; // V80dn
        if (l.guarda && foraOuAtras[v]) l.cruzaGuarda = true; // V80dr
        const bool reflexo = (modo[0] & 2) != 0; // V80cx: uv pela normal (2f00/3108)
        const double us = reflexo ? 0.5 + double(qi[8]) * c[16] + double(qi[9]) * c[17] + double(qi[10]) * c[18] : double(qi[4]) / 4096.0;
        const double ut = reflexo ? 0.5 + double(qi[8]) * c[20] + double(qi[9]) * c[21] + double(qi[10]) * c[22] : double(qi[5]) / 4096.0;
        const double s = us * qq, t = ut * qq;
        const auto perto = [](double a, double b) { return std::fabs(a - b) <= 1e-4 * std::max(1.0, std::fabs(b)); };
        const char *motivo = nullptr;
        // V80cf: ST so nos vertices que entram em triangulo desenhado (perto do plano da camera, w ~ 0,01, a divisao
        // aproximada da VU1 diverge da conta exata em vertices que nunca aparecem: 0110/0130, teste 195239).
        if (usado[v] && (!perto(s, ost[0]) || !perto(t, ost[1]) || !perto(qq, ost[2]))) { ++pr.st; motivo = "textura (ST/Q)"; }
        // V80ep: o XYZ2 do GS tem 16 bits: a VU1 "da a volta" (ex.: 66787 -> 1251) e a conta propria fica com a coordenada real
        // de proposito (V80bj: a placa recorta em vez de um poligono gigante). Mesmo ponto -> compara modulo 65536.
        else if (!adc && (std::fabs(double(int64_t(X) & 0xFFFF) - double(oxyz[0] & 0xFFFFu)) > 2.0 ||
                          std::fabs(double(int64_t(Y) & 0xFFFF) - double(oxyz[1] & 0xFFFFu)) > 2.0)) { ++pr.xy; motivo = "posicao (XY)"; }
        // V80cf: Z com a precisao da divisao da VU1 (ex.: 387411 x 387414, 8e-6 relativo); antes, tolerancia fixa de 2.
        else if (!adc && std::fabs(Z - double((oxyz[2] >> 4) & 0xFFFFFFu)) > std::max(2.0, 1.6e-5 * std::fabs(Z)) && !(Z >= 16777215.0 && ((oxyz[2] >> 4) & 0xFFFFFFu) == 0xFFFFFFu)) { ++pr.z; motivo = "profundidade (Z)"; }
        else if (usado[v]) {
            int cor[3];
            if (modo[1]) {
                const double L[3] = {c[16], c[17], c[18]};
                double d = 0;
                for (int k = 0; k < 3; ++k) d += double(qi[8 + k]) / 127.0 * L[k];
                d = reflexo ? 0.0 : std::max(0.0, d); // V80cx
                for (int k = 0; k < 3; ++k) cor[k] = std::min(255, int((c[24 + k] + d * c[20 + k] + px21Luzes12V80gp(c, qi, reflexo, k)) * 126.5) + ((modo[3] >> (8 * k)) & 0xFF)); // V80bz
            } else {
                for (int k = 0; k < 3; ++k) cor[k] = qi[8 + k];
            }
            for (int k = 0; k < 3; ++k)
                if (std::abs(cor[k] - int(ocor[k])) > 1) { ++pr.cor; motivo = "cor"; break; }
            // V80bq: alfa = 128, ou entrada x fator (fator em c[19]: 1, vf2.w ou vf22.x conforme a variante)
            // V80bz: com luz o alfa e o do material (128 x fator); sem luz, entrada x fator (fator = qw0.w / 128)
            const int alfa = px21AlfaGs(float(modo[1] ? 128 : qi[11]) * c[19]); // V80el
            if (!motivo && int(ocor[3] & 0xFFu) != alfa) { ++pr.alfa; motivo = "alfa"; } // V80el: o GS so usa o byte de baixo
        }
        if (motivo) {
            gravarAmostra(l, pk, bytes, motivo[0] == 't' ? 1u : motivo[0] == 'p' && motivo[1] == 'o' ? 2u : motivo[0] == 'p' ? 3u : motivo[0] == 'c' ? 4u : 5u); // V80bp
            if (g_linhasDiverge < 60u) {
                ++g_linhasDiverge;
            }
            return false;
        }
    }
    ++pr.ok;
    // V80bx: triangulos proprios (marca 0x8000, vertice atras/fora do alcance, costas nos pares com descarte) x ADC.
    // "grave" = a VU1 desenha e a regra propria nao (buraco); "extra" = a regra propria desenha a mais.
    bool grave = false, extra = false; // V80dg: extra = a regra propria desenha a mais
    for (uint32_t v = 2; v < l.vertices; ++v) {
        int32_t marcas, w3;
        std::memcpy(&marcas, l.crus.data() + 48u * v + 24u, 4);
        std::memcpy(&w3, pk + 16u + 48u * v + 44u, 4);
        const bool adcVu = (w3 >> 15) & 1;
        bool adcProprio = (marcas & 0x8000) || foraOuAtras[v] || foraOuAtras[v - 1] || foraOuAtras[v - 2];
        if (!adcProprio && l.descartaCostas) {
            const double area = (tx[v - 1] - tx[v - 2]) * (ty[v] - ty[v - 2]) - (tx[v] - tx[v - 2]) * (ty[v - 1] - ty[v - 2]);
            const bool frente = (area > 0.0) != (bool(marcas & 0x4000) != l.costasInvertidas); // V80dk
            adcProprio = !frente;
        }
        // V80dj: triangulo com area < 1 px^2 (lasca): o sinal frente/costas depende da precisao da conta (a VU1 em float
        // diz frente, a conta em double diz costas, ou vice-versa). Desenhar ou nao nao muda a imagem: conta a parte.
        const double areaV = (tx[v - 1] - tx[v - 2]) * (ty[v] - ty[v - 2]) - (tx[v] - tx[v - 2]) * (ty[v - 1] - ty[v - 2]);
        const bool lasca = !(marcas & 0x8000) && !foraOuAtras[v] && !foraOuAtras[v - 1] && !foraOuAtras[v - 2] &&
                           std::fabs(areaV) < 256.0; // 12.4 x 12.4: 256 = 1 pixel quadrado
        if (adcProprio == adcVu) ++pr.triIguais;
        else if (lasca) {} // menor que 1 pixel: nao conta
        else if (adcProprio) {
            // V80ep: "grave" cujo triangulo REAL (coordenada sem a volta de 16 bits, a que a placa usa) esta inteiro fora da janela
            // visivel (margem da V80di) nao aparece na tela: conta a parte (triExtraFora). Ex.: 0040/17c0 com vertice em X ~4174 px;
            // a VU1 manda 66787 & 0xFFFF = 1251 e o GS do PS2 desenharia uma faixa espuria atravessando a tela (defeito do original).
            const auto todos = [&](auto f) { return f(v - 2u) && f(v - 1u) && f(v); };
            const bool foraReal = todos([&](uint32_t k) { return tx[k] < 1664.0 * 16.0; }) || todos([&](uint32_t k) { return tx[k] > 2432.0 * 16.0; }) ||
                                  todos([&](uint32_t k) { return ty[k] < 1760.0 * 16.0; }) || todos([&](uint32_t k) { return ty[k] > 2336.0 * 16.0; });
            if (!foraReal) { ++pr.triGrave; grave = true; }
        }
        else {
            // V80di: triangulo a mais inteiramente fora da janela visivel (area do GS centrada em 2048, 640x448, com
            // 64 px de margem) nao aparece: a placa recorta. Conta a parte e nao vale como erro (amostras do 205708:
            // quase todos os extras de 0110/0150/0050/2f00 estao fora da tela; os visiveis sao de 0180 e 11a8).
            const auto lado = [&](auto f) { return f(v - 2u) && f(v - 1u) && f(v); };
            const bool fora = lado([&](uint32_t k) { return tx[k] < 1664.0 * 16.0; }) || lado([&](uint32_t k) { return tx[k] > 2432.0 * 16.0; }) ||
                              lado([&](uint32_t k) { return ty[k] < 1760.0 * 16.0; }) || lado([&](uint32_t k) { return ty[k] > 2336.0 * 16.0; });
            if (!fora) { ++pr.triExtra; extra = true; } // V80dg
        }
    }
    if (grave) {  gravarAmostra(l, pk, bytes, 6u); }
    if (extra) gravarAmostra(l, pk, bytes, 8u); // V80dg: amostras dos lotes com triangulo a mais (para corrigir a regra)
    l.trianguloGrave = grave;
    l.trianguloExtra = extra;
    return true;
}

namespace {
struct DeltaPar {
    uint64_t jobs = 0;
    uint32_t vfMuda = 0, viMuda = 0;            // uniao dos registradores que mudaram
    uint32_t vfMudaSempre = 0xFFFFFFFFu, viMudaSempre = 0xFFFFu;
    uint8_t memMuda[128] = {};                   // 1024 bits: qw fora da entrada que mudaram
    
    int32_t viAntes[16] = {}, viDepois[16] = {}; // exemplo do 1o job
    bool exemplo = false;
};
std::unordered_map<uint32_t, DeltaPar> g_delta;
}

bool familia5EstadoLigado() {
    return false;
}

void familia5EstadoDelta(uint32_t preparo, uint32_t rotina, const uint8_t *a, const uint8_t *d, uint32_t top, uint32_t n) {
    std::lock_guard<std::mutex> lk(g_mx);
    DeltaPar &p = g_delta[(preparo << 16) | rotina];
    ++p.jobs;
    uint32_t vf = 0, vi = 0;
    for (unsigned r = 0; r < 32u; ++r) if (std::memcmp(a + 16u * r, d + 16u * r, 16)) vf |= 1u << r;
    for (unsigned r = 0; r < 16u; ++r) if (std::memcmp(a + 512u + 4u * r, d + 512u + 4u * r, 4)) vi |= 1u << r;
    p.vfMuda |= vf; p.viMuda |= vi; p.vfMudaSempre &= vf; p.viMudaSempre &= vi;
    if (!p.exemplo) { p.exemplo = true; std::memcpy(p.viAntes, a + 512u, 64); std::memcpy(p.viDepois, d + 512u, 64); }
    const uint32_t ini = top, fim = top + 1u + 3u * n;
    for (uint32_t q = 0; q < 1024u; ++q) {
        if (q >= ini && q < fim) continue;
        if (std::memcmp(a + 576u + 16u * q, d + 576u + 16u * q, 16)) { p.memMuda[q >> 3] |= uint8_t(1u << (q & 7u));  }
    }
}

namespace {
struct FimPar { uint32_t fim = 0; uint64_t vistos = 0, pulados = 0; bool instavel = false, alterna = false;
               uint64_t livres = 0; // V80lk: lotes na VU1 seguidos de MSCAL (fim sem uso) / pulados assim
                // V80cg: por sinal, valor -> fim visto (conflito = o sinal nao decide); so nos instaveis
                std::vector<std::unordered_map<int32_t, uint32_t>> sinalFim; std::vector<uint8_t> sinalConflito; uint64_t amostrasSinal = 0; };
std::unordered_map<uint64_t, FimPar> g_fim;
std::unordered_map<uint32_t, uint64_t> g_foraTabela; // V80ce
}

void familia5ForaDaTabela(uint32_t preparo, uint32_t rotina) {
    std::lock_guard<std::mutex> lk(g_mx);
    ++g_foraTabela[(preparo << 16) | rotina];
}

namespace {
// V80he (item 1 da 5f): aprovacoes salvas entre sessoes. Um par (preparo << 16 | rotina/despacho) aprovado (1.000
// conferencias com a VU1, regra abaixo) fica num arquivo; na abertura seguinte ja vale desde o 1o quadro (antes: ~8.100
// partes por sessao ficavam na VU1 ate cada par juntar as 1.000 conferencias de novo). A aprovacao e do CODIGO (preparo
// em C++ x VU1), nao da fase, por isso pode ser guardada. Versao no cabecalho: mudou a conta de um preparo ou a regra
// -> trocar kAprovVersao e o arquivo antigo e ignorado. PX21_F5_APROVADOS=0 desliga; PX21_F5_APROVADOS_ARQUIVO troca o
// caminho (padrao ~/.cache/px21/f5_aprovados_v80he.txt, como o cache de shaders da V80aq).
constexpr const char *kAprovVersao = "px21-f5-aprovados v80he";
bool aprovadosLigado() {
    return false; // PX21 V80wk: nada mais e lido nem gravado no cache (lista em parApto)
}
const std::string &caminhoAprovados() {
    static const std::string c = []() -> std::string {
        return px21pastas::noCache("f5_aprovados_v80he.txt"); // V80wg
    }();
    return c;
}
std::unordered_set<uint32_t> &aprovadosSalvos() { // chamado com g_mx travado
    static std::unordered_set<uint32_t> s = [] {
        std::unordered_set<uint32_t> r;
        const std::string &c = caminhoAprovados();
        if (c.empty()) return r;
        if (FILE *f = std::fopen(c.c_str(), "r")) {
            char linha[128];
            bool versaoOk = false;
            if (std::fgets(linha, sizeof linha, f)) versaoOk = std::strncmp(linha, kAprovVersao, std::strlen(kAprovVersao)) == 0;
            while (versaoOk && std::fgets(linha, sizeof linha, f)) {
                unsigned v = 0;
                if (std::sscanf(linha, "%x", &v) == 1) r.insert(uint32_t(v));
            }
            std::fclose(f);
            if (!versaoOk) { r.clear(); std::remove(c.c_str()); }
        }
        return r;
    }();
    return s;
}
void salvarAprovado(uint32_t chave) { // chamado com g_mx travado, uma vez por par
    const std::string &c = caminhoAprovados();
    if (c.empty()) return;
    const bool novo = !std::filesystem::exists(c);
    if (FILE *f = std::fopen(c.c_str(), "a")) {
        if (novo) std::fprintf(f, "%s\n", kAprovVersao);
        std::fprintf(f, "%08x\n", chave);
        std::fclose(f);
    }
}

// V80hi: as CONFERENCIAS tambem ficam salvas entre sessoes (so dos pares ainda nao aprovados). Um par raro (ex.: 0210,
// ~150-300 partes por sessao) nunca juntava as 1.000 numa sessao so e ficava sempre na VU1 (teste 155019: 0210 fora do
// arquivo de aprovacoes). Arquivo ~/.cache/px21/f5_conferencias_v80hi.txt; mesma chave PX21_F5_APROVADOS=0 desliga.
constexpr const char *kConfVersao = "px21-f5-conferencias v80hi";
const std::string &caminhoConferencias() {
    static const std::string c = []() -> std::string {
        const std::string &a = caminhoAprovados();
        if (a.empty()) return {};
        const size_t barra = a.find_last_of('/');
        return (barra == std::string::npos ? std::string() : a.substr(0, barra + 1)) + "f5_conferencias_v80hi.txt";
    }();
    return c;
}
uint64_t g_confNovas = 0;
void conferenciasCarregar() { // com g_mx travado
    static bool feito = false;
    if (feito) return;
    feito = true;
    if (!aprovadosLigado()) return;
    const std::string &c = caminhoConferencias();
    if (c.empty()) return;
    FILE *f = std::fopen(c.c_str(), "r");
    if (!f) return;
    char linha[256];
    size_t n = 0;
    if (std::fgets(linha, sizeof linha, f) && std::strncmp(linha, kConfVersao, std::strlen(kConfVersao)) == 0) {
        while (std::fgets(linha, sizeof linha, f)) {
            unsigned k = 0;
            unsigned long long v[9] = {};
            if (std::sscanf(linha, "%x %llu %llu %llu %llu %llu %llu %llu %llu %llu", &k, &v[0], &v[1], &v[2], &v[3], &v[4], &v[5], &v[6], &v[7], &v[8]) != 10) continue;
            PorRotina &p = g_porRotina[uint32_t(k)];
            p.ok += v[0]; p.st += v[1]; p.xy += v[2]; p.z += v[3]; p.cor += v[4]; p.alfa += v[5];
            p.triIguais += v[6]; p.triGrave += v[7]; p.triExtra += v[8];
            ++n;
        }
    }
    std::fclose(f);
}
void conferenciasTalvezSalvar() { // com g_mx travado; regrava o arquivo a cada 256 conferencias novas
    if (!aprovadosLigado() || (++g_confNovas & 255u)) return;
    const std::string &c = caminhoConferencias();
    if (c.empty()) return;
    const std::string tmp = c + ".tmp";
    FILE *f = std::fopen(tmp.c_str(), "w");
    if (!f) return;
    std::fprintf(f, "%s\n", kConfVersao);
    for (const auto &e : g_porRotina) {
        if (aprovadosSalvos().count(e.first)) continue; // aprovado: ja esta no outro arquivo
        const PorRotina &p = e.second;
        std::fprintf(f, "%08x %llu %llu %llu %llu %llu %llu %llu %llu %llu\n", e.first, (unsigned long long)p.ok, (unsigned long long)p.st,
                     (unsigned long long)p.xy, (unsigned long long)p.z, (unsigned long long)p.cor, (unsigned long long)p.alfa,
                     (unsigned long long)p.triIguais, (unsigned long long)p.triGrave, (unsigned long long)p.triExtra);
    }
    std::fclose(f);
    std::rename(tmp.c_str(), c.c_str());
}

// V80ce: apto = conferencia >= 99,9% em pelo menos 1.000 lotes com a VU1 rodando (antes: lista fixa do teste 162718).
// Chamado com g_mx travado. Triangulos "graves" (finos, quase sem area) nao contam.
bool parAptoConferido(uint32_t chave);
bool parApto(uint32_t chave) { // V80he: salvo de sessoes anteriores ou conferido agora
    // PX21 V80wk (18/12/2026): a VU1 imitada nao existe mais (etapa 14): nao ha com o que conferir nem o que desenhar no lugar. Com o
    // cache vazio (jogo instalado em outra pasta ou outro PC) NENHUM par era aceito e o cenario inteiro sumia. Os pares conferidos
    // 1.000 vezes contra a VU1 ficam aqui no codigo; um par que o codigo sabe fazer (familia5Variante) mas fora da lista tambem e
    // desenhado, com aviso uma vez.
    static const std::unordered_set<uint32_t> conferidos = {0x010037b0u, 0x01800bf8u, 0x01003520u, 0x01400658u, 0x019001b0u, 0x01500170u, 0x00800bf8u, 0x018007c8u, 0x019011a8u, 0x01500d90u, 0x014003d0u, 0x01100130u, 0x01103828u, 0x008007c8u, 0x004019c8u, 0x004017c0u, 0x02000220u, 0x009011a8u, 0x00500070u, 0x02003210u, 0x00501ad8u, 0x009000b0u, 0x02100230u, 0x02102f00u, 0x1dc800e0u};
    return true;
}
bool parAptoConferido(uint32_t chave) {
    auto it = g_porRotina.find(chave);
    if (it == g_porRotina.end()) return false;
    const PorRotina &p = it->second;
    const uint64_t falhas = p.st + p.xy + p.z + p.cor + p.alfa;
    // V80da: tambem os triangulos proprios tem de bater com os da VU1 (extras + graves <= 0,1% dos iguais): sem a VU1
    // nao ha com o que comparar, e um extra/grave perto da camera vira placa escura ou buraco (teste 172739).
    if (familia5TriangulosProprios() && (p.triExtra + p.triGrave) * 1000u > p.triIguais) return false;
    return p.ok >= 1000u && falhas * 1000u <= p.ok;
}
}

int familia5ModoSemVu1() {
    static const int m = [] {
        // V80dm: padrao 1 (pulo nos lotes aptos; etapa 4 fechada, testes 085637-093348); =0 desliga, =2 alternado
        const int r = 1;
        return r;
    }();
    return m;
}

bool familia5FimColetorLigado() {
    return false;
}

void familia5AprenderFim(uint32_t chave, uint32_t entrada, uint32_t fim, const int32_t *sinais) {
    // V80cz (4e parte 4): os despachantes 2df8, 3bd0, 1fd0 e 3c08 sao o mesmo codigo (ILW vi15 = mem[1018].z; JR vi15;
    // vf12 = vf0 no atraso; o 3c08 repete o MOVE antes do JR). Parar em qualquer um deles da o mesmo resultado no
    // MSCNT seguinte; o "fim instavel" dos pares 0110 era so a escolha entre copias (amostras PF5E do teste 162943).
    // O 16f0 NAO entra: ele faz o JR sem recarregar o vi15 (repete a rotina anterior).
    if ((fim == 0x3bd0u || fim == 0x1fd0u || fim == 0x3c08u || fim == 0x1d30u)) fim = 0x2df8u; // V80do: 1d30 = mesmas 3 instrucoes do 2df8
    std::lock_guard<std::mutex> lk(g_mx);
    FimPar &f = g_fim[(uint64_t(chave) << 16) | entrada]; // V80ce: (preparo, laco de destino, despachante de entrada)
    if (sinais && (f.instavel || (f.vistos && f.fim != fim))) { // V80cg
        if (f.sinalFim.empty()) { f.sinalFim.resize(kFimSinais); f.sinalConflito.assign(kFimSinais, 0); }
        ++f.amostrasSinal;
        for (unsigned i = 0; i < kFimSinais; ++i) {
            if (f.sinalConflito[i]) continue;
            auto &m = f.sinalFim[i];
            auto it = m.find(sinais[i]);
            if (it == m.end()) { if (m.size() >= 512u) { f.sinalConflito[i] = 2; m.clear(); } else m.emplace(sinais[i], fim); }
            else if (it->second != fim) { f.sinalConflito[i] = 1; m.clear(); }
        }
    }
    
    if (f.vistos && f.fim != fim) {
        f.instavel = true;
    }
    f.fim = fim; ++f.vistos;
}

 // V80da: lotes que rodaram a VU1 por estarem perto da camera
static uint64_t g_recorteLotes = 0, g_recortePedacos = 0; // V80du
static thread_local bool g_ultimoLiberado = false; // V80eb
bool familia5UltimoLiberado() { return g_ultimoLiberado; }
bool familia5PuloAmostrasLigado() {
    static const bool v = [] {
        const char *e = nullptr, *d = nullptr;
        const bool on = e && (e[0] == '1' || e[0] == '2') && d && *d; // V80ec: 2 = todos os lotes pulados, so durante a rajada
        return on;
    }();
    return v;
}
static uint64_t g_pertoSemGuarda = 0, g_pertoGuardaSemRegra = 0; // V80dy: por que o lote ainda rodou a VU1
static std::unordered_map<uint32_t, uint64_t> g_destinoSemRegra;   // V80dy: destinos com guarda sem regra conferida
bool familia5RecorteCpu() {
    return true;
}
// V80du: cor de cada vertice como no pacote do laco principal (mesma regra do familia5GerarPacote, conferida pela
// autoconferencia contra a VU1) e o recorte com as contas da VU1 (px21_recorte_f5.h, conferido bit a bit).
int familia5RecorteDestino(uint32_t destino) {
    // V80dz: levantado com o simulador exato (conferir_regra_marca_f5.py: amostras reais + estados sinteticos com o
    // despachante redirecionado e mem[1018].x forcado). O laco com o codigo (ex.: 3940 ILW.x vi6, 1018 -> 3a70 ISW.z)
    // so marca as costas quando mem[1018].x & 0x8000 (dado do objeto); 0d90/2018 marcam sempre; 0cc8 marca a frente.
    switch (destino) {
    case 0x0030u: case 0x0070u: case 0x1ad8u: return 1;
    case 0x00b0u: case 0x00f0u: case 0x0130u: case 0x01b0u: case 0x11a8u: case 0x3828u: case 0x1a10u: case 0x1d78u: return 2;
    case 0x0170u: case 0x0d90u: case 0x1038u: return 3;
    // V80en: 0230/2018 (reflexo): q, bits f e escolha dos triangulos batem; so o uv dos pedacos da CPU difere (o laco grava o
    // uv do reflexo no buffer antes do recorte) -> vale para o recorte NATIVO (o shader ja usa o uv do reflexo).
    case 0x0230u: case 0x2018u: return 3;
    // V80en: 01f0/0cc8 fica SEM regra (VU1): o 0cc8 e "B 0d98" (entra no laco do 0d90, que chama a rotina 0x2028); os
    // "0 pedacos" do sintetico vinham do estado emprestado do 11a8. So o preparo 01d0 (nunca visto) usa esse destino.
    default: return 0;
    }
}
bool familia5RecorteNativo() {
    return true;
}
static uint64_t g_nativoLotes = 0; // V80eg
void familia5RecorteAceitos(Familia5Lote &l) {
    l.trisGuarda.clear();
    const int regra = familia5RecorteDestino(l.destino);
    if (l.dentro) return; // V81n
    if (!l.guarda || !regra || regra == 5 || l.vertices < 3u || l.crus.size() < size_t(l.vertices) * 48u) return; // V80en: 5 = sem recorte
    int32_t modo[4];
    std::memcpy(modo, l.constantes + 28, 16);
    static thread_local std::vector<std::vector<uint8_t>> nada;
    const int modoMarca = regra == 4 ? 2 : (regra == 3 || (regra == 2 && (l.marca1018 & 0x8000u) != 0u)) ? 1 : 0;
    // PX21 V80yf: escolha com contas normais do PC (era a imitacao bit a bit da VU1: ~1 ms por quadro na luta)
    px21recorte::aceitosRapido(l.crus.data(), l.vertices, l.constantes, (modo[0] & 1) != 0, modoMarca, l.trisGuarda);
    if (!l.trisGuarda.empty()) {
        std::lock_guard<std::mutex> lk(g_mx);
         
    }
}
static thread_local int g_motivoNaoPuloLd = 0;
 // V80lf: lotes pulados com o fim do despachante irmao
static uint64_t g_livresLk = 0; // V80lk
static thread_local bool g_ultimoLivreLk = false;  // V80lk: o ultimo pulo foi 'sem fim'
bool familia5UltimoLivre() { return g_ultimoLivreLk; }
void familia5FimLivre(uint32_t chave, uint32_t entrada) { // V80lk: lote na VU1 seguido de MSCAL
    std::lock_guard<std::mutex> lk(g_mx); ++g_fim[(uint64_t(chave) << 16) | entrada].livres;
}
void familia5LivreViolado(uint32_t chave, uint32_t entrada) { // V80lk: MSCNT depois de lote pulado sem fim: volta para a VU1
    std::lock_guard<std::mutex> lk(g_mx);
    FimPar &f = g_fim[(uint64_t(chave) << 16) | entrada];
    f.instavel = true; 
}
int familia5MotivoNaoPulo() { return g_motivoNaoPuloLd; }
static std::mutex g_mxLd;
static std::unordered_map<uint64_t, uint64_t> g_vu1Ld;
void familia5ContarVu1(uint32_t preparo, uint32_t entrada, int motivo) {
    std::lock_guard<std::mutex> lk(g_mxLd);
    ++g_vu1Ld[(uint64_t(preparo & 0xFFFFu) << 24) | (uint64_t(entrada & 0xFFFFu) << 8) | uint64_t(motivo & 0xFF)];
    static auto prox = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    const auto agora = std::chrono::steady_clock::now();
    if (agora < prox) return;
    prox = agora + std::chrono::seconds(10);
    std::vector<std::pair<uint64_t, uint64_t>> v(g_vu1Ld.begin(), g_vu1Ld.end());
    std::sort(v.begin(), v.end(), [](const auto &a, const auto &b) { return a.second > b.second; });
}
bool familia5Pular(const Familia5Lote &l, uint32_t &fim) {
    g_motivoNaoPuloLd = 0; g_ultimoLivreLk = false;
    const int modo = familia5ModoSemVu1();
    if (!modo) { g_motivoNaoPuloLd = 1; return false; }
    std::lock_guard<std::mutex> lk(g_mx);
    if (!parApto(familia5Chave(l))) { g_motivoNaoPuloLd = 2; return false; }
    FimPar &f = g_fim[(uint64_t(familia5Chave(l)) << 16) | l.rotina];
    if (f.instavel) { g_motivoNaoPuloLd = 3; return false; }
    if (f.vistos < 64u) {
        // PX21 V80lf (item 6, modelos 1dc8): os despachantes 2df8, 1fd0, 3bd0, 3c08 e 1d30 sao o MESMO codigo (V80cz/V80do: ILW
        // vi15 = mem[1018].z; JR vi15). Lote que entra por um deles roda o mesmo laco de destino e para no mesmo fim. A entrada
        // 2df8 do preparo 1dc8 nunca aprendia (0 rodados: 11558 lotes na VU1 no teste 182626, 1,64 milhao de primitivas pelo
        // caminho antigo), enquanto a irma 1fd0 (mesmo preparo e laco) aprendeu fim 2df8 estavel em 64. Usa o fim da irma.
        const auto despachante = [](uint32_t e) { return e == 0x2df8u || e == 0x1fd0u || e == 0x3bd0u || e == 0x3c08u || e == 0x1d30u; };
        const FimPar *viz = nullptr;
        if (despachante(l.rotina))
            for (uint32_t e2 : {0x2df8u, 0x1fd0u, 0x3bd0u, 0x3c08u, 0x1d30u}) {
                if (e2 == l.rotina) continue;
                const auto it = g_fim.find((uint64_t(familia5Chave(l)) << 16) | e2);
                if (it != g_fim.end() && !it->second.instavel && it->second.vistos >= 64u) { viz = &it->second; break; }
            }
        // PX21 V80lk (sombra 0040/17c0): par que SEMPRE e seguido de MSCAL (chamada nova da VU1, que define o PC sozinha) nunca
        // aprende o fim (o aprendizado so acontece num MSCNT) e ficava na VU1 (3381 lotes no teste 192312). Depois de 128 lotes na
        // VU1 todos seguidos de MSCAL e nenhum fim visto, pula: o fim nao e usado. Se um MSCNT vier depois de um lote pulado assim,
        // o par volta para a VU1 (familia5LivreViolado). A amostra da VU1 do 17c0 so manda os vertices (sem TEX0/estado).
        if (!viz && f.vistos == 0u && f.livres >= 128u) { f.fim = l.rotina;   g_ultimoLivreLk = true; }
        else if (!viz) { g_motivoNaoPuloLd = 4; return false; }
        else { f.fim = viz->fim;  }
        // segue as mesmas regras abaixo (perto da camera etc.) com o fim emprestado
    }
    { // V80da: lote com vertice atras da camera ou fora do alcance do GS (perto da camera) roda a VU1 (a regra
      // propria de triangulos so foi conferida longe desses casos)
        // V80dy (4f): lote com guarda e destino conferido (recorte na CPU): vertice atras da camera ou fora do alcance e
        // justamente o que a rotina 0x2028 recorta (plano w = 0,1 e laterais); o laco principal marca esses triangulos
        // (bits f) e a CPU faz o recorte com as mesmas contas (amostras com q < 0 conferidas bit a bit). Pula.
        // V80ee: LIGADA de novo por padrao (=0 desliga). A parede transparente (teste 153852/163212) era a marca de costas
        // sem a correcao do sinal de w (a VU1 multiplica a orientacao por w0*w1*w2); com ela, as 6000 amostras da rajada
        // (PF5P modo 2) batem com o simulador exato: triangulos, atributos e 1292 lotes com pedacos.
        const bool recorteCobre = l.guarda && familia5RecorteCpu() && familia5RecorteDestino(l.destino) && !familia5RecortePlaca();
        g_ultimoLiberado = false;
        if (recorteCobre && familia5PuloAmostrasLigado()) { // V80eb: so para as amostras
            const float *c = l.constantes;
            int32_t modo4[4];
            std::memcpy(modo4, c + 28, 16);
            for (uint32_t v = 0; v < l.vertices && !g_ultimoLiberado; ++v) {
                int32_t qi[3];
                std::memcpy(qi, l.crus.data() + 48u * v, 12);
                double pp[3];
                for (int k = 0; k < 3; ++k) {
                    if (modo4[0] & 1) pp[k] = double(qi[k]) / 16.0;
                    else { float fl; std::memcpy(&fl, &qi[k], 4); pp[k] = fl; }
                }
                double clip[4];
                for (int k = 0; k < 4; ++k) clip[k] = c[k] * pp[0] + c[4 + k] * pp[1] + c[8 + k] * pp[2] + c[12 + k];
                const double X = clip[3] != 0.0 ? clip[0] / clip[3] * 16.0 : 1e30, Y = clip[3] != 0.0 ? clip[1] / clip[3] * 16.0 : 1e30;
                if (!(clip[3] > 0.0) || !(X >= 0.0 && X <= 65535.0 && Y >= 0.0 && Y <= 65535.0)) g_ultimoLiberado = true;
            }
        }
        if (!recorteCobre) {
            const float *c = l.constantes;
            int32_t modo4[4];
            std::memcpy(modo4, c + 28, 16);
            for (uint32_t v = 0; v < l.vertices; ++v) {
                int32_t qi[3];
                std::memcpy(qi, l.crus.data() + 48u * v, 12);
                double pp[3];
                for (int k = 0; k < 3; ++k) {
                    if (modo4[0] & 1) pp[k] = double(qi[k]) / 16.0;
                    else { float fl; std::memcpy(&fl, &qi[k], 4); pp[k] = fl; }
                }
                double clip[4];
                for (int k = 0; k < 4; ++k) clip[k] = c[k] * pp[0] + c[4 + k] * pp[1] + c[8 + k] * pp[2] + c[12 + k];
                if (!(clip[3] > 0.0)) {  ++(l.guarda ? g_pertoGuardaSemRegra : g_pertoSemGuarda); if (l.guarda) g_destinoSemRegra[l.destino] += 1; g_motivoNaoPuloLd = 5; return false; }
                const double X = clip[0] / clip[3] * 16.0, Y = clip[1] / clip[3] * 16.0;
                if (!(X >= 0.0 && X <= 65535.0 && Y >= 0.0 && Y <= 65535.0)) {  ++(l.guarda ? g_pertoGuardaSemRegra : g_pertoSemGuarda); if (l.guarda) g_destinoSemRegra[l.destino] += 1; g_motivoNaoPuloLd = 5; return false; }
                // V80dq: nos lacos com CLIP, triangulo que cruza a faixa de guarda e RECORTADO pela VU1 (rotina comum
                // 0x2028-0x2060, pedacos novos num envio separado). Sem a VU1 ficaria buraco na borda (teste 105332: chao
                // sumindo no canto da tela): esse lote roda a VU1.
                if (l.guarda && !familia5RecortePlaca() && !(familia5RecorteCpu() && familia5RecorteDestino(l.destino)) && px21ForaGuarda(X / 16.0, Y / 16.0, clip[3])) {  ++g_pertoGuardaSemRegra; g_destinoSemRegra[l.destino] += 1; g_motivoNaoPuloLd = 5; return false; } // V80dr/V80du/V80dv: com recorte na placa ou na CPU (destino conferido), pula
            }
        }
    }
    if (modo == 2) { f.alterna = !f.alterna; if (!f.alterna) { g_motivoNaoPuloLd = 6; return false; } } // roda o seguinte: ele e conferido
    fim = f.fim; 
    return true;
}

bool familia5TriangulosProprios() {
    return true;
}

void familia5Relatorio() {
    std::lock_guard<std::mutex> lk(g_mx);
    static const char *const nomesSinal[kFimSinais] = {
        "vi1", "vi2", "vi3", "vi4", "vi5", "vi6", "vi7", "vi8", "vi9", "vi10", "vi11", "vi12", "vi13", "vi14", "vi15",
        "m1016.x", "m1016.y", "m1016.z", "m1016.w", "m1017.x", "m1017.y", "m1017.z", "m1017.w", "m1018.x", "m1018.y", "m1018.z", "m1018.w",
        "m1019.x", "m1019.y", "m1019.z", "m1019.w", "m1020.x", "m1020.y", "m1020.z", "m1020.w", "m1021.x", "m1021.y", "m1021.z", "m1021.w",
        "vertices", "top"};
    for (const auto &e : g_fim) { // V80cg: sinais que preveem o fim sem erro (com mais de 1 valor)
        const FimPar &f = e.second;
        if (f.sinalFim.empty() || f.amostrasSinal < 50u) continue;
        std::string bons;
        for (unsigned i = 0; i < kFimSinais; ++i) {
            if (f.sinalConflito[i] || f.sinalFim[i].size() < 2u) continue;
            std::string mapa;
            unsigned k = 0;
            for (const auto &vf : f.sinalFim[i]) { if (k++ >= 6u) { mapa += "..."; break; } char b[40]; std::snprintf(b, sizeof b, "%d->%04x ", vf.first, vf.second); mapa += b; }
            bons += std::string(nomesSinal[i]) + "{" + mapa + "} ";
        }
    }
    for (const auto &e : g_delta) {
        const DeltaPar &p = e.second;
        std::string faixas;
        for (uint32_t q = 0; q < 1024u;) {
            if (!(p.memMuda[q >> 3] & (1u << (q & 7u)))) { ++q; continue; }
            uint32_t f = q;
            while (f + 1u < 1024u && (p.memMuda[(f + 1u) >> 3] & (1u << ((f + 1u) & 7u)))) ++f;
            char b[32]; std::snprintf(b, sizeof b, "%u-%u ", q, f); faixas += b; q = f + 1u;
        }
        std::string vis;
        for (unsigned r = 1; r < 16u; ++r) if (p.viMuda & (1u << r)) { char b[48]; std::snprintf(b, sizeof b, "vi%u:%d->%d ", r, p.viAntes[r], p.viDepois[r]); vis += b; }
    }
}

void familia5Indices(const Familia5Lote &lote, std::vector<uint32_t> &idx) {
    idx.clear();
    idx.reserve(size_t(lote.vertices) * 3u);
    // V80bm: com o pacote da VU1 em maos, os triangulos sao exatamente os dela: o vertice v fecha o triangulo
    // (v-2, v-1, v) quando o ADC dele (bit 15 da 4a palavra do XYZF2) esta zerado. Sem imitar descarte de faces,
    // de vertice atras da camera ou fora do alcance (V80bl isolou o preto nessas regras imitadas).
    // V80dg: tambem o lote com triangulo a mais na regra propria (lote.trianguloExtra) usa os triangulos da VU1.
    if (lote.original.size() == 16u + 48u * size_t(lote.vertices) && (!familia5TriangulosProprios() || (lote.trianguloExtra))) {
        const uint8_t *o = lote.original.data() + 16u;
        for (uint32_t v = 2; v < lote.vertices; ++v) {
            uint32_t w3;
            std::memcpy(&w3, o + 48u * v + 32u + 12u, 4);
            if ((w3 >> 15) & 1u) continue;
            idx.push_back(v - 2u); idx.push_back(v - 1u); idx.push_back(v);
        }
        return;
    }
    const uint8_t *c = lote.crus.data();
    // PX21 V80yl (etapa 21, otimizacao; medido na V80yj: 61% do tempo de px21modelos::desenhar neste laco): sem desvio por vertice.
    // Os 3 indices sao sempre escritos na posicao k e k so anda quando o vertice fecha o triangulo (ADC zerado). Mesma ordem e mesmos
    // indices do laco antigo (V80dk: bit 0x4000 xor costasInvertidas troca os 2 primeiros). Portavel (C++ puro).
    if (lote.vertices < 3u) return;
    idx.resize(size_t(lote.vertices) * 3u);
    uint32_t *o = idx.data(); size_t k = 0;
    const uint32_t inv0 = lote.costasInvertidas ? 1u : 0u;
    // V80yo: com desvio e escrita direta (as tiras do jogo tem desvio previsivel; o custo e esperar a memoria)
    for (uint32_t v = 2; v < lote.vertices; ++v) {
        uint32_t marcas;
        std::memcpy(&marcas, c + 48u * v + 16u + 8u, 4); // z do quadword de UV
        if (marcas & 0x8000u) continue;                      // ADC = 1: nao fecha triangulo
        const uint32_t troca = ((marcas >> 14) & 1u) ^ inv0; // 1 = (v-1, v-2, v)
        o[k] = v - 2u + troca; o[k + 1] = v - 1u - troca; o[k + 2] = v; k += 3u;
    }
    idx.resize(k);
}

// ---------------------------------------------------------------- V80fr (5f.3): lotes montados pelo EE
namespace {
// V80fx: o grupo fica guardado depois de desenhado (a mesma lista pode ser enviada de novo - ex.: carregamento do
// cenario seguinte, tubo) e sai so quando fica 4096 grupos para tras (~50 quadros). Antes: apagado no 1o envio e
// tudo apagado com 16384 guardados -> partes sumiam no reenvio.
struct GrupoGuardado { uint32_t numero = 0; std::vector<Familia5Lote> lotes; bool usado = false; bool temPrim = false; uint64_t primFinal = 0; }; // V80pf: PRIM final guardado (os lotes saem movidos)
constexpr uint32_t kJanelaGrupos = 4096u;
std::vector<GrupoGuardado> g_grupos(kJanelaGrupos); // PX21 V81m: anel (o que fica 4096 para tras e trocado pelo novo, como antes)
GrupoGuardado *grupoDe(uint32_t n) { GrupoGuardado &g = g_grupos[n % kJanelaGrupos]; return n && g.numero == n ? &g : nullptr; }
uint32_t g_proximoGrupo = 1;
uint64_t g_gruposReenviados = 0, g_gruposPerdidos = 0;
}

uint32_t familia5GuardarGrupo(std::vector<Familia5Lote> &&grupo) {
    std::lock_guard<std::mutex> lk(g_mx);
    const uint32_t n = g_proximoGrupo;
    g_proximoGrupo = (g_proximoGrupo + 1u) & 0x3FFFFFFFu;
    if (!g_proximoGrupo) g_proximoGrupo = 1u;
    GrupoGuardado &g = g_grupos[n % kJanelaGrupos]; g.numero = n;
    g.temPrim = !grupo.empty(); g.primFinal = g.temPrim ? ((grupo.back().tagLo >> 47) & 0x7FFu) : 0u; // V80pf
    g.lotes = std::move(grupo);
    g.usado = false;
    return n;
}

bool familia5RetirarGrupo(uint32_t numero, std::vector<Familia5Lote> &out) {
    std::lock_guard<std::mutex> lk(g_mx);
    GrupoGuardado *it = grupoDe(numero);
    if (!it) { ++g_gruposPerdidos; return false; }
    // PX21 V80pf (etapa 17, otimizacao): os lotes eram COPIADOS (com todos os vertices, segurando a trava) para o caso de a mesma
    // lista ser executada de novo; numa sessao inteira isso nunca aconteceu (reenviados=0, teste 171836). Agora sao MOVIDOS. Se um
    // dia a marca voltar, o grupo ja foi entregue: avisa no log (uma linha) e conta como perdido, sem desenhar duas vezes.
    if (it->usado) {
        ++g_gruposReenviados; ++g_gruposPerdidos;
        static bool avisou = false;
        if (!avisou) { avisou = true; std::fprintf(stderr, "[PX21-F5-GRUPO-V80pf] AVISO: grupo %u executado de novo (lotes ja entregues; nao redesenhado)\n", numero); }
        return false;
    }
    it->usado = true;
    out = std::move(it->lotes);
    it->lotes.clear();
    return true;
}

bool familia5PrimFinalDoGrupo(uint32_t numero, uint64_t &prim) { // PX21 V80md
    std::lock_guard<std::mutex> lk(g_mx);
    const GrupoGuardado *it = grupoDe(numero);
    if (!it || !it->temPrim) return false;
    prim = it->primFinal; // V80pf: guardado na criacao (os lotes podem ja ter sido entregues)
    return true;
}

void familia5GruposInfo(uint64_t &reenviados, uint64_t &perdidos, uint64_t &guardados) {
    std::lock_guard<std::mutex> lk(g_mx);
    reenviados = g_gruposReenviados; perdidos = g_gruposPerdidos; guardados = g_grupos.size();
}

bool familia5ParApto(uint32_t chave) {
    std::lock_guard<std::mutex> lk(g_mx);
    // PX21 V80om: o preparo 00c0 entra no MESMO laco 1dc8 (e despachante 1fd0 -> 00e0) do par 1dc8/00e0, conferido 1000x contra a VU1
    // quando ela existia; sem a VU1 nao ha mais como conferir de novo: o par 00c0 vale o que o 1dc8/00e0 vale.
    if ((chave >> 16) == 0x00c0u && ((chave & 0xFFFFu) == 0x1dc8u || (chave & 0xFFFFu) == 0x00e0u)) return parApto((0x1dc8u << 16) | 0x00e0u);
    return parApto(chave);
}

// Mesmas contas do trecho "perto" de familia5Pular (V80da/V80dq/V80dy), sem o aprendizado do fim (nao ha laco da VU1).
bool familia5AptoSemVu1(const Familia5Lote &l) {
    const bool recorteCobre = l.guarda && familia5RecorteCpu() && familia5RecorteDestino(l.destino) && !familia5RecortePlaca();
    if (recorteCobre) return true;
    const float *c = l.constantes;
    int32_t modo4[4];
    std::memcpy(modo4, c + 28, 16);
    // V80oq (8k): o que nao muda entre vertices sai do laco (mesmas contas por vertice, na mesma ordem)
    const bool inteiraOq = (modo4[0] & 1) != 0;
    const bool checaGuardaOq = l.guarda && !familia5RecortePlaca() && !(familia5RecorteCpu() && familia5RecorteDestino(l.destino));
    const double cm[16] = {c[0], c[1], c[2], c[3], c[4], c[5], c[6], c[7], c[8], c[9], c[10], c[11], c[12], c[13], c[14], c[15]};
    const uint8_t *cru = l.crus.data();
    uint32_t v = 0;
    { // V80ou (8k): 2 vertices por vez em SSE2 (double), as MESMAS operacoes IEEE da versao de 1 vertice abaixo, na mesma ordem
      // (sem FMA); comparacoes ordenadas (NaN da falso, como no escalar). Conferido em verificacoes_v80/V80ou_apto_sse2/.
        const __m128d k16 = _mm_set1_pd(16.0), zero = _mm_setzero_pd(), lim = _mm_set1_pd(65535.0), c2048 = _mm_set1_pd(2048.0);
        const __m128d c1000 = _mm_set1_pd(1000.0), c10001 = _mm_set1_pd(1000.1), absm = _mm_castsi128_pd(_mm_set1_epi64x(0x7FFFFFFFFFFFFFFFll));
        const __m128d m0 = _mm_set1_pd(cm[0]), m1 = _mm_set1_pd(cm[1]), m3 = _mm_set1_pd(cm[3]), m4 = _mm_set1_pd(cm[4]), m5 = _mm_set1_pd(cm[5]);
        const __m128d m7 = _mm_set1_pd(cm[7]), m8 = _mm_set1_pd(cm[8]), m9 = _mm_set1_pd(cm[9]), m11 = _mm_set1_pd(cm[11]);
        const __m128d m12 = _mm_set1_pd(cm[12]), m13 = _mm_set1_pd(cm[13]), m15 = _mm_set1_pd(cm[15]);
        for (; v + 2u <= l.vertices; v += 2u, cru += 96u) {
            __m128d P[3];
            for (int k = 0; k < 3; ++k) {
                int32_t a, b; std::memcpy(&a, cru + 4 * k, 4); std::memcpy(&b, cru + 48 + 4 * k, 4);
                if (inteiraOq) P[k] = _mm_div_pd(_mm_set_pd(double(b), double(a)), k16);
                else { float fa, fb; std::memcpy(&fa, &a, 4); std::memcpy(&fb, &b, 4); P[k] = _mm_set_pd(double(fb), double(fa)); }
            }
            const __m128d w = _mm_add_pd(_mm_add_pd(_mm_add_pd(_mm_mul_pd(m3, P[0]), _mm_mul_pd(m7, P[1])), _mm_mul_pd(m11, P[2])), m15);
            if (_mm_movemask_pd(_mm_cmpgt_pd(w, zero)) != 3) return false;
            const __m128d c0 = _mm_add_pd(_mm_add_pd(_mm_add_pd(_mm_mul_pd(m0, P[0]), _mm_mul_pd(m4, P[1])), _mm_mul_pd(m8, P[2])), m12);
            const __m128d c1 = _mm_add_pd(_mm_add_pd(_mm_add_pd(_mm_mul_pd(m1, P[0]), _mm_mul_pd(m5, P[1])), _mm_mul_pd(m9, P[2])), m13);
            const __m128d X = _mm_mul_pd(_mm_div_pd(c0, w), k16), Y = _mm_mul_pd(_mm_div_pd(c1, w), k16);
            const __m128d ok = _mm_and_pd(_mm_and_pd(_mm_cmpge_pd(X, zero), _mm_cmple_pd(X, lim)), _mm_and_pd(_mm_cmpge_pd(Y, zero), _mm_cmple_pd(Y, lim)));
            if (_mm_movemask_pd(ok) != 3) return false;
            if (checaGuardaOq) {
                const __m128d fx = _mm_cmpgt_pd(_mm_and_pd(_mm_sub_pd(_mm_div_pd(X, k16), c2048), absm), c1000);
                const __m128d fy = _mm_cmpgt_pd(_mm_and_pd(_mm_sub_pd(_mm_div_pd(Y, k16), c2048), absm), c1000);
                const __m128d fw = _mm_cmpgt_pd(_mm_and_pd(_mm_sub_pd(c10001, w), absm), c1000);
                if (_mm_movemask_pd(_mm_or_pd(_mm_or_pd(fx, fy), fw)) != 0) return false;
            }
        }
    }
    for (; v < l.vertices; ++v, cru += 48u) {
        int32_t qi[3];
        std::memcpy(qi, cru, 12);
        double pp[3];
        for (int k = 0; k < 3; ++k) {
            if (inteiraOq) pp[k] = double(qi[k]) / 16.0;
            else { float fl; std::memcpy(&fl, &qi[k], 4); pp[k] = fl; }
        }
        const double w = cm[3] * pp[0] + cm[7] * pp[1] + cm[11] * pp[2] + cm[15];
        if (!(w > 0.0)) return false;
        const double c0 = cm[0] * pp[0] + cm[4] * pp[1] + cm[8] * pp[2] + cm[12];
        const double c1 = cm[1] * pp[0] + cm[5] * pp[1] + cm[9] * pp[2] + cm[13];
        const double X = c0 / w * 16.0, Y = c1 / w * 16.0;
        if (!(X >= 0.0 && X <= 65535.0 && Y >= 0.0 && Y <= 65535.0)) return false;
        if (checaGuardaOq && px21ForaGuarda(X / 16.0, Y / 16.0, w)) return false;
    }
    return true;
}

// PX21 V80nv (8h-2, VU1 fora): mesma conta por vertice do familia5AptoSemVu1; o vertice ruim e os 2 seguintes (os triangulos da tira
// que o usam) recebem ADC (bit 0x8000 do z do QW de UV, como a VU1 marca) e nao fecham triangulo. Usado no lugar de mandar a parte a VU1.
uint32_t familia5MarcarForaSemVu1(Familia5Lote &l) {
    const float *c = l.constantes;
    int32_t modo4[4];
    std::memcpy(modo4, c + 28, 16);
    std::vector<uint8_t> ruim(l.vertices, 0u);
    uint32_t n = 0;
    for (uint32_t v = 0; v < l.vertices; ++v) {
        int32_t qi[3];
        std::memcpy(qi, l.crus.data() + 48u * v, 12);
        double pp[3];
        for (int k = 0; k < 3; ++k) {
            if (modo4[0] & 1) pp[k] = double(qi[k]) / 16.0;
            else { float fl; std::memcpy(&fl, &qi[k], 4); pp[k] = fl; }
        }
        double clip[4];
        for (int k = 0; k < 4; ++k) clip[k] = c[k] * pp[0] + c[4 + k] * pp[1] + c[8 + k] * pp[2] + c[12 + k];
        bool mau = !(clip[3] > 0.0);
        if (!mau) {
            const double X = clip[0] / clip[3] * 16.0, Y = clip[1] / clip[3] * 16.0;
            mau = !(X >= 0.0 && X <= 65535.0 && Y >= 0.0 && Y <= 65535.0) ||
                  (l.guarda && !familia5RecortePlaca() && !(familia5RecorteCpu() && familia5RecorteDestino(l.destino)) && px21ForaGuarda(X / 16.0, Y / 16.0, clip[3]));
        }
        if (mau) { ruim[v] = 1u; ++n; }
    }
    if (!n) return 0u;
    for (uint32_t v = 0; v < l.vertices; ++v) {
        if (!(ruim[v] || (v >= 1u && ruim[v - 1u]) || (v >= 2u && ruim[v - 2u]))) continue;
        int32_t marcas; std::memcpy(&marcas, l.crus.data() + 48u * v + 16u + 8u, 4);
        marcas |= 0x8000; std::memcpy(l.crus.escrever() + 48u * v + 16u + 8u, &marcas, 4);
    }
    return n;
}

namespace {
// Conferencia EE x VU1 (PX21_5F_CENARIO=2). Chave = malha (posicao e UV xyz de cada vertice, os campos que o UNPACK
// sempre escreve); o resto do lote e comparado campo a campo.
struct LoteEeRef {
    uint64_t tagLo = 0, tagHi = 0, hAtr = 0;
    uint32_t c[32] = {};
    uint32_t preparo = 0, rotina = 0, despacho = 0, destino = 0, alfaModo = 0, luzModo = 0, vertices = 0;
    bool posInteira = false, iluminado = false, descartaCostas = false, costasInvertidas = false, guarda = false;
};
std::mutex g_mxEe;
// V80fv: fila por malha (o EE monta o quadro seguinte antes de a VU1 desenhar o atual; a mesma malha se repete no
// quadro): a VU1 compara com o lote mais antigo ainda nao conferido daquela malha, na ordem.
std::unordered_map<uint64_t, std::deque<LoteEeRef>> g_ee;
size_t g_eeTotal = 0;
struct ConfEe { uint64_t ex[6] = {}; uint64_t matrizGrande = 0; uint64_t igual = 0, tag = 0, matriz = 0, alfa = 0, luz = 0, modo = 0, rotina = 0; } g_confEe;
uint64_t g_confEeVistos = 0;

uint64_t hashChaveMalha(const Familia5Lote &l) {
    uint64_t h = 1469598103934665603ull ^ l.vertices;
    for (uint32_t v = 0; v < l.vertices; ++v)
        for (uint32_t q = 0; q < 2u; ++q)
            for (uint32_t k = 0; k < 3u; ++k) {
                uint32_t w; std::memcpy(&w, l.crus.data() + 48u * v + 16u * q + 4u * k, 4);
                h = (h ^ w) * 1099511628211ull;
            }
    return h;
}
uint64_t hashAtributo(const Familia5Lote &l) {
    uint64_t h = 1469598103934665603ull;
    const uint32_t n = l.iluminado ? 3u : 4u; // normal V3-8: o 4o campo e resto; cor V4-8: os 4 escritos
    for (uint32_t v = 0; v < l.vertices; ++v)
        for (uint32_t k = 0; k < n; ++k) {
            uint32_t w; std::memcpy(&w, l.crus.data() + 48u * v + 32u + 4u * k, 4);
            h = (h ^ w) * 1099511628211ull;
        }
    return h;
}
LoteEeRef refDe(const Familia5Lote &l) {
    LoteEeRef r;
    r.tagLo = l.tagLo; r.tagHi = l.tagHi; r.hAtr = hashAtributo(l);
    std::memcpy(r.c, l.constantes, sizeof r.c);
    r.preparo = l.preparo; r.rotina = l.rotina; r.despacho = l.despacho; r.destino = l.destino;
    r.alfaModo = l.alfaModo; r.luzModo = l.luzModo; r.vertices = l.vertices;
    r.posInteira = l.posInteira; r.iluminado = l.iluminado; r.descartaCostas = l.descartaCostas;
    r.costasInvertidas = l.costasInvertidas; r.guarda = l.guarda;
    return r;
}
}

void familia5GuardarEe(const Familia5Lote &l) {
    const uint64_t k = hashChaveMalha(l) ^ (uint64_t(l.preparo) * 0x9E3779B97F4A7C15ull); // V80fy: malha + preparo
    std::lock_guard<std::mutex> lk(g_mxEe);
    if (g_eeTotal > 262144u) { g_ee.clear(); g_eeTotal = 0; }
    auto &fila = g_ee[k];
    if (fila.size() >= 64u) { fila.pop_front(); --g_eeTotal;  }
    fila.push_back(refDe(l));
    ++g_eeTotal;
}

namespace {
// V80fx: maior diferenca em ULP (passos do float) entre e[i] e v[i], i em [de, de+n)
uint32_t maxUlpDe(const uint32_t *e, const uint32_t *v, int de, int n) {
    uint32_t mx = 0;
    for (int i = de; i < de + n; ++i) {
        const int64_t a = int32_t(e[i]), b = int32_t(v[i]);
        const int64_t ia = a < 0 ? int64_t(INT32_MIN) - a : a, ib = b < 0 ? int64_t(INT32_MIN) - b : b;
        const uint64_t d = uint64_t(ia > ib ? ia - ib : ib - ia);
        if (d > mx) mx = d > 0xFFFFFFFFull ? 0xFFFFFFFFu : uint32_t(d);
    }
    return mx;
}
void exemplo(int cat, const char *nome, const LoteEeRef &e, const LoteEeRef &v, uint32_t ulp) {
    if (g_confEe.ex[cat]++ >= 6u) return;
    char b[900];
    int n = std::snprintf(b, sizeof b, "[PX21-5F-CENARIO-V80fx] exemplo %s: ulp=%u ee %04x/%04x desp=%x dest=%x alfa=%u luz=%u pi=%d il=%d dc=%d ci=%d g=%d c=",
                          nome, ulp, e.preparo, e.rotina, e.despacho, e.destino, e.alfaModo, e.luzModo, e.posInteira, e.iluminado, e.descartaCostas, e.costasInvertidas, e.guarda);
    for (int i = 16; i < 32 && n < 860; ++i) n += std::snprintf(b + n, sizeof b - n, "%08x%s", e.c[i], i == 31 ? "" : ",");
    n += std::snprintf(b + n, sizeof b - n, " | vu %04x/%04x desp=%x dest=%x alfa=%u luz=%u pi=%d il=%d dc=%d ci=%d g=%d c=",
                       v.preparo, v.rotina, v.despacho, v.destino, v.alfaModo, v.luzModo, v.posInteira, v.iluminado, v.descartaCostas, v.costasInvertidas, v.guarda);
    for (int i = 16; i < 32 && n < 890; ++i) n += std::snprintf(b + n, sizeof b - n, "%08x%s", v.c[i], i == 31 ? "\n" : ",");
    if (n >= 890) { b[sizeof b - 2] = '\n'; b[sizeof b - 1] = 0; }
    std::fputs(b, stderr);
}
}

void familia5ConfereEe(const Familia5Lote &vu) {
    const uint64_t k = hashChaveMalha(vu) ^ (uint64_t(vu.preparo) * 0x9E3779B97F4A7C15ull); // V80fy: malha + preparo
    std::lock_guard<std::mutex> lk(g_mxEe);
    auto it = g_ee.find(k);
    if (it != g_ee.end() && !it->second.empty()) {
        const LoteEeRef e = it->second.front(), v = refDe(vu);
        it->second.pop_front();
        --g_eeTotal;
        if (it->second.empty()) g_ee.erase(it);
        bool ok = true; // tolerancia: so matriz/luz diferentes, ate 64 ULP
        if (e.tagLo != v.tagLo || e.tagHi != v.tagHi) { ++g_confEe.tag; ok = false;  }
        if (std::memcmp(e.c, v.c, 16u * 4u)) {
            ++g_confEe.matriz; ok = false;
            // V80fv: tamanho da diferenca (em ULP: passos do float) - arredondamento do preparo em C++ ou matriz de outro quadro
            uint32_t maxUlp = 0;
            for (int i = 0; i < 16; ++i) {
                const int64_t a = int32_t(e.c[i]), b = int32_t(v.c[i]);
                const int64_t ia = a < 0 ? int64_t(INT32_MIN) - a : a, ib = b < 0 ? int64_t(INT32_MIN) - b : b;
                const uint64_t d = uint64_t(ia > ib ? ia - ib : ib - ia);
                if (d > maxUlp) maxUlp = d > 0xFFFFFFFFull ? 0xFFFFFFFFu : uint32_t(d);
            }
            if (maxUlp > 64u) { exemplo(0, "matriz>64ulp", e, v, maxUlp); }
            if (g_confEe.matriz <= 12u) {
                char b[640]; int n = std::snprintf(b, sizeof b, "[PX21-5F-CENARIO-V80fv] matriz difere %04x/%04x maxUlp=%u ee=", e.preparo, e.rotina, maxUlp);
                for (int i = 0; i < 16 && n < 560; ++i) n += std::snprintf(b + n, sizeof b - n, "%08x%s", e.c[i], i == 15 ? " vu=" : ",");
                for (int i = 0; i < 16 && n < 630; ++i) n += std::snprintf(b + n, sizeof b - n, "%08x%s", v.c[i], i == 15 ? "\n" : ",");
                std::fputs(b, stderr);
            }
        }
        if (e.c[19] != v.c[19]) { ++g_confEe.alfa; ok = false;  exemplo(1, "alfa", e, v, 0); }
        if (v.iluminado && (std::memcmp(e.c + 16, v.c + 16, 3u * 4u) || std::memcmp(e.c + 20, v.c + 20, 8u * 4u))) { // V80fs: luz (so nos iluminados)
            ++g_confEe.luz; ok = false;
            const uint32_t u = std::max(maxUlpDe(e.c, v.c, 16, 3), maxUlpDe(e.c, v.c, 20, 8));
            if (u > 64u) { exemplo(2, "luz>64ulp", e, v, u); }
        }
        if (std::memcmp(e.c + 28, v.c + 28, 16u)) { ++g_confEe.modo; ok = false;  exemplo(3, "modo", e, v, 0); }
        if (e.hAtr != v.hAtr) {  ok = false;  }
        if (e.preparo != v.preparo || e.rotina != v.rotina) { ++g_confEe.rotina; ok = false;  exemplo(4, "rotina", e, v, 0); }
        if (e.despacho != v.despacho || e.destino != v.destino || e.alfaModo != v.alfaModo || e.luzModo != v.luzModo ||
            e.posInteira != v.posInteira || e.iluminado != v.iluminado || e.descartaCostas != v.descartaCostas ||
            e.costasInvertidas != v.costasInvertidas || e.guarda != v.guarda) {  ok = false;  exemplo(5, "regras", e, v, 0); }
        if (ok) ++g_confEe.igual;
    }
    ++g_confEeVistos;
}

} // namespace px21render
