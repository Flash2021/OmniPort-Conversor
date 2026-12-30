// PX21 V80pr (etapa 9f): ARQUIVO DE CONFIGURACAO (px21.ini). Hoje cada escolha (API de video, escala, widescreen, modos) e uma
// variavel de ambiente, o que um jogador comum nao usa. Aqui, na partida (antes de qualquer leitura de chave), o arquivo e lido e
// cada linha vira a variavel correspondente, SE ela ainda nao estiver definida (a variavel de ambiente continua ganhando: testes).
//
// Onde: $XDG_CONFIG_HOME/ben10-px21/px21.ini (ou ~/.config/ben10-px21/px21.ini) e, depois, ./px21.ini ao lado do executavel
// (o primeiro que definir uma chave vale). No Windows: %APPDATA%\ben10-px21\px21.ini. Linhas: "chave = valor"; '#' e ';' comentam.
//
// Chaves amigaveis (traduzidas):
//   api = automatico | opengl | opengl_compativel | opengl_es | vulkan | d3d11 | d3d12 | metal  (PX21_GFX_API / PX21_GL_COMPAT / PX21_GL_ES)
//   escala = 1..8                                                            (PX21_ESCALA)
//   proporcao = auto | 4_3 | 16_9 | 16_10 | 21_9 | 32_9  (V80rm, Hor+ de PC; ganha do "widescreen")  (PX21_PROPORCAO)
//   tela_cheia = sim | nao  (V80rn)                                          (PX21_TELA_CHEIA)
//   escala_imagem = desligada | fsr1  (V80ro, upscaler; vale na hora)       (PX21_ESCALA_IMAGEM)
//   widescreen = sim | nao  (antigo: sim = 16_9)                             (PX21_WIDESCREEN)
//   distancia_desenho = numero (multiplicador)                               (PX21_DISTANCIA_DESENHO)
//   limite_quadros = 0 | 30 | 40 | 60 | 75 | ...  (0 = taxa do monitor)       (PX21_LIMITE_QUADROS)
//   vsync = sim | nao   (nao: so junto com a interpolacao; ate la fica sim)  (PX21_VSYNC)
// Qualquer outra linha "PX21_ALGO = valor" passa direto (todas as chaves do projeto sao configuraveis por arquivo).
// Portavel: so C++17 (std::filesystem); setenv/_putenv_s por plataforma.
#pragma once
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace px21config {

inline std::string apara(std::string s) {
    size_t a = 0, b = s.size();
    while (a < b && std::isspace((unsigned char)s[a])) ++a;
    while (b > a && std::isspace((unsigned char)s[b - 1])) --b;
    return s.substr(a, b - a);
}
inline std::string minusculo(std::string s) { for (char &c : s) c = char(std::tolower((unsigned char)c)); return s; }

inline bool definir(const std::string &chave, const std::string &valor) {
    if (chave.empty()) return false;
    if (const char *atual = std::getenv(chave.c_str()); atual && *atual) return false; // a variavel de ambiente ganha (vazia = nao definida)
#if defined(_WIN32)
    return _putenv_s(chave.c_str(), valor.c_str()) == 0;
#else
    return setenv(chave.c_str(), valor.c_str(), 1) == 0;
#endif
}

// traduz as chaves amigaveis; devolve os pares (variavel, valor)
inline std::vector<std::pair<std::string, std::string>> traduzir(const std::string &chave0, const std::string &valor0) {
    const std::string chave = minusculo(chave0), valor = minusculo(valor0);
    std::vector<std::pair<std::string, std::string>> r;
    auto simNao = [&](const std::string &v) { return (v == "sim" || v == "1" || v == "yes" || v == "true" || v == "on") ? std::string("1") : std::string("0"); };
    if (chave == "api") {
        if (valor == "opengl_compativel" || valor == "opengl33" || valor == "opengl_3.3") { r.push_back({"PX21_GFX_API", "opengl"}); r.push_back({"PX21_GL_COMPAT", "1"}); }
        else if (valor == "opengl_es" || valor == "gles") { r.push_back({"PX21_GFX_API", "opengl"}); r.push_back({"PX21_GL_ES", "1"}); } // V80qs: Android
        else if (valor == "opengl") r.push_back({"PX21_GFX_API", "opengl"});
        else if (valor == "vulkan" || valor == "d3d11" || valor == "d3d12" || valor == "metal") r.push_back({"PX21_GFX_API", valor}); // V80qt: metal
        // automatico: nada (o jogo escolhe a melhor que funcionar)
    } else if (chave == "escala") r.push_back({"PX21_ESCALA", valor});
    else if (chave == "tela_cheia") r.push_back({"PX21_TELA_CHEIA", simNao(valor)}); // V80rn
    else if (chave == "escala_imagem") r.push_back({"PX21_ESCALA_IMAGEM", valor}); // V80ro
    else if (chave == "idioma") r.push_back({"PX21_IDIOMA", valor}); // V80zd: en, pt_br
    else if (chave == "vozes") r.push_back({"PX21_VOZES", valor}); // V80zg: en, pt_br
    else if (chave == "monitor") r.push_back({"PX21_MONITOR", valor}); // V80yv: indice do monitor (0 = principal)
    else if (chave == "proporcao") r.push_back({"PX21_PROPORCAO", valor}); // V80rl
    else if (chave == "logica_60") r.push_back({"PX21_LOGICA60", simNao(valor)}); // V80xv (antes PX21_LOGICA60, ainda aceita)
    else if (chave == "widescreen") r.push_back({"PX21_WIDESCREEN", simNao(valor)});
    else if (chave == "resolucao") r.push_back({"PX21_RESOLUCAO", valor == "original" ? std::string("0") : valor}); // V80wj: 720, 1080, 1440, 2160
    else if (chave == "texturas") r.push_back({"PX21_TEXTURAS", valor0}); // V80wh: subpasta de textures/
    else if (chave == "distancia_desenho") r.push_back({"PX21_DISTANCIA_DESENHO", valor});
    else if (chave == "geracao_quadros") r.push_back({"PX21_GERACAO_QUADROS", valor}); // V80zl: desligada, fsr, dlss, xess
    else if (chave == "antialiasing") r.push_back({"PX21_ANTIALIASING", simNao(valor)}); // V80xl
    else if (chave == "cel_personagens") r.push_back({"PX21_CEL_PERSONAGENS", valor}); // V80xw: 0, 1, 2, 3
    else if (chave == "cel_cenario") r.push_back({"PX21_CEL_CENARIO", valor});
    else if (chave == "cel_contornos") r.push_back({"PX21_CEL_CONTORNOS", valor});
    else if (chave == "cel_efeitos") r.push_back({"PX21_CEL_EFEITOS", valor});
    else if (chave == "filtro_anisotropico") r.push_back({"PX21_ANISOTROPICO", valor}); // V80xk4: 0, 4, 8, 16
    else if (chave == "limite_quadros") r.push_back({"PX21_LIMITE_QUADROS", valor}); // V80ql: 0 = sem limite (o do monitor)
    else if (chave == "vsync") r.push_back({"PX21_VSYNC", simNao(valor)});               // V80ql: desligado so com a interpolacao
    else if (chave.rfind("botao_", 0) == 0 || chave.rfind("tecla_", 0) == 0) { // V80wv: botao_cruz = a / tecla_cruz = X, Space
        std::string c = "PX21_" + chave; for (char &x : c) x = char(std::toupper((unsigned char)x)); r.push_back({c, chave[0] == 'b' ? valor : valor0}); }
    else if (chave0.rfind("PX21_", 0) == 0 || chave0.rfind("BEN10_", 0) == 0) r.push_back({chave0, valor0}); // chave do projeto, como esta
    return r;
}

inline int lerArquivo(const std::filesystem::path &p) {
    std::ifstream f(p);
    if (!f) return 0;
    int n = 0;
    std::string linha;
    while (std::getline(f, linha)) {
        const size_t c = linha.find_first_of("#;");
        if (c != std::string::npos) linha.resize(c);
        const size_t eq = linha.find('=');
        if (eq == std::string::npos) continue;
        const std::string chave = apara(linha.substr(0, eq)), valor = apara(linha.substr(eq + 1));
        for (const auto &kv : traduzir(chave, valor)) if (definir(kv.first, kv.second)) ++n;
    }
    std::fprintf(stderr, "[PX21-CONFIG-V80pr] %s: %d chave(s) aplicada(s)\n", p.string().c_str(), n);
    return n;
}

// PX21 V80xv: instalacao com o px21.ini antigo: passa as opcoes para o settings.ini (nomes novos, sem o "widescreen" que a proporcao
// substituiu) e guarda o antigo como px21.ini.antigo. Se nao der para gravar, o antigo fica como estava e e lido assim mesmo.
inline std::filesystem::path trazerAntigo(const std::filesystem::path &ini) {
    std::error_code ec; const auto velho = ini.parent_path() / "px21.ini";
    if (std::filesystem::exists(ini, ec) || !std::filesystem::exists(velho, ec)) return ini;
    std::vector<std::string> linhas; std::string l, larga; bool proporcao = false;
    { std::ifstream f(velho); while (std::getline(f, l)) {
        if (!l.empty() && l.back() == '\r') l.pop_back();
        const size_t c = l.find_first_of("#;"), eq = l.find('='); std::string k = eq < c && eq != std::string::npos ? minusculo(apara(l.substr(0, eq))) : std::string();
        if (k == "widescreen") { larga = minusculo(apara(l.substr(eq + 1, c == std::string::npos ? c : c - eq - 1))); continue; }
        if (k == "px21_logica60") l = "logica_60 =" + l.substr(eq + 1);
        if (k == "proporcao") proporcao = true;
        linhas.push_back(l); } if (f.bad()) return velho; }
    if (!proporcao && (larga == "sim" || larga == "1")) linhas.push_back("proporcao = 16_9");
    auto tmp = ini; tmp += ".novo";
    { std::ofstream f(tmp, std::ios::trunc); for (const auto &x : linhas) f << x << '\n'; f.flush(); if (!f) { f.close(); std::filesystem::remove(tmp, ec); return velho; } }
    std::filesystem::rename(tmp, ini, ec); if (ec) return velho;
    std::filesystem::rename(velho, ini.parent_path() / "px21.ini.antigo", ec);
    std::fprintf(stderr, "[PX21-CONFIG-V80xv] opcoes passadas para %s\n", ini.string().c_str());
    return ini;
}

// PX21 V80zzw (decisao do usuario 26/12/2026): PRIMEIRA ABERTURA. Tudo no Low ou desligado, 30 quadros, VSync ligado, logica a 60 desligada; proporcao e
// resolucao do monitor. Depois o Gravador mede a placa (px21_gravador.cpp, medirPlaca) e so baixa a resolucao, ligando a escala, se ela nao aguentar.
// So quando nao existe config nenhuma. O idioma fica de fora: o menu grava o do sistema; as vozes comecam em ingles.
inline bool primeiraVez(const std::filesystem::path &ini) {
    std::error_code ec; std::filesystem::create_directories(ini.parent_path(), ec);
    std::ofstream f(ini, std::ios::trunc); if (!f) return false;
    f << "api = automatico\nvsync = sim\nlimite_quadros = 30\nlogica_60 = nao\nproporcao = auto\ntela_cheia = nao\nresolucao = tela\nescala_imagem = desligada\ngeracao_quadros = desligada\n"
         "distancia_desenho = 1\ntexturas = Original\nfiltro_anisotropico = 0\nantialiasing = nao\ncel_personagens = 0\ncel_cenario = 0\ncel_contornos = 0\ncel_efeitos = 0\n";
    f.flush(); std::fprintf(stderr, "[PX21-CONFIG-V80zzw] primeira abertura: padroes gravados\n"); return bool(f);
}

// chamado no inicio do main (antes de qualquer getenv das chaves); exeDir = pasta do executavel
inline void carregar(const std::filesystem::path &exeDir) {
    if (const auto novo = px21pastas::ini(); !novo.empty()) { // PX21 V80wg: so o da instalacao; V80xv: settings.ini
        const auto ini = trazerAntigo(novo); std::error_code ec;
        if (!std::filesystem::exists(ini, ec) && primeiraVez(ini)) definir("PX21_PRIMEIRA_VEZ", "1"); // V80zzw
        if (std::filesystem::exists(ini, ec)) lerArquivo(ini);
        return; }
    std::vector<std::filesystem::path> locais;
#if defined(_WIN32)
    if (const char *ad = std::getenv("APPDATA")) locais.push_back(std::filesystem::path(ad) / px21jogo::kPastaAntiga / "px21.ini");
#else
    if (const char *xc = std::getenv("XDG_CONFIG_HOME"); xc && *xc) locais.push_back(std::filesystem::path(xc) / px21jogo::kPastaAntiga / "px21.ini");
    else if (const char *h = std::getenv("HOME")) locais.push_back(std::filesystem::path(h) / ".config" / px21jogo::kPastaAntiga / "px21.ini");
#endif
    if (!exeDir.empty()) locais.push_back(exeDir / "px21.ini");
    for (const auto &p : locais) { std::error_code ec; if (std::filesystem::exists(p, ec)) lerArquivo(p); }
}

} // namespace px21config
