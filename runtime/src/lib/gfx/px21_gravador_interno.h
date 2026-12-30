#pragma once
// PX21 V81y: por dentro do gravador, o que os quatro arquivos dele usam (px21_gravador, _texturas, _desenho, _tela).
// PX21 V80py (etapa 9b, passo b): GRAVADOR DE DESENHOS sobre a px21rhi (ver px21_gravador.h).
// Fontes dos shaders: as MESMAS contas do GS/F5 (fontesGsV80pu), escritas no dialeto da px21rhi (GLSL 450 estilo Vulkan: tabela de
// texturas, registros de desenho, constantes empurradas); cada backend compila esse dialeto para a sua API.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/reescrita/px21_ritmo_quadros.h" // V80zm
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/reescrita/px21_memoria.h" // PX21 V80wc
#include "runtime/gfx/px21_gravador.h"
#include "runtime/gfx/px21_preparo_base.h" // PX21 V80xk: variantes e pipelines conhecidos
#include <set>
#include "gs/PX21_ordered_jobs_v19.h" // V80qa: thread de gravacao (fila ordenada)
#include "runtime/reescrita/px21_menu.h" // V80qw
namespace px21menu { void placaMedida(float msCamada); } // V80zzw (px21_menu.cpp)
#include "runtime/reescrita/px21_janela.h" // V80ro: tamanho da saida (FSR 1)
#include "runtime/gfx/px21_fsr1.h"         // V80ro
#include "runtime/gfx/px21_suaviza.h"      // V80xl
#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <condition_variable>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <mutex>
#include <regex>
#include <filesystem> // V80yk
#include <sstream> // V80yk
#include <unordered_map>
#include <unordered_set>
#include <fstream>
#include <thread>

namespace px21rhi { std::unique_ptr<Dispositivo> criarVulkan(std::string &motivo, bool comJanela); std::unique_ptr<Dispositivo> criarOpenGL(std::string &motivo);
#if defined(_WIN32)
std::unique_ptr<Dispositivo> criarD3D11(std::string &motivo); // V80qm (so no Windows)
std::unique_ptr<Dispositivo> criarD3D12(std::string &motivo); // V80qo (so no Windows)
#endif
#if defined(__APPLE__)
std::unique_ptr<Dispositivo> criarMetal(std::string &motivo); // V80qt (so no Mac/iOS)
#endif
}
namespace px21gfx {
void fontesGsV80pu(uint64_t bits, std::string &vs, std::string &fs, std::string &gs);
namespace rhi = px21rhi;

inline namespace gravador { // pecas so do gravador (um guardado so para todos os arquivos dele)
constexpr uint64_t kSemRecorte = 1ull << 57, kFatorNoAlfa = 1ull << 56, kSemFator = 1ull << 55; // V81w: placas sem estes recursos (celulares)
constexpr uint64_t kF5Multi = 1ull << 62, kF5Nativo = 1ull << 61, kF5Contorno = 1ull << 60, kSemCel = 1ull << 59 /* V80zzv */, kRepeteHw = 1ull << 58 /* V80zzw */; // V80yb: casca do contorno dos personagens
// V80yb: espessura do contorno dos personagens em pixels do PS2 (0 = desligado). Por enquanto so para o estudo: PX21_CONTORNO_PERS.
inline float contornoPersonagens() { return 0.0f; }

// registro de desenho do GS (std430; mesmo layout do struct DesenhoGs dos shaders)
struct DesenhoGs {
    int32_t region[4], palInfo[4], clutInfo[4];
    float fogColor[3]; float aref; float texa[3]; float fix;
    float posScale[2], texDim[2], texOffset[2]; int32_t texSize[2];
    float posOffset, texelScale; int32_t zeroToOne, linear;
    float pointSize; float cel; /* V80xw */ float escY[2]; /* V80xj: texelScale e posOffset do eixo y */ int32_t offset[2], srcSize[2];
};
static_assert(sizeof(DesenhoGs) == 160, "DesenhoGs = 160 bytes (std430)");
struct PcGs { uint32_t desenho; }; // depois dos 16 bytes dos indices de textura (contrato da px21rhi)

// ---------------------------------------------------------------------------------------------------------------------
// TRADUCAO para o dialeto da px21rhi
inline const char *const kCabecalhoGs =
    "struct DesenhoGs { ivec4 uRegion; ivec4 uPalInfo; ivec4 uClutInfo; vec3 uFogColor; float uAref; vec3 uTexa; float uFix;\n"
    "  vec2 uPosScale; vec2 uTexDim; vec2 uTexOffset; ivec2 uTexSize; float uPosOffset; float uTexelScale; int uZeroToOne; int uLinear;\n"
    "  float uPointSize; float uCel; vec2 uEscY; ivec2 uOffset; ivec2 uSrcSize; };\n"
    "PX21_LAYOUT_ARMAZ(1) PX21_ARMAZ_SO_LEITURA DesenhosGs { DesenhoGs gDes[PX21_N_DESENHOS]; };\n"
    "PX21_LAYOUT_CONSTANTES uniform PcPx21 { uvec4 px21Tex; uint desenho; } pc;\n"
    "#define uTex PX21_TEXTURA(0)\n#define uSrc PX21_TEXTURA(0)\n#define uPal PX21_TEXTURA(1)\n";
inline const char *const kCampos[] = {"uRegion", "uPalInfo", "uClutInfo", "uFogColor", "uAref", "uTexa", "uFix", "uPosScale", "uTexDim", "uTexOffset", "uTexSize",
                         "uPosOffset", "uTexelScale", "uZeroToOne", "uLinear", "uPointSize", "uCel", "uEscY", "uOffset", "uSrcSize"};
// V80qb: varyings EMPACOTADOS (local*4 + componente): os escalares ocupam as sobras das posicoes vizinhas com o mesmo tipo e a mesma
// interpolacao. 14 posicoes (o geometry shader garante 16; antes eram 18 e a variante com luz por pixel + recorte nativo passava).
inline int localVarying(const std::string &nome0) {
    static const std::map<std::string, int> t = {{"Color", 0}, {"Tex", 4}, {"Fog", 7}, {"Atras", 8}, {"Ww", 9}, {"ColorW", 12}, {"Clip", 16},
        {"Nrm", 20}, {"NrmLen", 23}, {"Lz0", 24}, {"Lc0", 28}, {"Lz1", 32}, {"Lc1", 36}, {"Lz2", 40}, {"Lc2", 44}, {"Amb", 48}, {"Soma", 52}, {"Lit", 55}};
    std::string n = nome0;
    if (n.rfind("vs", 0) == 0 && n.size() > 2 && std::isupper((unsigned char)n[2])) n = n.substr(2);
    else if (n.size() > 1 && n[0] == 'v' && std::isupper((unsigned char)n[1])) n = n.substr(1);
    else return -1;
    auto it = t.find(n); return it == t.end() ? -1 : it->second;
}
// troca cada casamento de 're' pelo que 'f' devolver ("" = erro, com a mensagem em 'erro')
template <class F> bool trocar(std::string &s, const std::regex &re, F f, std::string &erro) {
    std::string out; size_t pos = 0;
    for (std::sregex_iterator it(s.begin(), s.end(), re), fim; it != fim; ++it) {
        std::string novo; if (!f(*it, novo, erro)) return false;
        out += s.substr(pos, size_t(it->position()) - pos) + novo; pos = size_t(it->position() + it->length());
    }
    s = out + s.substr(pos); return true;
}
inline bool varyings(std::string &s, int estagio, std::string &erro) {
    static const std::regex rQ(R"(;[ \t]+((?:flat|noperspective|in|out)[ \t]))"); s = std::regex_replace(s, rQ, ";\n$1"); // V80yk: static
    static const std::regex r(R"((^|[;\n{}])([ \t]*)((?:flat[ \t]+|noperspective[ \t]+)?)(in|out)[ \t]+(\w+)[ \t]+(\w+)(\[\])?[ \t]*;)");
    return trocar(s, r, [&](const std::smatch &m, std::string &novo, std::string &e) {
        const std::string io = m[4], nome = m[6];
        if (estagio == 0 && io == "in") { novo = m.str(); return true; }
        int loc = (estagio == 1 && io == "out") ? 0 : localVarying(nome); // saida de cor do pixel sem layout = alvo 0
        if (loc < 0) { e = "variavel entre estagios sem location: " + nome; return false; }
        const std::string lay = (estagio == 1 && io == "out") ? "layout(location = 0) " : // V80qc: posicao pela macro do backend (o GL casa pelo nome)
                                "PX21_VARYING(" + std::to_string(loc / 4) + ", " + std::to_string(loc % 4) + ") ";
        novo = m.str(1) + m.str(2) + lay + m.str(3) + io + " " + m.str(5) + " " + nome + m.str(7) + ";";
        return true;
    }, erro);
}
// shaders do GS e dos F5 (estagio: 0 vertice, 1 pixel, 2 geometria)
inline std::string paraRhiGsCru(const std::string &src, int estagio, std::string &erro) { // V80yk: a conversao em si (ver paraRhiGs)
    const std::string ver = "#version 430 core\n";
    if (src.rfind(ver, 0) != 0) { erro = "fonte sem #version 430 core"; return {}; }
    std::string s = src.substr(ver.size());
    std::string macros;
    for (const char *c : kCampos) macros += std::string("#define ") + c + " gDes[pc.desenho]." + c + "\n";
    static const std::regex rU(R"(\n[ \t]*uniform[ \t]+(int|float|vec2|vec3|vec4|ivec2|ivec3|ivec4)[ \t]+(\w+)[ \t]*;)");
    if (!trocar(s, rU, [](const std::smatch &m, std::string &novo, std::string &e) {
            const std::string n = m[2]; for (const char *c : kCampos) if (n == c) { novo = "\n"; return true; }
            e = "uniforme solta desconhecida: " + n; return false; }, erro)) return {};
    static const std::regex rT(R"(\buniform[ \t]+sampler2D[ \t]+(\w+)[ \t]*;)");
    if (!trocar(s, rT, [](const std::smatch &m, std::string &novo, std::string &e) {
            const std::string n = m[1];
            if (n != "uTex" && n != "uSrc" && n != "uPal") { e = "textura desconhecida: " + n; return false; }
            novo = "\n"; return true; }, erro)) return {}; // (o cabecalho ja liga uTex/uSrc ao slot 0 e uPal ao slot 1)
    static const std::regex rB(R"(layout\((std140|std430),[ \t]*binding[ \t]*=[ \t]*(\d+)\))");
    if (!trocar(s, rB, [](const std::smatch &m, std::string &novo, std::string &e) {
            const int b = std::stoi(m.str(2));
            if (b == 1 && m.str(1) == "std140") novo = "PX21_LAYOUT_BLOCO";        // Familia5Conv -> bloco de constantes do lote
            else if (b == 2 && m.str(1) == "std430") novo = "PX21_LAYOUT_ARMAZ(2)"; // Familia5Lotes
            else { e = "bloco com binding " + m.str(2) + " sem lugar na px21rhi (o F5 so usa o caminho em lote)"; return false; }
            return true; }, erro)) return {};
    static const std::regex rL(R"(layout\(location[ \t]*=[ \t]*3\)[ \t]*in[ \t]+int[ \t]+aLote[ \t]*;)"); s = std::regex_replace(s, rL, "#define aLote PX21_INSTANCIA"); // V80yk
    static const std::regex rF(R"(readonly[ \t]+buffer[ \t]+Familia5Lotes[ \t]*\{[ \t]*Familia5Lote[ \t]+gLotes\[\][ \t]*;[ \t]*\})"); // V80yk
    s = std::regex_replace(s, rF,
                           "PX21_ARMAZ_SO_LEITURA Familia5Lotes { Familia5Lote gLotes[PX21_N_LOTES]; }"); // V80qp: o OpenGL 3.3 usa bloco uniforme
    static const std::regex rC(R"(layout\(location[ \t]*=[ \t]*1\)[ \t]*in[ \t]+vec4[ \t]+aColor[ \t]*;)"); // V80yk
    s = std::regex_replace(s, rC,
                           "layout(location = 1) in uvec4 aColorU;\n#define aColor vec4(aColorU)"); // cor em bytes inteiros (sem formato "scaled")
    if (!varyings(s, estagio, erro)) return {};
    { static const std::regex rV(R"(\bgl_VertexID\b)"); s = std::regex_replace(s, rV, "PX21_VERTICE"); } // V80yk
    if (estagio == 0 && s.find("out gl_PerVertex") == std::string::npos) {
        const size_t m = s.find("void main() {"); if (m != std::string::npos) s.insert(m + 13, "\n    gl_PointSize = uPointSize;");
    }
    return std::string(kCabecalhoGs) + macros + s;
}
// shaders dos passes nativos (brilho): bloco de constantes no slot 0, texturas em layout(binding = K)
inline std::string paraRhiNativoCru(const std::string &src, int estagio, std::string &erro) { // V80yk
    const std::string ver = "#version 430 core\n";
    if (src.rfind(ver, 0) != 0) { erro = "fonte nativa sem #version 430 core"; return {}; }
    std::string s = src.substr(ver.size());
    static const std::regex rB(R"(layout\(std140,[ \t]*binding[ \t]*=[ \t]*(\d+)\)[ \t]*uniform)");
    if (!trocar(s, rB, [](const std::smatch &m, std::string &novo, std::string &e) {
            if (m.str(1) != "0") { e = "nativo: so o bloco de constantes do slot 0"; return false; }
            novo = "PX21_LAYOUT_BLOCO uniform"; return true; }, erro)) return {};
    static const std::regex rT(R"(layout\(binding[ \t]*=[ \t]*(\d)\)[ \t]*uniform[ \t]+sampler2D[ \t]+(\w+)[ \t]*;)");
    if (!trocar(s, rT, [](const std::smatch &m, std::string &novo, std::string &) {
            novo = "#define " + m.str(2) + " PX21_TEXTURA(" + m.str(1) + ")"; return true; }, erro)) return {};
    if (!varyings(s, estagio, erro)) return {};
    { static const std::regex rV(R"(\bgl_VertexID\b)"); s = std::regex_replace(s, rV, "PX21_VERTICE"); } // V80yk
    return "PX21_LAYOUT_CONSTANTES uniform PcPx21 { uvec4 px21Tex; } pc;\n" + s;
}

// PX21 V80yk: o texto convertido de cada shader fica na cache (cache/rhi_txt/<chave>.glsl). Na 2a abertura em diante o std::regex
// (63-75 ms de CPU nos 1os segundos, medido na V80yh) nao roda. A chave leva o fonte, o estagio, o tipo e a versao da conversao;
// erro nao e guardado. PX21_SHADER_TXT_CACHE=0 desliga. Portavel (so std::filesystem).
template <class F> std::string convertidoGuardado(const std::string &src, int estagio, char tipo, std::string &erro, F converter) {
    uint64_t h = 1469598103934665603ull; auto mis = [&h](unsigned char c) { h ^= c; h *= 1099511628211ull; };
    for (const char c : std::string("V80yk")) mis((unsigned char)c);
    mis((unsigned char)tipo); mis((unsigned char)estagio); for (const char c : src) mis((unsigned char)c);
    static std::mutex mx; static std::unordered_map<uint64_t, std::string> memo;
    { std::lock_guard<std::mutex> g(mx); auto it = memo.find(h); if (it != memo.end()) return it->second; }
    char nome[64]; std::snprintf(nome, sizeof nome, "rhi_txt/%016llx.glsl", (unsigned long long)h);
    const std::string arq = px21pastas::noCache(nome);
    std::string r;
    if (std::ifstream f(arq, std::ios::binary); f) { std::ostringstream o; o << f.rdbuf(); r = o.str(); }
    if (r.empty()) {
        r = converter(src, estagio, erro); if (r.empty()) return r;
        std::error_code ec; std::filesystem::create_directories(std::filesystem::path(arq).parent_path(), ec);
        const std::string tmp = arq + ".tmp";
        if (std::ofstream f(tmp, std::ios::binary); f) { f << r; f.close(); std::filesystem::rename(tmp, arq, ec); }
    }
    std::lock_guard<std::mutex> g(mx); memo.emplace(h, r); return r;
}
inline std::string paraRhiGs(const std::string &src, int estagio, std::string &erro) { return convertidoGuardado(src, estagio, 'g', erro, paraRhiGsCru); }
inline std::string paraRhiNativo(const std::string &src, int estagio, std::string &erro) { return convertidoGuardado(src, estagio, 'n', erro, paraRhiNativoCru); }

// V80qc: lista das variantes vistas (para preparar na abertura do proximo jogo)
inline std::string arqVariantes() { return px21pastas::noCache("gs_variantes_rhi.txt"); } // V80wg
inline std::vector<uint64_t> lerVariantes() {
    std::vector<uint64_t> v; std::string l;
    std::ifstream f(arqVariantes());
    while (std::getline(f, l)) if (!l.empty()) v.push_back(std::strtoull(l.c_str(), nullptr, 16));
    if (v.empty()) { // primeira vez: a lista do OpenGL antigo (F5 = caminho em lote)
        std::ifstream g(px21pastas::noCache("gs_shaders_v80aq.txt")); // V80wg
        while (std::getline(g, l)) if (!l.empty()) { uint64_t b = std::strtoull(l.c_str(), nullptr, 16); if (b & shader::FAMILIA5) b |= kF5Multi; v.push_back(b); }
    }
    std::sort(v.begin(), v.end()); v.erase(std::unique(v.begin(), v.end()), v.end());
    return v;
}
inline rhi::Fator fator(BlendFactor f) {
    switch (f) {
    case BlendFactor::Zero: return rhi::Fator::Zero; case BlendFactor::One: return rhi::Fator::Um;
    case BlendFactor::Src1Alpha: return rhi::Fator::Alfa1Fonte; case BlendFactor::InvSrc1Alpha: return rhi::Fator::UmMenosAlfa1Fonte;
    case BlendFactor::DstAlpha: return rhi::Fator::AlfaDestino; case BlendFactor::InvDstAlpha: return rhi::Fator::UmMenosAlfaDestino;
    }
    return rhi::Fator::Um;
}
inline rhi::Fator fatorN(BlendDesc::Factor f) {
    switch (f) {
    case BlendDesc::Factor::Zero: return rhi::Fator::Zero; case BlendDesc::Factor::One: return rhi::Fator::Um;
    case BlendDesc::Factor::SrcAlpha: return rhi::Fator::AlfaFonte; case BlendDesc::Factor::InvSrcAlpha: return rhi::Fator::UmMenosAlfaFonte;
    case BlendDesc::Factor::DstAlpha: return rhi::Fator::AlfaDestino; case BlendDesc::Factor::InvDstAlpha: return rhi::Fator::UmMenosAlfaDestino;
    case BlendDesc::Factor::SrcColor: return rhi::Fator::CorFonte; case BlendDesc::Factor::DstColor: return rhi::Fator::CorDestino;
    case BlendDesc::Factor::InvSrcColor: case BlendDesc::Factor::InvDstColor: return rhi::Fator::Um; // (nao usados pelo jogo)
    }
    return rhi::Fator::Um;
}
inline rhi::Operacao operacao(BlendOp o) { return o == BlendOp::Add ? rhi::Operacao::Soma : o == BlendOp::Subtract ? rhi::Operacao::Subtrai : rhi::Operacao::SubtraiInverso; }
inline rhi::Comparacao comparacao(DepthFunc f) {
    switch (f) { case DepthFunc::Never: return rhi::Comparacao::Nunca; case DepthFunc::Always: return rhi::Comparacao::Sempre; case DepthFunc::GEqual: return rhi::Comparacao::MaiorIgual;
                 case DepthFunc::Greater: return rhi::Comparacao::Maior; case DepthFunc::Less: return rhi::Comparacao::Menor; case DepthFunc::LEqual: return rhi::Comparacao::MenorIgual; }
    return rhi::Comparacao::Sempre;
}
inline rhi::Prim prim(Prim p) { return p == Prim::Triangles ? rhi::Prim::Triangulos : p == Prim::TriangleStrip ? rhi::Prim::Faixa : p == Prim::Lines ? rhi::Prim::Linhas : rhi::Prim::Pontos; }
inline rhi::Amostragem amostragem(bool linear, Wrap u, Wrap v) {
    return {linear ? rhi::Filtro::Linear : rhi::Filtro::Proximo, u == Wrap::Repeat ? rhi::Borda::Repete : rhi::Borda::Prende, v == Wrap::Repeat ? rhi::Borda::Repete : rhi::Borda::Prende};
}
inline uint64_t chaveMalha(const Familia5Draw &l) {
    uint64_t h = 1469598103934665603ull;
    // PX21 V80yf: 4 pistas independentes de 8 bytes (32 por passo) juntadas no fim: o laco em serie de 8 em 8 bytes
    // (cada passo esperando a multiplicacao anterior) custava ~0,66 ms por quadro na luta
    const auto mistura = [&h](const uint8_t *p, size_t n) {
        size_t i = 0;
        uint64_t a = h ^ 0x9E3779B97F4A7C15ull, b = h ^ 0xC2B2AE3D27D4EB4Full, c = h ^ 0x165667B19E3779F9ull, d = h ^ 0x27D4EB2F165667C5ull;
        for (; i + 32 <= n; i += 32) {
            uint64_t w[4]; std::memcpy(&w[0], p + i, 8); std::memcpy(&w[1], p + i + 8, 8); std::memcpy(&w[2], p + i + 16, 8); std::memcpy(&w[3], p + i + 24, 8); // V80yl: sem passar pela pilha
            a = (a ^ w[0]) * 1099511628211ull; a ^= a >> 29; b = (b ^ w[1]) * 1099511628211ull; b ^= b >> 29;
            c = (c ^ w[2]) * 1099511628211ull; c ^= c >> 29; d = (d ^ w[3]) * 1099511628211ull; d ^= d >> 29;
        }
        h = (((h ^ a) * 1099511628211ull ^ b) * 1099511628211ull ^ c) * 1099511628211ull ^ d;
        for (; i + 8 <= n; i += 8) { uint64_t w; std::memcpy(&w, p + i, 8); h = (h ^ w) * 1099511628211ull; h ^= h >> 29; }
        for (; i < n; ++i) h = (h ^ p[i]) * 1099511628211ull;
    };
    mistura(l.vertices.data(), l.vertices.size());
    mistura(reinterpret_cast<const uint8_t *>(l.indices.data()), l.indices.size() * 4u);
    return h ^ (uint64_t(l.vertices.size()) << 40) ^ l.indices.size();
}

// ---- V80qv: PIPELINES PREPARADOS NA ABERTURA. Cada estado de desenho usado vira uma chave guardada no disco
// (~/.cache/px21/gs_pipelines_rhi.bin); na abertura seguinte o pipeline de cada chave e criado em paralelo, antes da luta (antes eram
// criados na hora: 5 a 11 de uma vez davam travadas de ~50 ms).
struct ChaveGs { uint64_t bits; uint8_t blend, op, src, dst, prof, func, mask, prim, cor, depth, costas, pad[5];
                 bool operator<(const ChaveGs &o) const { return std::memcmp(this, &o, sizeof *this) < 0; } };
static_assert(sizeof(ChaveGs) == 24, "chave de 24 bytes (sem lixo de preenchimento)");
// PX21 V81w: o que a placa nao tem (escolhido uma vez, na abertura). PX21_SEM_DUPLA=1 e PX21_SEM_RECORTE=1 simulam no PC, para comparar as imagens.
struct FaltasV81w { bool dupla = false, recorte = false; };
inline FaltasV81w &faltaNaPlaca() { static FaltasV81w f; return f; }
inline bool usaFator1(const ChaveGs &k) {
    const auto e = [](uint8_t f) { return BlendFactor(f) == BlendFactor::Src1Alpha || BlendFactor(f) == BlendFactor::InvSrc1Alpha; };
    return k.blend && (e(k.src) || e(k.dst));
}
inline void ajustar(ChaveGs &k) { // a mesma chave, no caminho que esta placa aceita (chave ja ajustada fica igual)
    const FaltasV81w &f = faltaNaPlaca();
    if (f.recorte && (k.bits & shader::FAMILIA5) && !(k.bits & kF5Nativo)) k.bits |= kSemRecorte;
    if (!f.dupla || (k.bits & (kFatorNoAlfa | kSemFator))) return;
    if (usaFator1(k)) { k.bits |= kFatorNoAlfa; k.mask &= 7u; } else k.bits |= kSemFator; // a cor leva o fator no alfa; o alfa do GS vai na 2a passada
}
inline std::string arqPipelines() { return px21pastas::noCache("gs_pipelines_rhi.bin"); } // V80wg
inline std::array<std::string, 3> traduzirVariante(uint64_t bits, std::string &e) {
    std::string vs, fs, gs; fontesGsV80pu(bits, vs, fs, gs);
    std::array<std::string, 3> r{paraRhiGs(vs, 0, e), paraRhiGs(fs, 1, e), gs.empty() ? std::string() : paraRhiGs(gs, 2, e)};
    if (r[0].empty() || r[1].empty() || (!gs.empty() && r[2].empty())) r = {};
    return r;
}
inline rhi::PipelineGraficoDesc descGs(const ChaveGs &k, const std::array<std::string, 3> &f) {
    rhi::PipelineGraficoDesc g; g.nome = "gs";
    g.shaders.push_back({rhi::Estagio::Vertice, f[0], {}, "gs_v"});
    if (!f[2].empty()) g.shaders.push_back({rhi::Estagio::Geometria, f[2], {}, "gs_g"});
    g.shaders.push_back({rhi::Estagio::Pixel, f[1], {}, "gs_p"});
    if (k.bits & shader::FAMILIA5) {
        g.fluxos.push_back({48, false});
        for (uint8_t i = 0; i < 3; ++i) g.atributos.push_back({i, 0, rhi::FormatoAtributo::I32x4, uint16_t(16u * i)});
        g.limitaProfundidade = true; g.descartaCostas = k.costas;
    } else {
        g.fluxos.push_back({uint16_t(sizeof(Vertex)), false});
        g.atributos.push_back({0, 0, rhi::FormatoAtributo::F3, 0}); g.atributos.push_back({1, 0, rhi::FormatoAtributo::U8x4, 12});
        g.atributos.push_back({2, 0, rhi::FormatoAtributo::F3, 16}); g.atributos.push_back({3, 0, rhi::FormatoAtributo::F1, 28});
    }
    g.prim = prim(Prim(k.prim));
    if (k.blend) { g.mistura.liga = true; g.mistura.op = operacao(BlendOp(k.op)); g.mistura.src = fator(BlendFactor(k.src)); g.mistura.dst = fator(BlendFactor(k.dst));
                   if (k.bits & kFatorNoAlfa) for (rhi::Fator *x : {&g.mistura.src, &g.mistura.dst}) *x = *x == rhi::Fator::Alfa1Fonte ? rhi::Fator::AlfaFonte : *x == rhi::Fator::UmMenosAlfa1Fonte ? rhi::Fator::UmMenosAlfaFonte : *x; // V81w
                   g.mistura.opA = rhi::Operacao::Soma; g.mistura.srcA = rhi::Fator::Um; g.mistura.dstA = rhi::Fator::Zero; } // alfa do GS nao mistura
    g.mascaraCor = k.mask;
    const bool teste = k.prof & 1, escreve = (k.prof & 2) != 0;
    if (k.depth && (teste || escreve)) { g.testeProf = teste; g.escreveProf = escreve; g.comparaProf = comparacao(DepthFunc(k.func));
                                         if (!teste) { g.testeProf = true; g.comparaProf = rhi::Comparacao::Sempre; } }
    if (k.cor) g.formatosCor.push_back(rhi::Formato::RGBA8);
    g.temProfundidade = k.depth;
    return g;
}

inline std::function<void()> cronometrar(std::function<void()> f, const char *nome) {
    return f;
    return [g = std::move(f), nome] {
        const auto t0 = std::chrono::steady_clock::now(); g();
        
    };
}

// =====================================================================================================================
} // namespace gravador
struct Gravador::Pend { Pass pass; DrawCommand cmd; float conv[8] = {}; bool costas = false; std::vector<Familia5Draw> lotes; };
struct Gravador::Impl {
    using Pend = Gravador::Pend;
    rhi::Dispositivo &d;
    uint32_t S;
    std::mutex mx;
    struct Tex { uint32_t w = 1, h = 1; Format f = Format::RGBA8; float ex = 1.0f, ey = 1.0f; /* V80xj: pixels da placa por pixel do jogo */ };
    std::unordered_map<TextureId, Tex> tex;
    std::unordered_set<TextureId> escritas; // escritas desde a ultima vez que viraram leitura (precisam de barreira antes de ler)
    // passe aberto
    bool passe = false; TextureId pCor = 0, pProf = 0; uint32_t pW = 0, pH = 0;
    // pipelines
    std::map<ChaveGs, rhi::PipelineId> pipesGs;
    std::unordered_map<uint64_t, std::array<std::string, 3>> fontes; // traducoes por variante
    std::unordered_set<uint64_t> conhecidas; // V80qc: ja na lista do disco
    // V80qf: ESPELHO dos alvos lidos pelo proprio desenho (o truque do PS2 de reduzir/somar a imagem dentro do mesmo alvo). Ler a
    // imagem que esta presa como alvo e indefinido em todas as APIs (no Vulkan da AMD o alvo fica comprimido: vinham blocos de lixo,
    // o "clarao em pedacos"). O desenho le uma copia do alvo, refeita so quando o alvo mudou desde a ultima copia.
    struct Espelho { TextureId img = 0; bool valido = false; };
    std::unordered_map<TextureId, Espelho> espelhos;
    
    bool brilhoNoQuadro = false; uint64_t ultimaFotoBrilho = 0; uint32_t fotosBrilho = 0; // V80qg: fotos do clarao (diagnostico)
    void sujou(TextureId t) { if (!t || espelhos.empty()) return; auto it = espelhos.find(t); if (it != espelhos.end()) it->second.valido = false; }
    TextureId espelho(TextureId cor) {
        Espelho &e = espelhos[cor];
        const Tex &t = tex[cor];
        if (e.img && (tex[e.img].w != t.w || tex[e.img].h != t.h)) { d.destruirImagem(e.img); tex.erase(e.img); escritas.erase(e.img); e.img = 0; }
        if (!e.img) {
            rhi::ImagemDesc dd; dd.largura = t.w; dd.altura = t.h; dd.formato = rhi::Formato::RGBA8; dd.uso = rhi::Leitura | rhi::Copia; dd.nome = "espelho";
            e.img = d.criarImagem(dd); tex[e.img] = {t.w, t.h, Format::RGBA8, t.ex, t.ey}; e.valido = false;
        }
        if (!e.valido) {
            fecharPasse();
            L().copiarImagem(cor, e.img, rhi::Retangulo{0, 0, t.w, t.h}, 0, 0);
            escritas.insert(e.img); e.valido = true; 
        }
        return e.img;
    }
    // arena dos F5
    rhi::BufferId arenaV = 0, arenaI = 0; uint8_t *arenaVp = nullptr, *arenaIp = nullptr;
    uint64_t arenaTamV = 0, arenaTamI = 0, usoV = 0, usoI = 0;
    struct Entrada { uint32_t baseVertice, primeiroIndice, nIndices; int32_t faixa = -1; }; // faixa: V80wd (-1 = parte fixa)
    // PX21 V80wd: parte nova da arena = kFaixas em rodizio; parte fixa = [fixaV, arenaTamV), usoV/usoI sao dela
    static constexpr int32_t kFaixas = 8;
    static constexpr uint64_t kQuadrosSeguros = 8; // apresentacoes desde o ultimo uso para a placa ja ter terminado (3 em voo + folga)
    struct FaixaArena { uint64_t usoV = 0, usoI = 0, ultimo = 0; bool usada = false; std::vector<uint64_t> chaves; };
    std::array<FaixaArena, kFaixas> faixasArena; int32_t faixaAtual = 0;
    uint64_t faixaV = 0, faixaI = 0, fixaV = 0, fixaI = 0, promovidas = 0;
    std::unordered_map<uint64_t, Entrada> arenaMapa;
    struct AtalhoArena { uint64_t k = 0; Entrada *e = nullptr; }; std::array<AtalhoArena, 4096> atalhoArena{}; // V81s: malha -> lugar na arena numa leitura so (o mapa nao move as entradas)
    static size_t lugarAtalho(uint64_t k) { return size_t((k * 0x9E3779B97F4A7C15ull) >> 52); }
    void esquecerMalha(uint64_t k) { AtalhoArena &a = atalhoArena[lugarAtalho(k)]; if (a.k == k) a = {}; }
    uint64_t acertos = 0, faltas = 0, reinicios = 0, desenhosF5 = 0;
    // V80qd: RITMO das imagens mostradas (o jogo faz 30 imagens/s: cada imagem nova deveria durar 2 atualizacoes de 16,7 ms)
    uint64_t desenhosDesdeApres = 0, apres = 0;
    std::chrono::steady_clock::time_point proximaApres{}; uint64_t pulos = 0; // V80ql: limite de quadros (V80xh: horario da proxima)
    // V80ro: FSR 1 (px21_fsr1.h): imagens da ampliacao (EASU) e da nitidez (RCAS) no tamanho da saida; so existem com a opcao ligada
    // e a imagem ampliada (desligado = custo zero: as imagens sao soltas na hora).
    TextureId cena3d = 0; bool suavizou = false, suavFalhou = false; rhi::PipelineId suavPipe = 0; // V80xl: alvo com modelos 3D neste quadro / ja suavizado
    rhi::ImagemId fsrAmpliada = 0, fsrNitida = 0; uint32_t fsrW = 0, fsrH = 0; rhi::PipelineId fsrEasu = 0, fsrRcas = 0; bool fsrFalhou = false;
    void soltarFsr() { if (!fsrAmpliada) return; d.destruirImagem(fsrAmpliada); d.destruirImagem(fsrNitida); fsrAmpliada = fsrNitida = 0; fsrW = fsrH = 0; } // V80xj
    // ------------------------------------------------------------------------------------------------ PX21 V80zj: FSR 3.1
    // A cena 3D e desenhada menor, com um deslocamento de fracao de pixel por quadro (tremor); antes do HUD ela e ampliada para o tamanho da tela
    // com o movimento de cada ponto. Dai em diante o alvo da cena fica DESVIADO para a imagem grande: o HUD e desenhado nela, nitido, e ela e
    // apresentada ponto a ponto. O desvio vale ate o quadro seguinte comecar a desenhar no alvo.
    bool temporal = false, temporalFalhou = false, semTremor = true, ampliou = false, ampliouAntes = false, recomecarMov = true; float tremX = 0.0f, tremY = 0.0f; uint32_t quadroMov = 0;
    TextureId desvDe = 0, alta = 0; bool desviado = false, desvApres = false, baixaEmDia = false; rhi::ImagemId movImg = 0, movProf = 0; uint32_t movW = 0, movH = 0;
    rhi::PipelineId movFundo = 0, movModelo[2] = {0, 0}, movCopia = 0; uint64_t nAmpl = 0, nVoltas = 0, nBaixas = 0, nRecom = 0; std::chrono::steady_clock::time_point ultAmpl{};
    struct LoteMov { uint64_t chave; Entrada e; std::array<float, 48> c; std::shared_ptr<const px21skinplaca::Info> skin; std::array<float, 8> conv; bool costas; };
    std::vector<LoteMov> movAgora, movAntes; uint64_t movReinicios = 0;
    bool desv(TextureId id) const { return desviado && id == desvDe; }
    // V80zl (diagnostico, PX21_FSR31_ROTA=<n>): por n quadros a partir do 60o ampliado, o que acontece da ampliacao ate a tela
    bool rota() const { return false; }
    void copiaLisa(TextureId de, TextureId para) { // copia com filtro (tamanhos diferentes)
        if (!movCopia) {
            std::string e; const std::string vs = paraRhiNativo(px21fsr1::kVertice, 0, e), ps = paraRhiNativo("#version 430 core\nlayout(std140, binding = 0) uniform Copia { vec4 c0; };\nlayout(binding = 0) uniform sampler2D uCena;\nin vec2 vTex;\nout vec4 oCor;\nvoid main() { oCor = texture(uCena, gl_FragCoord.xy * c0.xy); }\n", 1, e);
            rhi::PipelineGraficoDesc g; g.nome = "copia_v80zj"; g.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "copia_v"}); g.shaders.push_back({rhi::Estagio::Pixel, ps, {}, "copia_p"}); g.formatosCor.push_back(rhi::Formato::RGBA8); movCopia = d.criarPipeline(g);
        }
        const Tex t = tex[para]; abrirPasse(para, 0, t.w, t.h, std::vector<rhi::ImagemId>{de}); rhi::Lista &l = L(); l.pipeline(movCopia);
        const float c[4] = {1.0f / float(t.w), 1.0f / float(t.h), 0.0f, 0.0f}; rhi::Ligacao lg; auto k = d.transiente(sizeof c, 256); std::memcpy(k.ptr, c, sizeof c);
        lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = sizeof c; lg.ligaTexturas = true; lg.texturas[0] = d.indiceTextura(de, rhi::Amostragem{rhi::Filtro::Linear, rhi::Borda::Prende, rhi::Borda::Prende});
        l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, t.w, t.h}); l.desenhar(3); fecharPasse(); sujou(para);
    }
    void baixar() { if (!desviado || baixaEmDia) return; baixaEmDia = true; ++nBaixas; copiaLisa(alta, desvDe); } // o alvo pequeno recebe o que esta na grande (quem for ler)
    void soltarDesvio() { desviado = false; }
    // PX21 V80zl: a IMAGEM DA TELA tambem fica grande. O jogo monta a cena num alvo e no fim a copia inteira para outro (o que o DISPFB mostra).
    // So a cena era grande: a copia a reduzia para o tamanho do jogo e o FSR 1 ampliava de novo (perdia o trabalho do FSR 3.1/DLSS/XeSS, e o
    // gerador de quadros via "outra imagem"). Agora a copia vai para telaAlta; qualquer outro uso do alvo da tela volta para ele.
    TextureId telaDe = 0, telaAlta = 0; bool telaViva = false, telaEmDia = true;
    bool naTela(TextureId id) const { return telaViva && id && id == telaDe; }
    void baixarTela() { if (!telaViva || telaEmDia) return; telaEmDia = true; copiaLisa(telaAlta, telaDe); }
    void voltarTela(const char *por) { if (!telaViva) return; baixarTela(); telaViva = false; }
    void soltarTelaAlta() { if (!telaAlta) return; voltarTela("solta"); fecharPasse(); tex.erase(telaAlta); escritas.erase(telaAlta); d.destruirImagem(telaAlta); telaAlta = 0; }
    bool copiaParaTela(const Pass &p, const std::vector<Vertex> &v, const std::vector<DrawCommand> &cs) { // a cena inteira copiada para outro alvo do mesmo tamanho?
        if (!desviado || desvApres || !p.color || p.color == desvDe || p.color == alta || cs.size() != 1u || v.empty()) return false;
        const DrawCommand &c = cs.front(); if (c.texture != desvDe || !c.pipeline.colorMask || (c.pipeline.depthTest && c.pipeline.depthFunc != DepthFunc::Always)) return false;
        const auto a = tex.find(p.color), b = tex.find(desvDe); if (a == tex.end() || b == tex.end() || a->second.w != b->second.w || a->second.h != b->second.h) return false;
        float x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0; for (const Vertex &q : v) { x0 = std::min(x0, q.x); x1 = std::max(x1, q.x); y0 = std::min(y0, q.y); y1 = std::max(y1, q.y); }
        const float W = float(a->second.w) / a->second.ex, H = float(a->second.h) / a->second.ey; return x0 <= 1.0f && y0 <= 1.0f && x1 >= W - 1.0f && y1 >= H - 2.0f;
    }
    bool prepararTela(TextureId para) { // telaAlta do tamanho da cena grande, com o que o alvo da tela tem agora (a copia pode misturar)
        const Tex g = tex[alta];
        if (telaAlta && (tex[telaAlta].w != g.w || tex[telaAlta].h != g.h)) soltarTelaAlta();
        if (telaViva && telaDe != para) voltarTela("outro alvo");
        if (!telaAlta) { fecharPasse(); rhi::ImagemDesc q; q.largura = g.w; q.altura = g.h; q.formato = rhi::Formato::RGBA8; q.uso = rhi::Leitura | rhi::AlvoCor | rhi::Copia | rhi::ArmazenamentoImg; q.nome = "tela ampliada";
            telaAlta = d.criarImagem(q); if (!telaAlta) return false; tex[telaAlta] = g; }
        if (!telaViva) { copiaLisa(para, telaAlta); telaDe = para; telaViva = true; }
        telaEmDia = false; return true;
    }
    void voltar(const char *por = "") { if (!desviado) return; baixar(); ++nVoltas; soltarDesvio(); }
    void soltarTemporal() {
        voltar(); movAgora.clear(); movAntes.clear(); tremX = tremY = 0.0f; ampliou = ampliouAntes = false; recomecarMov = true;
        soltarTelaAlta(); // V80zl
        if (alta) { fecharPasse(); tex.erase(alta); escritas.erase(alta); d.destruirImagem(alta); alta = 0; }
        if (movImg) { fecharPasse(); escritas.erase(movImg); escritas.erase(movProf); d.destruirImagem(movImg); d.destruirImagem(movProf); movImg = movProf = 0; movW = movH = 0; }
    }
    bool naCena(TextureId cor) const { return cor && !hud && !desviado && (cor == cena3d || (antesDosModelos && ampliouAntes && cor == cena3dUltimo)); }
    void tremer(DesenhoGs &r, TextureId cor, const DrawCommand &c, bool modelo) { // so desenhos da cena 3D (teste de distancia), nunca copias de tela
        if (!temporal || (tremX == 0.0f && tremY == 0.0f) || !naCena(cor)) return;
        if (!modelo && (!c.pipeline.depthTest || c.pipeline.depthFunc == DepthFunc::Always)) return;
        if (const auto it = tex.find(cor); it != tex.end()) { r.posOffset += tremX / it->second.ex; r.escY[1] += tremY / it->second.ey; }
    }
    uint64_t movConta[8]{}; // V80zl: lotes da cena por tipo (1 mistura, 2 grava distancia, 4 testa distancia)
    void guardarMov(const std::vector<Entrada> &ent) { // lotes opacos da cena, para o passe do movimento
        const Pipeline &p = pend.cmd.pipeline; if (!temporal || ampliou || hud || pend.pass.color != cena3d) return;
        // V80zl: vale o movimento de TUDO que grava distancia, tambem o que mistura (contorno e pecas com transparencia): a distancia ali e a dele, e sem
        // isto o ponto levava o movimento da camera (borda serrilhada no que se mexe). PX21_FSR31_MOV_MISTURA=0 volta ao de antes
        movConta[(p.blend.enable ? 1u : 0u) | (p.depthWrite ? 2u : 0u) | (p.depthTest ? 4u : 0u)] += pend.lotes.size();
        if (!p.depthTest || !p.depthWrite) return;
        if (movReinicios != reinicios) { movAgora.clear(); movReinicios = reinicios; }
        for (size_t i = 0; i < pend.lotes.size(); ++i) if (ent[i].nIndices) {
            const Familia5Draw &l = pend.lotes[i]; LoteMov m; m.chave = l.chave ? l.chave : chaveMalha(l); m.e = ent[i]; std::memcpy(m.c.data(), l.constantes, 192); m.skin = l.skin;
            std::memcpy(m.conv.data(), pend.conv, 32); m.costas = pend.costas; movAgora.push_back(std::move(m));
        }
    }
    // V80qu: CAUSA de cada imagem que demora 3+ atualizacoes (para zerar o que for nosso)
    std::chrono::steady_clock::time_point postadoApres{};

    // lotes F5 juntados
    Pend pend;
    // nativos
    struct BufN { std::vector<uint8_t> dados; };
    std::unordered_map<BufferId, BufN> bufs; BufferId proxBuf = 1;
    struct ProgN { std::string vs, fs; bool ok = false; };
    std::unordered_map<ProgramId, ProgN> progs; ProgramId proxProg = 1;
    struct PipeN { PipelineDesc desc; std::map<uint32_t, rhi::PipelineId> porFormato; };
    std::unordered_map<PipelineId, PipeN> pipesN; PipelineId proxPipe = 1;

    explicit Impl(rhi::Dispositivo &dd, uint32_t s) : d(dd), S(s) {}
    rhi::Lista &L() { return d.listaOrdenada(); }

    void fecharPasse() { if (passe) { L().fecharPasse(); passe = false; } }
    // abre o passe nos alvos (com 'le' = texturas a ler que foram escritas: viram leitura antes de abrir)
    void abrirPasse(TextureId cor, TextureId prof, uint32_t w, uint32_t h, std::vector<rhi::ImagemId> le, bool limpaCor = false, const float *corLimpa = nullptr,
                    bool limpaProf = false, float profLimpa = 0.0f) {
        if (passe && !limpaCor && !limpaProf && le.empty() && cor == pCor && prof == pProf && w == pW && h == pH) return;
        fecharPasse();
        rhi::PasseDesc p; p.largura = w; p.altura = h; p.le = std::move(le);
        if (cor) { p.cor[0].imagem = cor; p.cor[0].carregar = limpaCor ? rhi::Carregar::Limpar : rhi::Carregar::Manter; if (corLimpa) std::memcpy(p.cor[0].limpar, corLimpa, 16); p.nCor = 1; escritas.insert(cor); }
        if (prof) { p.profundidade.imagem = prof; p.profundidade.carregar = limpaProf ? rhi::Carregar::Limpar : rhi::Carregar::Manter; p.profundidade.limpar[0] = profLimpa; escritas.insert(prof); }
        for (rhi::ImagemId i : p.le) escritas.erase(i);
        sujou(cor); sujou(prof); // V80qf
        L().abrirPasse(p);
        passe = true; pCor = cor; pProf = prof; pW = w; pH = h;
    }
    // alvo do passe: alvo de profundidade usado como "cor" vira o anexo de profundidade
    void alvosDoPasse(const Pass &pass, TextureId &cor, TextureId &prof) {
        auto it = tex.find(pass.color);
        if (it != tex.end() && it->second.f == Format::Depth32F) { cor = 0; prof = pass.color; return; }
        cor = pass.color; prof = pass.depth && tex.count(pass.depth) ? pass.depth : 0;
    }
    uint32_t indice(TextureId t, bool linear, Wrap u, Wrap v) { return t && tex.count(t) ? d.indiceTextura(t, amostragem(linear, u, v)) : 0u; }

    const std::array<std::string, 3> &fonte(uint64_t bits) {
        auto it = fontes.find(bits);
        if (it != fontes.end()) return it->second;
        std::string vs, fs, gs, e; fontesGsV80pu(bits, vs, fs, gs);
        std::array<std::string, 3> r{paraRhiGs(vs, 0, e), paraRhiGs(fs, 1, e), gs.empty() ? std::string() : paraRhiGs(gs, 2, e)};
        if (r[0].empty() || r[1].empty() || (!gs.empty() && r[2].empty())) {
            std::fprintf(stderr, "[PX21-GRAVADOR-V80py] traducao da variante %016llx falhou: %s\n", (unsigned long long)bits, e.c_str());
            r = {};
        } else if (!conhecidas.count(bits)) { // V80qc: nova -> entra na lista para a proxima abertura
            conhecidas.insert(bits);
            const std::string a = arqVariantes();
            if (!a.empty()) noDisco([a, bits] { if (std::FILE *f = std::fopen(a.c_str(), "a")) { std::fprintf(f, "%016llx\n", (unsigned long long)bits); std::fclose(f); } }); // V80zzx
        }
        return fontes.emplace(bits, std::move(r)).first->second;
    }
    // PX21 V80zzx (engasgo no comeco da fase): as listas para a proxima abertura eram gravadas no disco pela linha que desenha; com o disco ocupado o quadro
    // parava (19 ms medidos na 24_01 com a cache vazia). Agora so entram numa fila, e a linha das versoes curtas grava com calma.
    void noDisco(std::function<void()> f) { { std::lock_guard<std::mutex> lk(curtoMx); discoFila.push_back(std::move(f)); } curtoCv.notify_one(); }
    void salvarChave(const ChaveGs &k) { if (const std::string a = arqPipelines(); !a.empty()) noDisco([a, k] { if (std::FILE *fp = std::fopen(a.c_str(), "ab")) { std::fwrite(&k, sizeof k, 1, fp); std::fclose(fp); } }); }
    std::set<ChaveGs> salvas; // V80xk: chaves ja no arquivo ou na lista embutida
    // PX21 V80zzv (usuario 26/12/2026: na 34_01, com a cortina aberta, "o personagem comeca a dar uma engasgada e saltar para um quadro mais a frente"):
    // VERSAO CURTA DO DESENHO. Feixes de luz, ceu, brilhos e cenario sem luz propria usavam o shader completo, com a luz por pixel e o cel shading
    // carregados sem mudar nada neles (contagem do driver na Radeon 610M: 658 contra 230 nos feixes, 572 contra 140 no cenario). Quando nenhum lote do
    // grupo recebe luz por pixel e/ou o cel do desenho e 0, usa a versao sem essas contas: mesmos valores, mesma imagem. Ela e feita por uma thread
    // propria e guardada para a proxima abertura; ate ficar pronta o desenho segue na completa (sem tranco). PX21_CURTO=0 volta ao de antes.
    std::mutex curtoMx; std::condition_variable curtoCv; std::deque<ChaveGs> curtoFila; std::vector<std::function<void()>> discoFila; /* V80zzx */ bool curtoFim = false; std::thread curtoThread;
    std::set<ChaveGs> curtoPedidos; uint64_t curtoContas[4] = {0, 0, 0, 0}; // usou a curta, ainda na completa, nada a tirar, grupo misto (com e sem luz)
    struct AtalhoPipe { ChaveGs k; rhi::PipelineId id = 0; }; std::array<AtalhoPipe, 256> atalhoPipe{}; // V81s: estado -> pipeline sem percorrer a arvore (pipelines prontos nunca saem dela)
    static size_t lugarPipe(const ChaveGs &k) { uint64_t h = 0; const auto *b = reinterpret_cast<const unsigned char *>(&k); size_t i = 0; for (; i + 8u <= sizeof k; i += 8u) { uint64_t w; std::memcpy(&w, b + i, 8); h = (h ^ w) * 0x9E3779B97F4A7C15ull; h ^= h >> 29; }
        for (; i < sizeof k; ++i) h = (h ^ b[i]) * 0x9E3779B97F4A7C15ull; return size_t(h >> 56); }
    static bool curtoLiga() { return true; }
    static ChaveGs chaveGs(const Pipeline &p, uint64_t bits, bool temCor, bool temProf, bool costas) {
        ChaveGs k; std::memset(&k, 0, sizeof k);
        k.bits = bits; k.blend = p.blend.enable; k.op = uint8_t(p.blend.op); k.src = uint8_t(p.blend.src); k.dst = uint8_t(p.blend.dst);
        k.prof = uint8_t((p.depthTest ? 1 : 0) | (p.depthWrite ? 2 : 0)); k.func = uint8_t(p.depthFunc); k.mask = p.colorMask; k.prim = uint8_t(p.prim);
        k.cor = temCor; k.depth = temProf; k.costas = costas; ajustar(k); // V81w
        return k;
    }
    // PX21 V81w: 2a passada das placas sem mistura com duas saidas: so o alfa do GS (que nao mistura), depois da cor. Com a profundidade ja gravada pela
    // 1a passada, "maior" vira "maior ou igual": passa exatamente o ponto que ficou na frente. 0 = nao precisa.
    rhi::PipelineId passadaAlfa(const Pipeline &p, uint64_t bits, bool temCor, bool temProf, bool costas) {
        if (!faltaNaPlaca().dupla || !temCor || !(p.colorMask & 8u) || !p.blend.enable) return 0;
        const auto e = [](BlendFactor f) { return f == BlendFactor::Src1Alpha || f == BlendFactor::InvSrc1Alpha; };
        if (!e(p.blend.src) && !e(p.blend.dst)) return 0;
        Pipeline q = p; q.blend = BlendState{}; q.colorMask = 8u;
        if (q.depthWrite) q.depthFunc = q.depthFunc == DepthFunc::Greater ? DepthFunc::GEqual : q.depthFunc == DepthFunc::Less ? DepthFunc::LEqual : q.depthFunc;
        return pipelineGs(q, bits, temCor, temProf, false, costas);
    }
    // V80zzw: textura de alvo lida com repeticao/borda simples, do tamanho exato e com filtro: o amostrador da placa faz tudo (PX21_REPETE_HW=0 volta)
    static bool repeteHw(const DrawCommand &c) {
        const uint64_t b = c.pipeline.shaderBits; const uint32_t wu = uint32_t(b >> shader::WRAPU_SHIFT) & 3u, wv = uint32_t(b >> shader::WRAPV_SHIFT) & 3u; const DrawUniforms &u = c.uniforms;
        return (b & shader::REGION) && !(b & (shader::BLOOM | shader::BLOOM_SOMA)) && !((b >> shader::PALRT_SHIFT) & 7u) && !((b >> shader::RTTEXA_SHIFT) & 3u) && wu < 2u && wv < 2u && c.linear &&
               (c.wrapU == Wrap::Repeat) == (wu == 0u) && (c.wrapV == Wrap::Repeat) == (wv == 0u) && u.texOffset[0] == 0.0f && u.texOffset[1] == 0.0f &&
               u.texDim[0] == float(u.texSize[0]) && u.texDim[1] == float(u.texSize[1]);
    }
    
    rhi::PipelineId pipelineCurto(rhi::PipelineId completo, const DrawCommand &cmd, uint64_t bits, bool semLuz, bool semCel, bool temCor, bool temProf, bool costas) {
        if (!curtoLiga() || !completo) return completo;
        const Pipeline &p = cmd.pipeline; uint64_t b = bits; if (repeteHw(cmd)) { b |= kRepeteHw;  } if (semLuz) b &= ~shader::LUZPIXEL; if (semCel) b |= kSemCel;
        if (b == bits) { ++curtoContas[2]; return completo; }
        const ChaveGs k = chaveGs(p, b, temCor, temProf, costas);
        AtalhoPipe &at = atalhoPipe[lugarPipe(k)]; if (at.id && !std::memcmp(&at.k, &k, sizeof k)) { ++curtoContas[0]; return at.id; } // V81s
        if (auto it = pipesGs.find(k); it != pipesGs.end() && it->second) { ++curtoContas[0]; at.k = k; at.id = it->second; return it->second; }
        ++curtoContas[1];
        if (curtoPedidos.insert(k).second) { { std::lock_guard<std::mutex> lk(curtoMx); curtoFila.push_back(k); } curtoCv.notify_one(); }
        return completo;
    }
    void encerrarCurto() { { std::lock_guard<std::mutex> lk(curtoMx); curtoFim = true; } curtoCv.notify_one(); if (curtoThread.joinable()) curtoThread.join(); }
    rhi::PipelineId pipelineGs(const Pipeline &p, uint64_t bits, bool temCor, bool temProf, bool f5, bool costas) {
        (void)f5;
        const ChaveGs k = chaveGs(p, bits, temCor, temProf, costas); // V81w: uma conta so (com o ajuste da placa)
        AtalhoPipe &at = atalhoPipe[lugarPipe(k)]; if (at.id && !std::memcmp(&at.k, &k, sizeof k)) return at.id; // V81s
        auto it = pipesGs.find(k);
        if (it != pipesGs.end()) { if (it->second) { at.k = k; at.id = it->second; } return it->second; }
        const auto &f = fonte(k.bits); // V81w
        const rhi::PipelineId id = f[0].empty() ? 0 : d.criarPipeline(descGs(k, f));
        pipesGs[k] = id;
        if (id && salvas.insert(k).second) salvarChave(k); // V80xk: so chave nova; V80qv: entra na lista da proxima abertura; V80zzx: gravada fora daqui
        return id;
    }
    void registro(DesenhoGs &r, const Pass &pass, const DrawCommand &c) {
        std::memset(&r, 0, sizeof r);
        const DrawUniforms &u = c.uniforms;
        const Tex al = doPasse(pass); // V80xj
        Tex ft; if (auto it = tex.find(c.texture); it != tex.end()) ft = it->second; // textura que e alvo: lida na escala dela
        if (ft.ex == 1.0f && ft.ey == 1.0f) if (auto it = tex.find(c.palette); it != tex.end()) ft = it->second;
        std::memcpy(r.region, u.region, 16); std::memcpy(r.palInfo, u.pal, 16); std::memcpy(r.clutInfo, u.clut, 16);
        std::memcpy(r.fogColor, u.fogColor, 12); r.aref = u.aref; std::memcpy(r.texa, u.texa, 12); r.fix = u.fix;
        r.posScale[0] = 2.0f * al.ex / float(al.w); r.posScale[1] = 2.0f * al.ey / float(al.h);
        std::memcpy(r.texDim, u.texDim, 8); std::memcpy(r.texOffset, u.texOffset, 8); std::memcpy(r.texSize, u.texSize, 8);
        r.posOffset = 0.5f / al.ex; r.escY[1] = 0.5f / al.ey; r.texelScale = u.texelScale * ft.ex; r.escY[0] = u.texelScale * ft.ey; r.zeroToOne = 1; r.linear = c.linear ? 1 : 0; r.pointSize = std::max(al.ex, al.ey);
    }
    // PX21 V80xw: cel shading do desenho. Opaco da cena 3D: personagens e cenario. Com mistura na cena 3D antes do HUD: efeitos.
    // HUD, menus, CGs e o resto: nada (bits 0 = o shader faz exatamente o de antes).
    bool hud = false; TextureId cena3dProf = 0; bool contornou = false, contFalhou = false; rhi::PipelineId contPipe = 0;
    bool celDoDesenho(DesenhoGs &r, /* V80zzv: devolve se o desenho tem cel */ TextureId cor, bool mistura, bool modelo = false, bool normal = false, bool semTeste = false, bool gravaProf = false) {
        const uint32_t k = uint32_t(px21menu::cel()); uint32_t v = 0;
        if (k && !hud && cor && antesDosModelos && cor == cena3dUltimo) { v = (k & ~(0x7Fu << 14)) | (1u << 24); std::memcpy(&r.cel, &v, 4); return v != 0; } // V80xw: ceu e fundo (desenhados antes dos modelos): sem contorno dentro
        if (k && !hud && cor && cor == cena3d) v = mistura ? (modelo ? 0u : ((k & ~0x3FFFu) | (normal ? (1u << 23) : 0u))) : (k & ~(0x7Fu << 14));
        if (v) v |= (semTeste ? (1u << 24) : 0u) | (mistura ? (gravaProf ? (1u << 26) : 0u) : (1u << 25)); // V80xw: marcas para o contorno (ceu/fundo; opaco; efeito que grava distancia)
        // (usuario 20/12: sombra e brilho do chao viravam disco liso)
        std::memcpy(&r.cel, &v, 4); return v != 0;
    }
    // PX21 V80xw: foto da cena 3D logo antes da primeira transparencia que nao grava distancia (agua, vidro). O contorno compara: onde a
    // transparencia cobriu, nao poe traco (senao o que esta debaixo da agua aparece riscado por cima dela).
    rhi::ImagemId antesMist = 0; bool antesFeito = false;
    TextureId cena3dUltimo = 0; bool antesDosModelos = true; uint32_t lotesNoQuadro = 0; // V80xw: alvo da cena 3D do quadro anterior; ainda nao veio modelo neste quadro (= ceu/fundo)
    void antesDaMistura(TextureId cor, const Pipeline &p) {
        if (antesFeito || !cor || cor != cena3d || hud || !p.blend.enable || p.depthWrite || px21menu::celContorno() <= 0) return;
        const auto it = tex.find(cor); if (it == tex.end()) return; const Tex t = it->second;
        if (antesMist && (tex[antesMist].w != t.w || tex[antesMist].h != t.h)) { d.destruirImagem(antesMist); tex.erase(antesMist); escritas.erase(antesMist); antesMist = 0; }
        if (!antesMist) { rhi::ImagemDesc dd; dd.largura = t.w; dd.altura = t.h; dd.formato = rhi::Formato::RGBA8; dd.uso = rhi::Leitura | rhi::Copia; dd.nome = "antes da agua";
                          antesMist = d.criarImagem(dd); tex[antesMist] = {t.w, t.h, Format::RGBA8, t.ex, t.ey}; }
        fecharPasse(); L().copiarImagem(cor, antesMist, rhi::Retangulo{0, 0, t.w, t.h}, 0, 0); escritas.insert(antesMist); antesFeito = true;
    }
    // texturas lidas pelos comandos que foram escritas: precisam virar leitura antes do passe
    void leituras(const std::vector<DrawCommand> &cmds, TextureId cor, TextureId prof, std::vector<rhi::ImagemId> &le) {
        for (const DrawCommand &c : cmds) {
            for (TextureId t : {c.texture, c.palette})
                if (t && t != cor && t != prof && escritas.count(t) && std::find(le.begin(), le.end(), t) == le.end()) le.push_back(t);
        }
    }
    Tex doPasse(const Pass &p) { auto it = tex.find(p.color); if (it == tex.end()) it = tex.find(p.depth); return it == tex.end() ? Tex{std::max(1u, p.width), std::max(1u, p.height)} : it->second; } // V80xj
    // V80yt: retangulo liso cobrindo o alvo inteiro (sem textura, mistura, profundidade nem mascara) = limpeza do passe na mesma cor
    uint64_t lisosLimpeza = 0;
    bool lisoViraLimpeza(const Pass &pass, TextureId cor, TextureId prof, const std::vector<Vertex> &v, const std::vector<DrawCommand> &cmds) {
        if (!cor || cmds.size() != 1u || v.size() != 6u) return false;
        const DrawCommand &c = cmds.front(); const Pipeline &p = c.pipeline;
         // V80yt2
        if ((p.shaderBits & ~(3ull << shader::FACTOR_SHIFT)) != 0u || p.blend.enable || p.colorMask != 0xFu || p.prim != Prim::Triangles) return false; // so a cor do vertice
        if (p.depthWrite || (prof && p.depthTest && p.depthFunc != DepthFunc::Always)) return false;
        if (c.firstVertex != 0u || c.vertexCount != 6u || c.texture || c.palette) return false;
        auto t = tex.find(cor); if (t == tex.end() || t->second.f != Format::RGBA8 || pass.color != cor) return false;
        const Tex &T = t->second;
        float x0 = v[0].x, x1 = v[0].x, y0 = v[0].y, y1 = v[0].y;
        for (const Vertex &a : v) {
            if (a.r != v[0].r || a.g != v[0].g || a.b != v[0].b || a.a != v[0].a) return false;
            x0 = std::min(x0, a.x); x1 = std::max(x1, a.x); y0 = std::min(y0, a.y); y1 = std::max(y1, a.y);
        }
        for (const Vertex &a : v) if ((a.x != x0 && a.x != x1) || (a.y != y0 && a.y != y1)) return false; // cantos do retangulo
        double ar = 0.0;
        for (int k = 0; k < 6; k += 3) ar += std::fabs(double((v[k + 1].x - v[k].x) * (v[k + 2].y - v[k].y) - (v[k + 2].x - v[k].x) * (v[k + 1].y - v[k].y))) * 0.5;
        const double cheia = double(x1 - x0) * double(y1 - y0);
        if (cheia <= 0.0 || std::fabs(ar - cheia) > cheia * 1e-6) return false; // as duas metades, sem buraco nem sobra
        if (x0 > 0.0f || y0 > 0.0f || double(x1) * T.ex < double(T.w) || double(y1) * T.ey < double(T.h)) return false;
        const int32_t *r = c.scissor;
        if (r[2] <= 0 || r[3] <= 0 || r[0] > 0 || r[1] > 0 || pixel(float(r[0] + r[2]), T.ex) < T.w || pixel(float(r[1] + r[3]), T.ey) < T.h) return false;
        const float rgba[4] = {float(v[0].r) / 255.0f, float(v[0].g) / 255.0f, float(v[0].b) / 255.0f, float(v[0].a) / 255.0f};
        abrirPasse(cor, prof, T.w, T.h, {}, true, rgba); // o passe segue aberto para os proximos desenhos
        return true;
    }
    bool recorteJogo(const int32_t s[4], const Tex &t) { // V80xj: recorte em pixels do jogo -> pixels da placa
        const int32_t x0 = int32_t(pixel(float(s[0]), t.ex)), y0 = int32_t(pixel(float(s[1]), t.ey));
        const int32_t r[4] = {x0, y0, int32_t(std::min(pixel(float(s[0] + s[2]), t.ex), t.w)) - x0, int32_t(std::min(pixel(float(s[1] + s[3]), t.ey), t.h)) - y0};
        return s[2] > 0 && s[3] > 0 && recorte(r);
    }
    bool recorte(const int32_t sc[4]) {
        const int32_t x = std::max(0, sc[0]), y = std::max(0, sc[1]);
        const int32_t w = sc[2] - (x - sc[0]), h = sc[3] - (y - sc[1]);
        if (w <= 0 || h <= 0) return false;
        L().recorte(rhi::Retangulo{x, y, uint32_t(w), uint32_t(h)}); return true;
    }

    // ---- F5 ----
    void criarArena() {
        arenaTamV = px21memoria::arenaVertices(d.capacidades().memoriaPlaca, d.capacidades().memoriaUnificada); arenaTamI = arenaTamV / 4u; // PX21 V80wc: pela placa
        rhi::BufferDesc bv; bv.bytes = arenaTamV; bv.uso = rhi::Vertices; bv.memoria = rhi::Memoria::Placa; bv.nome = "arena_v";
        rhi::BufferDesc bi; bi.bytes = arenaTamI; bi.uso = rhi::Indices; bi.memoria = rhi::Memoria::Placa; bi.nome = "arena_i";
        arenaV = d.criarBuffer(bv); arenaI = d.criarBuffer(bi);
        faixaV = arenaTamV / (2u * uint64_t(kFaixas)) / 48u * 48u; faixaI = arenaTamI / (2u * uint64_t(kFaixas)) / 4u * 4u; // PX21 V80wd
        usoV = fixaV = faixaV * uint64_t(kFaixas); usoI = fixaI = faixaI * uint64_t(kFaixas);
        arenaVp = static_cast<uint8_t *>(d.mapear(arenaV)); arenaIp = static_cast<uint8_t *>(d.mapear(arenaI)); // memoria unificada / ReBAR: escrita direta
    }
    // coloca a malha na arena (ou acha). 'copias' recebe as copias a gravar antes do passe (sem escrita direta)
    // PX21 V80zj (usuario 23/12/2026: "falha no omnitrix do xlr8, so na textura padrao"): defeito do MODELO do jogo, nao da textura. O disco do
    // peito da aparencia padrao perdeu o ponto do centro e o miolo ficou dividido na horizontal, ligando os pontos da esquerda e da direita,
    // que tem a mesma coordenada de textura: a ampulheta virava listras. As outras aparencias tem o centro. Aqui os dois triangulos do miolo
    // (baixo-esquerda-direita e esquerda-cima-direita) passam a ser divididos na vertical, com os mesmos quatro pontos. So quando a malha
    // entra na arena; reconhecida pelas coordenadas exatas dos quatro pontos.
    static bool discoXlr8(const Familia5Draw &a, std::vector<uint32_t> &novo) {
        const size_t n = a.vertices.size() / 48u; const uint8_t *v = a.vertices.data(); bool tem = false;
        const auto uv = [&](uint32_t i, int32_t &x, int32_t &y) { std::memcpy(&x, v + size_t(i) * 48u + 16u, 4); std::memcpy(&y, v + size_t(i) * 48u + 20u, 4); };
        for (size_t i = 0; i < n && !tem; ++i) { int32_t x, y; uv(uint32_t(i), x, y); tem = x == 1600 && y == 2108; }
        if (!tem) return false;
        const auto qual = [&](uint32_t i) { int32_t x, y; if (i >= n) return 0; uv(i, x, y); return y == 2108 ? (x == 1600 ? 1 : x == 1602 ? 2 : 0) : x == 54 ? (y == 3656 ? 4 : y == 560 ? 8 : 0) : 0; }; // esquerda, direita, baixo, cima
        size_t tb = SIZE_MAX, tc = SIZE_MAX;
        for (size_t k = 0; k + 2 < a.indices.size(); k += 3) { const int q = qual(a.indices[k]) | qual(a.indices[k + 1]) | qual(a.indices[k + 2]); if (q == 7) tb = k; else if (q == 11) tc = k; }
        if (tb == SIZE_MAX || tc == SIZE_MAX) return false;
        uint32_t cima = 0, baixo = 0; for (int j = 0; j < 3; ++j) { if (qual(a.indices[tb + j]) == 4) baixo = a.indices[tb + j]; if (qual(a.indices[tc + j]) == 8) cima = a.indices[tc + j]; }
        novo.assign(a.indices.begin(), a.indices.end()); // o sentido de cada triangulo continua o mesmo
        for (int j = 0; j < 3; ++j) { if (qual(a.indices[tb + j]) == 2) novo[tb + j] = cima; if (qual(a.indices[tc + j]) == 1) novo[tc + j] = baixo; }
        
        return true;
    }
    bool naArena(const Familia5Draw &a, Entrada &e) {
        const uint64_t k = a.chave ? a.chave : chaveMalha(a); // V80yo
        AtalhoArena &at = atalhoArena[lugarAtalho(k)]; Entrada *ja = k && at.k == k ? at.e : nullptr; // V81s
        if (!ja) if (const auto it = arenaMapa.find(k); it != arenaMapa.end()) { ja = &it->second; at = {k, ja}; }
        const uint64_t bv = (a.vertices.size() + 47u) / 48u * 48u, bi = a.indices.size() * 4u;
        bool promover = false;
        if (ja) {
            const int32_t f = ja->faixa;
            // V80wd: ainda em uso com a faixa na metade mais velha do rodizio -> muda para a parte fixa (uma vez so)
            promover = f >= 0 && (faixaAtual - f + kFaixas) % kFaixas >= kFaixas / 2 && usoV + bv <= arenaTamV && usoI + bi <= arenaTamI;
            if (!promover) { ++acertos; if (f >= 0) faixasArena[size_t(f)].ultimo = apres; e = *ja; return true; }
        }
        if (bv > arenaTamV - fixaV || bi > arenaTamI - fixaI) return false;
        uint64_t pv, pi; int32_t f = -1;
        if (!promover && bv <= faixaV && bi <= faixaI) {
            f = faixaAtual;
            if (faixasArena[size_t(f)].usoV + bv > faixaV || faixasArena[size_t(f)].usoI + bi > faixaI) { // faixa cheia: a proxima
                f = (faixaAtual + 1) % kFaixas; FaixaArena &p = faixasArena[size_t(f)];
                if (p.usada && apres < p.ultimo + kQuadrosSeguros) { recomecarArena(); f = 0; } // a placa ainda pode estar lendo (raro)
                else {
                    for (uint64_t c : p.chaves) { const auto v = arenaMapa.find(c); if (v != arenaMapa.end() && v->second.faixa == f) { esquecerMalha(c); arenaMapa.erase(v); } }
                    p.chaves.clear(); p.usoV = p.usoI = 0; faixaAtual = f; 
                }
            }
            FaixaArena &p = faixasArena[size_t(f)];
            pv = uint64_t(f) * faixaV + p.usoV; pi = uint64_t(f) * faixaI + p.usoI;
            p.usoV += bv; p.usoI += bi; p.ultimo = apres; p.usada = true; p.chaves.push_back(k);
        } else {
            if (usoV + bv > arenaTamV || usoI + bi > arenaTamI) recomecarArena(); // parte fixa cheia (trocas de fase)
            pv = usoV; pi = usoI; usoV += bv; usoI += bi;
        }
        e = {uint32_t(pv / 48u), uint32_t(pi / 4u), uint32_t(a.indices.size()), f};
        const uint64_t nv = a.vertices.size();
        std::vector<uint32_t> novo; const uint32_t *ind = discoXlr8(a, novo) ? novo.data() : a.indices.data(); // V80zj
        if (arenaVp && arenaIp) { std::memcpy(arenaVp + pv, a.vertices.data(), nv); std::memcpy(arenaIp + pi, ind, bi); }
        else {
            fecharPasse();
            auto tv = d.transiente(nv, 16); std::memcpy(tv.ptr, a.vertices.data(), nv); L().copiarBuffer(tv.buffer, tv.desloc, arenaV, pv, nv);
            auto ti = d.transiente(bi, 16); std::memcpy(ti.ptr, ind, bi); L().copiarBuffer(ti.buffer, ti.desloc, arenaI, pi, bi);
        }
        if (promover) { ++acertos;  } else ++faltas;
        arenaMapa[k] = e;
        return true;
    }
    // V80wd: esvazia tudo (a placa termina antes). Os lotes ja colocados do mesmo envio sao recolocados por enviarF5.
    void recomecarArena() {
        fecharPasse(); d.esperarOcioso(); arenaMapa.clear(); atalhoArena.fill({}); usoV = fixaV; usoI = fixaI; ++reinicios;
        for (FaixaArena &p : faixasArena) { p.usoV = p.usoI = 0; p.usada = false; p.chaves.clear(); }
        faixaAtual = 0;
    }
    // desenha os lotes pendentes: um desenho indireto (um comando por lote; o lote = instancia base)
    void enviarF5() {
        Pend &q = pend;
        if (q.lotes.empty()) return;
        ++desenhosDesdeApres;
        if (desviado) { // V80zj: modelo 3D no alvo desviado (quadro novo sem limpeza, ou cena depois de um 2D): volta para o alvo da cena
            if (desv(q.pass.color)) voltar("modelo no alvo");
            else { if (desv(q.cmd.texture)) q.cmd.texture = alta; if (desv(q.cmd.palette)) q.cmd.palette = alta; }
        }
        if (telaViva) { if (naTela(q.pass.color)) voltarTela("modelo"); else { if (naTela(q.cmd.texture)) q.cmd.texture = telaAlta; if (naTela(q.cmd.palette)) q.cmd.palette = telaAlta; } } // V80zl
        if (!arenaV) criarArena();
        thread_local std::vector<Entrada> ent; ent.resize(q.lotes.size()); // PX21 V80wb: reaproveitada
        size_t n = 0;
        for (int vez = 0; vez < 2; ++vez) { // V80wd: a arena recomecou no meio: os lotes anteriores deste envio vao de novo
            const uint64_t antes = reinicios; n = 0;
            for (size_t i = 0; i < q.lotes.size(); ++i) if (naArena(q.lotes[i], ent[i])) ++n; else ent[i].nIndices = 0;
            if (reinicios == antes) break;
        }
        TextureId cor, prof; alvosDoPasse(q.pass, cor, prof);
        if (cor && (q.cmd.texture == cor || q.cmd.palette == cor)) { // V80qf: espelho
            const TextureId esp = espelho(cor);
            if (q.cmd.texture == cor) q.cmd.texture = esp;
            if (q.cmd.palette == cor) q.cmd.palette = esp;
        }
        antesDaMistura(cor, q.cmd.pipeline); // V80xw
        thread_local std::vector<DrawCommand> um; um.assign(1, q.cmd); // PX21 V80wb: reaproveitada
        std::vector<rhi::ImagemId> le; leituras(um, cor, prof, le);
        const Tex alXj = doPasse(q.pass); abrirPasse(cor, prof, alXj.w, alXj.h, std::move(le)); // V80xj
        L().marcaTempo(rhi::Trecho::ModelosF5); // V80rs
        // V80qr: recorte nativo dos F5 (uConv1.w = 2): pelo geometry shader (rotina 0x2028 da VU1 refeita) ou pelo RECORTE DE HARDWARE
        // (o vertex shader ja escreve as 5 distancias aos planos: perto w >= 0,1 e a caixa +-350 px; mesmo poligono recortado). Sem
        // geometry shader na placa (Metal, OpenGL ES sem GS, celulares) vai sempre pelo hardware.
        // V80qw: o HARDWARE E O PADRAO em todas as placas (mesma imagem conferida no Vulkan, um estagio a menos na placa: o GS e caro
        // sobretudo em AMD e celulares; o EE nao muda). PX21_F5_RECORTE_HW=0 volta ao geometry shader (conferencia).
        const bool viaGs = q.conv[7] > 1.5f && d.capacidades().geometria && false;
        const uint64_t bits = q.cmd.pipeline.shaderBits | kF5Multi | (viaGs ? kF5Nativo : 0ull);
        const rhi::PipelineId pipe = pipelineGs(q.cmd.pipeline, bits, cor != 0, prof != 0, true, q.costas);
        if (pipe && n && recorteJogo(q.cmd.scissor, alXj)) {
            // PX21 V80ti (skinning na placa): as paletas dos ossos vao no MESMO buffer, depois das constantes dos lotes (4 KB cada,
            // zero no que a paleta nao tem, como a leitura da memoria da VU0 na CPU); cada lote na pose fixa recebe nos .w livres
            // (px21skinplaca::kSlotW) a linha (QW, contada do comeco do buffer) onde comeca cada paleta. Paleta repetida vai 1 vez.
            thread_local std::vector<const std::vector<uint8_t> *> pals; pals.clear();
            for (const Familia5Draw &f : q.lotes) if (f.skin) for (uint32_t s = 0; s < f.skin->nPaletas; ++s) {
                const std::vector<uint8_t> *pp = f.skin->paletas[s].get();
                if (std::find(pals.begin(), pals.end(), pp) == pals.end()) pals.push_back(pp);
            }
            const size_t bytesLotes = q.lotes.size() * 192u, bytesPal = pals.size() * size_t(px21skinplaca::kLinhasPaleta) * 16u;
            // PX21 V81s: UM pedaco so da memoria da placa para as quatro partes do grupo (antes: quatro pedidos com trava), e cada registro montado na
            // memoria comum e copiado inteiro (a memoria da placa e feita para escrita corrida: pedacinhos fora de ordem custam caro)
            struct Cmd { uint32_t count, instanceCount, firstIndex; int32_t baseVertex; uint32_t baseInstance; };
            const auto a256 = [](size_t x) { return (x + 255u) & ~size_t(255u); };
            const size_t deConv = a256(bytesLotes + bytesPal), deReg = deConv + 256u, deCmd = deReg + a256(sizeof(DesenhoGs));
            const auto tudo = d.transiente(deCmd + q.lotes.size() * sizeof(Cmd), 256);
            const auto parte = [&](size_t o) { auto x = tudo; x.desloc += o; x.ptr = static_cast<uint8_t *>(tudo.ptr) + o; return x; };
            const auto tc = tudo;   // constantes de cada lote (binding 2) + paletas (V80ti)
            for (size_t i = 0; i < q.lotes.size(); ++i) {
                alignas(16) uint8_t dst[192];
                std::memcpy(dst, q.lotes[i].constantes, 192);
                if (const auto &sk = q.lotes[i].skin) for (uint32_t s = 0; s < sk->nPaletas; ++s) {
                    const size_t k = size_t(std::find(pals.begin(), pals.end(), sk->paletas[s].get()) - pals.begin());
                    const int32_t base = int32_t(q.lotes.size() * 12u + k * px21skinplaca::kLinhasPaleta);
                    std::memcpy(dst + px21skinplaca::kSlotW[s] * 4u, &base, 4);
                }
                std::memcpy(static_cast<uint8_t *>(tc.ptr) + i * 192u, dst, 192);
            }
            for (size_t k = 0; k < pals.size(); ++k) {
                uint8_t *dst = static_cast<uint8_t *>(tc.ptr) + bytesLotes + k * size_t(px21skinplaca::kLinhasPaleta) * 16u;
                const size_t n = pals[k] ? std::min<size_t>(pals[k]->size(), size_t(px21skinplaca::kLinhasPaleta) * 16u) : 0u;
                if (n) std::memcpy(dst, pals[k]->data(), n);
                std::memset(dst + n, 0, size_t(px21skinplaca::kLinhasPaleta) * 16u - n);
            }
            const auto tv = parte(deConv); std::memcpy(tv.ptr, q.conv, 32);   // conversao (binding 0)
            const auto tr = parte(deReg); DesenhoGs reg; registro(reg, q.pass, q.cmd); // registro (binding 1)
            tremer(reg, cor, q.cmd, true); if (!viaGs) guardarMov(ent); // V80zj
            const bool temCel = celDoDesenho(reg, cor, q.cmd.pipeline.blend.enable, true, false, q.cmd.pipeline.depthTest == false || q.cmd.pipeline.depthFunc == DepthFunc::Always, q.cmd.pipeline.depthWrite); // V80xw
            std::memcpy(tr.ptr, &reg, sizeof reg);
            const auto ti = parte(deCmd);
            thread_local std::vector<Cmd> listaCmd; listaCmd.resize(q.lotes.size()); Cmd *c = listaCmd.data(); uint32_t nc = 0;
            for (size_t i = 0; i < q.lotes.size(); ++i) if (ent[i].nIndices) c[nc++] = {ent[i].nIndices, 1u, ent[i].primeiroIndice, int32_t(ent[i].baseVertice), uint32_t(i)};
            if (nc) std::memcpy(ti.ptr, c, nc * sizeof(Cmd));
            // V80yb: casca do contorno dos personagens (so lotes com ossos, opacos, da cena 3D), desenhada ANTES do modelo
            if (const float px = contornoPersonagens(); px > 0.0f && !hud && cor && cor == cena3d && !q.cmd.pipeline.blend.enable && q.cmd.pipeline.depthTest && q.cmd.pipeline.depthWrite && !viaGs) {
                thread_local std::vector<Cmd> cs; cs.clear();
                for (uint32_t i = 0; i < nc; ++i) if (q.lotes[c[i].baseInstance].skin) cs.push_back(c[i]);
                const rhi::PipelineId pc2 = cs.empty() ? 0 : pipelineGs(q.cmd.pipeline, bits | kF5Contorno, cor != 0, prof != 0, true, q.costas);
                if (pc2) {
                    const bool maiorPerto = q.cmd.pipeline.depthFunc == DepthFunc::GEqual || q.cmd.pipeline.depthFunc == DepthFunc::Greater;
                    auto tr2 = d.transiente(sizeof(DesenhoGs), 16); DesenhoGs r2 = reg; r2.cel = maiorPerto ? px : -px; std::memcpy(tr2.ptr, &r2, sizeof r2); // V81s
                    rhi::Lista &l2 = L(); l2.pipeline(pc2);
                    rhi::Ligacao g; g.vertices[0] = arenaV; g.indices = arenaI; g.indices32 = true;
                    g.constantes = tv.buffer; g.deslocConstantes = tv.desloc; g.bytesConstantes = 32;
                    g.armazenamento[0] = tr2.buffer; g.deslocArmazenamento[0] = tr2.desloc; g.bytesArmazenamento[0] = sizeof(DesenhoGs);
                    g.armazenamento[1] = tc.buffer; g.deslocArmazenamento[1] = tc.desloc; g.bytesArmazenamento[1] = bytesLotes + bytesPal;
                    g.ligaTexturas = true; g.texturas[0] = indice(q.cmd.texture, q.cmd.linear, q.cmd.wrapU, q.cmd.wrapV);
                    g.texturas[1] = indice(q.cmd.palette, false, Wrap::Clamp, Wrap::Clamp);
                    const PcGs pcg{0u}; std::memcpy(g.empurradas, &pcg, sizeof pcg); g.nEmpurradas = sizeof pcg;
                    l2.ligar(g);
                    const uint32_t ml = d.capacidades().maxLotes;
                    for (const Cmd &x : cs) {
                        if (ml && q.lotes.size() > ml) { // fatias (OpenGL 3.3), como abaixo
                            const size_t ini = (x.baseInstance / ml) * size_t(ml), fim = std::min(q.lotes.size(), ini + ml);
                            rhi::Ligacao f; f.armazenamento[1] = tc.buffer; f.deslocArmazenamento[1] = tc.desloc + ini * 192u; f.bytesArmazenamento[1] = (fim - ini) * 192u;
                            l2.ligar(f); l2.desenharIndexado(x.count, 1, x.firstIndex, x.baseVertex, x.baseInstance - uint32_t(ini));
                        } else l2.desenharIndexado(x.count, 1, x.firstIndex, x.baseVertex, x.baseInstance);
                    }
                    
                }
            }
            rhi::Lista &l = L();
            // V80zzv: algum lote deste grupo recebe luz por pixel? (a mesma conta do vLit do shader)
            size_t comLuz = 0, semLuz = 0;
            for (size_t i = 0; i < q.lotes.size(); ++i) if (ent[i].nIndices) { int32_t mo[2]; std::memcpy(mo, q.lotes[i].constantes + 28, 8); ++((mo[1] != 0 && (mo[0] & 2) == 0) ? comLuz : semLuz); }
            if (comLuz && semLuz) ++curtoContas[3];
            l.pipeline(viaGs ? pipe : pipelineCurto(pipe, q.cmd, bits, comLuz == 0, !temCel, cor != 0, prof != 0, q.costas));
            rhi::Ligacao lg; lg.vertices[0] = arenaV; lg.indices = arenaI; lg.indices32 = true;
            lg.constantes = tv.buffer; lg.deslocConstantes = tv.desloc; lg.bytesConstantes = 32;
            lg.armazenamento[0] = tr.buffer; lg.deslocArmazenamento[0] = tr.desloc; lg.bytesArmazenamento[0] = sizeof(DesenhoGs);
            lg.armazenamento[1] = tc.buffer; lg.deslocArmazenamento[1] = tc.desloc; lg.bytesArmazenamento[1] = bytesLotes + bytesPal; // V80ti: + paletas
            lg.ligaTexturas = true; lg.texturas[0] = indice(q.cmd.texture, q.cmd.linear, q.cmd.wrapU, q.cmd.wrapV);
            lg.texturas[1] = indice(q.cmd.palette, false, Wrap::Clamp, Wrap::Clamp);
            const PcGs pc{0u}; std::memcpy(lg.empurradas, &pc, sizeof pc); lg.nEmpurradas = sizeof pc;
            l.ligar(lg);
            const uint32_t maxLotes = d.capacidades().maxLotes; // V80qp: fatias (OpenGL 3.3: blocos uniformes de 80 lotes)
            const rhi::PipelineId pAlfa = passadaAlfa(q.cmd.pipeline, bits, cor != 0, prof != 0, q.costas); // V81w: 0 em toda placa de PC
            for (int vez = 0; vez < (pAlfa ? 2 : 1); ++vez) {
            if (vez) l.pipeline(pAlfa);
            if (maxLotes && q.lotes.size() > maxLotes) {
                for (size_t ini = 0; ini < q.lotes.size(); ini += maxLotes) {
                    const size_t fim = std::min(q.lotes.size(), ini + maxLotes);
                    rhi::Ligacao f; f.armazenamento[1] = tc.buffer; f.deslocArmazenamento[1] = tc.desloc + ini * 192u; f.bytesArmazenamento[1] = (fim - ini) * 192u;
                    l.ligar(f);
                    for (uint32_t i = 0; i < nc; ++i) if (c[i].baseInstance >= ini && c[i].baseInstance < fim)
                        l.desenharIndexado(c[i].count, 1, c[i].firstIndex, c[i].baseVertex, c[i].baseInstance - uint32_t(ini));
                }
            } else if (d.capacidades().indiretoMultiplo) l.desenharIndireto(ti.buffer, ti.desloc, nc, true);
            else for (uint32_t i = 0; i < nc; ++i) l.desenharIndexado(c[i].count, 1, c[i].firstIndex, c[i].baseVertex, c[i].baseInstance);
            }
             
            sujou(cor);
        }
        q.lotes.clear();
    }
    void antesDeOutra() { enviarF5(); } // qualquer outra operacao manda os lotes antes (mantem a ordem)

    static rhi::PipelineGraficoDesc descNativo(const ProgN &p, const PipelineDesc &pd, bool cor, bool prof) { // V80xk (saiu do submit)
            rhi::PipelineGraficoDesc g; g.nome = "nativo";
        g.shaders.push_back({rhi::Estagio::Vertice, p.vs, {}, "nativo_v"}); g.shaders.push_back({rhi::Estagio::Pixel, p.fs, {}, "nativo_p"});
        for (int b = 0; b < 2; ++b) if (pd.layout.stride[b]) g.fluxos.push_back({pd.layout.stride[b], pd.layout.perInstance[b]});
        for (const VertexAttrib &a : pd.layout.attribs) {
            rhi::FormatoAtributo f = rhi::FormatoAtributo::F4;
            switch (a.format) { case AttribFormat::Float1: f = rhi::FormatoAtributo::F1; break; case AttribFormat::Float2: f = rhi::FormatoAtributo::F2; break;
                                case AttribFormat::Float3: f = rhi::FormatoAtributo::F3; break; case AttribFormat::UByte4Norm: f = rhi::FormatoAtributo::U8x4Norm; break;
                                case AttribFormat::UByte4: f = rhi::FormatoAtributo::U8x4; break; case AttribFormat::Short4Norm: f = rhi::FormatoAtributo::I16x4Norm; break;
                                case AttribFormat::UInt4: f = rhi::FormatoAtributo::U32x4; break; default: break; }
            g.atributos.push_back({a.location, a.binding, f, a.offset});
        }
        g.prim = prim(pd.prim);
        if (pd.blend.enable) { g.mistura.liga = true; g.mistura.op = operacao(pd.blend.op); g.mistura.opA = g.mistura.op;
                               g.mistura.src = fatorN(pd.blend.src); g.mistura.dst = fatorN(pd.blend.dst); g.mistura.srcA = fatorN(pd.blend.srcAlpha); g.mistura.dstA = fatorN(pd.blend.dstAlpha); }
        g.testeProf = pd.depthTest; g.escreveProf = pd.depthWrite; g.comparaProf = comparacao(pd.depthFunc);
        g.descartaCostas = pd.cull == CullMode::Back; g.mascaraCor = pd.colorMask;
        if (cor) g.formatosCor.push_back(rhi::Formato::RGBA8);
        g.temProfundidade = prof;
            return g;
    }
};
inline void faixaRgba(const std::vector<uint32_t> &v, size_t n, uint8_t &lo, uint8_t &hi) {
    uint32_t a = 255u, b = 0u; for (size_t i = 0; i < n; ++i) { const uint32_t x = v[i] >> 24; a = std::min(a, x); b = std::max(b, x); } lo = uint8_t(a); hi = uint8_t(b);
}
std::array<rhi::PipelineId, 3> pipelinesMovimento(rhi::Dispositivo &d); // V80zo (px21_gravador_tela.cpp)

} // namespace px21gfx
