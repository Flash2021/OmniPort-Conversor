// PX21 V80zr (instalador, parte 2): junta o codigo gerado da ISO da pessoa com as nossas mudancas (formato em criar_mudancas.py).
// Uso: aplicar_mudancas pasta_gerada mudancas.mud pasta_final. Cada arquivo e conferido no fim; qualquer diferenca = para com erro.
#include <cstdint>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <set>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>
namespace fs = std::filesystem;
namespace {
struct Erro : std::runtime_error { using std::runtime_error::runtime_error; };
std::string ler(const fs::path &p) { std::ifstream f(p, std::ios::binary); if (!f) throw Erro("falta o arquivo " + p.string()); return {std::istreambuf_iterator<char>(f), {}}; }
void gravar(const fs::path &p, const std::string &s) {
    { std::ifstream f(p, std::ios::binary); if (f && fs::file_size(p) == s.size() && std::string(std::istreambuf_iterator<char>(f), {}) == s) return; } // igual: a data fica e o compilador nao refaz
    std::ofstream f(p, std::ios::binary | std::ios::trunc); f.write(s.data(), std::streamsize(s.size())); f.close(); if (!f) throw Erro("falha ao gravar " + p.string());
}
std::vector<std::string_view> linhas(std::string_view s) { std::vector<std::string_view> r; for (size_t i = 0; i < s.size();) { size_t e = s.find('\n', i); e = e == s.npos ? s.size() : e + 1; r.push_back(s.substr(i, e - i)); i = e; } return r; }
std::string aplicar(const std::string &orig, std::string_view r, const std::string &nome) {
    const auto o = linhas(orig), c = linhas(r); std::string s; s.reserve(orig.size() + r.size()); size_t p = 0; // p = proxima linha do original
    for (size_t i = 0; i < c.size();) {
        char t = 0; unsigned long l = 0, n = 0; if (std::sscanf(std::string(c[i++]).c_str(), "%c%lu %lu", &t, &l, &n) != 3) throw Erro("mudanca invalida em " + nome);
        const size_t ate = t == 'd' ? l - 1 : l; if ((t != 'a' && t != 'd') || ate < p || ate > o.size()) throw Erro("mudanca fora do lugar em " + nome);
        for (; p < ate; ++p) s += o[p];
        if (t == 'd') { if (n > o.size() - p) throw Erro("mudanca fora do lugar em " + nome); p += n; }
        else { if (n > c.size() - i) throw Erro("mudanca cortada em " + nome); for (; n; --n) s += c[i++]; }
    }
    for (; p < o.size(); ++p) s += o[p];
    return s;
}
}
int main(int argc, char **argv) try {
    if (argc != 4) { std::printf("uso: aplicar_mudancas gerado mudancas.mud final\n"); return 2; }
    const fs::path g = fs::u8path(argv[1]), d = fs::u8path(argv[3]); const std::string m = ler(fs::u8path(argv[2])); fs::create_directories(d);
    if (m.rfind("PX21MUD1\n", 0) != 0) throw Erro("pacote de mudancas invalido");
    size_t k = 9, nm = 0; std::set<std::string> fora, tratados; std::string atual, texto;
    const auto linha = [&] { const size_t e = m.find('\n', k); if (e == m.npos) throw Erro("pacote de mudancas cortado"); std::string s = m.substr(k, e - k); k = e + 1; return s; };
    while (k < m.size()) {
        const std::string l = linha(); if (l.empty()) throw Erro("pacote de mudancas invalido"); const char t = l[0]; const size_t e = l.find(' '); const std::string n = l.substr(1, e == l.npos ? l.npos : e - 1);
        if (n.empty() || n.find_first_of("/\\:") != n.npos || n[0] == '.') throw Erro("nome invalido no pacote");
        if (t == '-') { fora.insert(n); continue; }
        if (e == l.npos) throw Erro("pacote de mudancas invalido");
        if (t == '~') { uint64_t h = 0xcbf29ce484222325ull; for (unsigned char c : texto) h = (h ^ c) * 0x100000001b3ull;
            if (n != atual || h != std::stoull(l.substr(e + 1), nullptr, 16)) throw Erro(n + ": resultado diferente do esperado (ISO ou gerador de outra versao)"); gravar(d / n, texto); tratados.insert(n); ++nm; continue; }
        const size_t b = std::stoull(l.substr(e + 1)); if ((t != '+' && t != '=') || b >= m.size() - k + 1) throw Erro("pacote de mudancas cortado");
        const std::string_view r(m.data() + k, b); k += b + 1; atual = n; texto = t == '+' ? std::string(r) : aplicar(ler(g / n), r, n);
    }
    size_t ni = 0; for (const auto &x : fs::directory_iterator(g)) { const std::string n = x.path().filename().string(); if (x.is_regular_file() && !fora.count(n) && !tratados.count(n)) { gravar(d / n, ler(x.path())); ++ni; } }
    std::printf("pronto: %zu com mudancas, %zu como sairam do gerador, %zu dispensados\n", nm, ni, fora.size()); return 0;
} catch (const std::exception &e) { std::fprintf(stderr, "ERRO: %s\n", e.what()); return 1; }
