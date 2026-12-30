#pragma once
// PX21 V80xv (pedido do usuario 20/12/2026): TESTE AUTOMATICO DA VIBRACAO, so nos controles do tipo Switch Pro. Alguns deles (copias, como o
// EasySMX) aceitam a ordem de vibrar mas ignoram a forca: so ligam e desligam. O controle nao informa isso, entao o jogo mede: na primeira
// vez que ele e ligado, um toque fraco e um forte, sentidos pelo acelerometro do proprio controle. Iguais = liga/desliga; o forte balancou
// mais = forca variavel; duvida (controle na mao balancando, sem sensor) = forca variavel agora e mede de novo na proxima conexao.
// O resultado fica em config/controllers.ini, por controle; apagar a linha mede de novo. O endereco do aparelho nunca e gravado (so um
// codigo tirado dele). Portavel: C++17, sem SDL aqui dentro (quem le o sensor e liga o motor e px21_janela.cpp).
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <string>
#include <vector>

namespace px21testevib {
enum Resultado : int { Duvida = 0, LigaDesliga = 1, Variavel = 2 };

// balanco de um trecho: o maior RMS da mudanca entre amostras, em janelas de 100 ms (o maior, porque o motor pode comecar atrasado)
struct Balanco {
    uint32_t ini = 0; double soma = 0, maior = 0; int n = 0; float a[3] = {}; bool tem = false;
    void fechar() { if (n >= 4) maior = std::max(maior, std::sqrt(soma / n)); soma = 0; n = 0; }
    void amostra(uint32_t t, const float *v) {
        if (tem && v[0] == a[0] && v[1] == a[1] && v[2] == a[2]) return; // a mesma leitura de novo
        if (!tem || t - ini >= 100u) { fechar(); ini = t; }
        if (tem) { double d = 0; for (int i = 0; i < 3; ++i) d += double(v[i] - a[i]) * double(v[i] - a[i]); soma += d; ++n; }
        for (int i = 0; i < 3; ++i) a[i] = v[i];
        tem = true;
    }
};
inline Resultado decidir(double parado, double fraco, double forte) {
    if (forte < 0.25 || forte < parado * 3.0) return Duvida; // m/s2: nao se sentiu nada, ou o controle ja balancava
    const double r = (forte - parado) / std::max(fraco - parado, 0.01);
    return r > 0.75 && r < 1.3 ? LigaDesliga : r > 1.7 ? Variavel : Duvida;
}

// um teste por porta. forca(): o que mandar ao motor agora (0..255), enquanto ativo()
struct Teste {
    int passo = -1; uint32_t desde = 0; bool fila = false; Balanco b[3]; Resultado saiu = Duvida;
    bool ativo() const { return passo >= 0; }
    void comecar(uint32_t agora, bool comFila) { *this = Teste{}; passo = 0; desde = agora; fila = comFila; }
    // parado 600 ms; fraco e silencio; forte e silencio. Com fila (Linux sem acesso direto) o driver atrasa ate 0,7 s: silencio maior.
    // A medida vai ate o fim do silencio, para pegar o toque atrasado. Devolve true no instante em que termina.
    bool andar(uint32_t agora, const float *v) {
        if (passo < 0) return false;
        b[passo].amostra(agora, v);
        if (agora - desde < (passo == 0 ? 600u : fila ? 1700u : 800u)) return false;
        b[passo].fechar(); desde = agora;
        if (++passo < 3) return false;
        passo = -1; saiu = decidir(b[0].maior, b[1].maior, b[2].maior); return true;
    }
    uint32_t forca(uint32_t agora) const { return passo <= 0 || agora - desde >= (fila ? 500u : 300u) ? 0u : passo == 1 ? 80u : 255u; }
};

inline std::string codigo(const std::string &endereco, unsigned vid, unsigned pid) { // sem endereco (cabo): o modelo
    char m[24]; std::snprintf(m, sizeof m, "%04x:%04x", vid, pid);
    uint64_t h = 1469598103934665603ull; for (const char ch : (endereco.empty() ? std::string(m) : "px21" + endereco)) { h ^= uint8_t(ch); h *= 1099511628211ull; }
    char s[16]; std::snprintf(s, sizeof s, "%08x", unsigned(h ^ (h >> 32))); return s;
}
inline std::string apara(std::string s) {
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.pop_back();
    size_t a = 0; while (a < s.size() && (s[a] == ' ' || s[a] == '\t')) ++a;
    return s.substr(a);
}
inline Resultado ler(const std::filesystem::path &arq, const std::string &cod) {
    if (arq.empty()) return Duvida;
    std::ifstream f(arq); std::string l; bool meu = false;
    while (std::getline(f, l)) {
        l = apara(l); if (l.empty() || l[0] == ';' || l[0] == '#') continue;
        if (l[0] == '[') { meu = l == "[controle " + cod + "]"; continue; }
        const size_t eq = l.find('='); if (!meu || eq == std::string::npos || apara(l.substr(0, eq)) != "vibracao") continue;
        const std::string v = apara(l.substr(eq + 1)); return v == "liga_desliga" ? LigaDesliga : v == "variavel" ? Variavel : Duvida;
    }
    return Duvida;
}
inline bool gravar(const std::filesystem::path &arq, const std::string &cod, std::string nome, Resultado r) {
    if (arq.empty() || r == Duvida) return false;
    for (char &c : nome) if (uint8_t(c) < 32) c = ' ';
    std::vector<std::string> linhas; std::string l; bool pula = false;
    { std::ifstream f(arq); while (std::getline(f, l)) { const std::string x = apara(l); if (!x.empty() && x[0] == '[') pula = x == "[controle " + cod + "]"; if (!pula) linhas.push_back(l); } }
    if (linhas.empty()) linhas.push_back("; Vibracao medida em cada controle. Apague um bloco para medir de novo.");
    while (!linhas.empty() && apara(linhas.back()).empty()) linhas.pop_back();
    std::error_code ec; std::filesystem::path tmp = arq; tmp += ".novo";
    { std::ofstream f(tmp, std::ios::trunc); for (const auto &x : linhas) f << x << '\n';
      f << "\n[controle " << cod << "]\nnome = " << nome << "\nvibracao = " << (r == LigaDesliga ? "liga_desliga" : "variavel") << '\n'; f.flush(); if (!f) return false; }
    std::filesystem::rename(tmp, arq, ec); return !ec;
}
} // namespace px21testevib
