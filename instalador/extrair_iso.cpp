// PX21 V80zr (etapa 20): instalador, parte 1: monta "dados" e "CGs" a partir da ISO de quem instala (Ben 10: Protector of Earth, SLUS-216.61).
// So le a ISO. Nada do jogo vem junto com este programa: ele so conhece nomes, tamanhos e somas de conferencia.
// C++17 puro (Windows, Linux e Mac). Uso: extrair_iso jogo.iso pasta_do_jogo [--conferir]
//   --aceitar-modificada = nao recusa ISO com dados trocados
//   --conferir = nao grava: compara com o que ja esta na pasta
#include "px21_args_win.h" // V81w
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <stdexcept>
#include <string>
#include <vector>
namespace fs = std::filesystem;
namespace {
constexpr uint64_t kSetor = 2048, kSoma = 0xe59f497134682ce6ull; // kSoma: conteudo da ISO americana original
struct Erro : std::runtime_error { using std::runtime_error::runtime_error; };
uint32_t le32(const uint8_t *p) { return uint32_t(p[0]) | uint32_t(p[1]) << 8 | uint32_t(p[2]) << 16 | uint32_t(p[3]) << 24; }
std::string maiusculas(std::string s) { for (char &c : s) c = char(std::toupper(static_cast<unsigned char>(c))); return s; }
struct Item { std::string nome; uint64_t inicio = 0, bytes = 0; };
class Iso {
public:
    explicit Iso(const fs::path &p) : m_f(p, std::ios::binary) {
        if (!m_f) throw Erro("nao consegui abrir a ISO");
        m_total = fs::file_size(p); uint8_t d[kSetor]; ler(16 * kSetor, d, kSetor);
        if (d[0] != 1 || std::memcmp(d + 1, "CD001", 5) != 0) throw Erro("este arquivo nao e uma ISO de DVD (ISO 9660)");
        andar("", le32(d + 158), le32(d + 166), 0);
    }
    void ler(uint64_t onde, void *para, uint64_t n) {
        if (onde > m_total || n > m_total - onde) throw Erro("a ISO esta incompleta (faltam dados no fim)");
        m_f.seekg(std::streamoff(onde)); m_f.read(static_cast<char *>(para), std::streamsize(n)); if (!m_f) throw Erro("falha ao ler a ISO");
    }
    const Item &achar(const std::string &nome) const { for (const Item &i : m_itens) if (i.nome == nome) return i; throw Erro("a ISO nao tem " + nome + ": precisa ser a versao americana (SLUS-216.61)"); }
private:
    void andar(const std::string &pasta, uint32_t setor, uint32_t bytes, int nivel) {
        if (nivel > 8 || bytes > (16u << 20)) throw Erro("pastas da ISO invalidas");
        std::vector<uint8_t> b(bytes); if (bytes) ler(uint64_t(setor) * kSetor, b.data(), bytes);
        for (size_t p = 0; p < b.size();) {
            const size_t t = b[p]; if (t == 0) { p = (p / kSetor + 1) * kSetor; continue; } // o resto do setor e vazio
            if (t < 34 || p + t > b.size() || size_t(b[p + 32]) + 33 > t) throw Erro("pastas da ISO invalidas");
            std::string n(reinterpret_cast<const char *>(&b[p + 33]), b[p + 32]);
            if (!(n.size() == 1 && (n[0] == 0 || n[0] == 1))) {
                if (const size_t v = n.find(';'); v != std::string::npos) n.resize(v);
                n = pasta + maiusculas(n);
                if (b[p + 25] & 2) andar(n + "/", le32(&b[p + 2]), le32(&b[p + 10]), nivel + 1); else m_itens.push_back({n, uint64_t(le32(&b[p + 2])) * kSetor, le32(&b[p + 10])});
            }
            p += t;
        }
    }
    std::ifstream m_f; uint64_t m_total = 0; std::vector<Item> m_itens;
};
class Montador {
public:
    Montador(Iso &i, fs::path d, bool c) : m_i(i), m_d(std::move(d)), m_conferir(c) {}
    size_t feitos = 0, prontos = 0, diferentes = 0; uint64_t bytes = 0;
    void copiar(uint64_t onde, uint64_t n, const fs::path &rel) {
        const fs::path p = m_d / rel; m_b.resize(size_t(4) << 20);
        if (m_conferir) {
            std::ifstream a(p, std::ios::binary); bool ok = bool(a) && fs::file_size(p) == n; std::vector<char> c(m_b.size());
            for (uint64_t k = 0; ok && k < n;) { const uint64_t q = std::min<uint64_t>(m_b.size(), n - k); m_i.ler(onde + k, m_b.data(), q); a.read(c.data(), std::streamsize(q)); ok = bool(a) && std::memcmp(c.data(), m_b.data(), size_t(q)) == 0; k += q; }
            if (ok) ++prontos; else { ++diferentes; std::printf("DIFERENTE %s\n", rel.string().c_str()); } return;
        }
        std::error_code e; if (fs::file_size(p, e) == n && !e) { ++prontos; return; } // ja copiado (instalacao retomada)
        fs::create_directories(p.parent_path()); fs::path novo = p; novo += ".novo"; // so ganha o nome certo quando termina: queda de luz nao deixa arquivo pela metade
        { std::ofstream s(novo, std::ios::binary | std::ios::trunc); if (!s) throw Erro("nao consegui criar " + p.string());
          for (uint64_t k = 0; k < n;) { const uint64_t q = std::min<uint64_t>(m_b.size(), n - k); m_i.ler(onde + k, m_b.data(), q); s.write(m_b.data(), std::streamsize(q)); k += q; }
          s.close(); if (!s) throw Erro("falha ao gravar " + p.string() + " (disco cheio?)"); }
        fs::rename(novo, p); ++feitos; bytes += n;
    }
    void gravar(const uint8_t *q, size_t n, const fs::path &rel) {
        const fs::path p = m_d / rel; { std::ifstream a(p, std::ios::binary); std::vector<uint8_t> c(n); if (a && fs::file_size(p) == n && a.read(reinterpret_cast<char *>(c.data()), std::streamsize(n)) && std::memcmp(c.data(), q, n) == 0) { ++prontos; return; } }
        if (m_conferir) { ++diferentes; std::printf("DIFERENTE %s\n", rel.string().c_str()); return; }
        fs::create_directories(p.parent_path()); fs::path novo = p; novo += ".novo"; { std::ofstream s(novo, std::ios::binary | std::ios::trunc); s.write(reinterpret_cast<const char *>(q), std::streamsize(n)); s.close(); if (!s) throw Erro("falha ao gravar " + p.string()); }
        fs::rename(novo, p); ++feitos; bytes += n;
    }
    void copiar(const std::string &nome, const fs::path &rel) { const Item &i = m_i.achar(nome); copiar(i.inicio, i.bytes, rel); }
private:
    Iso &m_i; fs::path m_d; bool m_conferir; std::vector<char> m_b;
};
// soma de conferencia do conteudo (8 bytes por vez; rapida): so para reconhecer a ISO original, nao e seguranca
uint64_t soma(Iso &iso, const std::vector<Item> &itens) {
    uint64_t h = 0xcbf29ce484222325ull; std::vector<uint8_t> b(size_t(4) << 20);
    for (const Item &i : itens) for (uint64_t k = 0; k < i.bytes;) {
        const size_t q = size_t(std::min<uint64_t>(b.size(), i.bytes - k)); iso.ler(i.inicio + k, b.data(), q); size_t p = 0; k += q;
        for (; p + 8 <= q; p += 8) { h = (h ^ (uint64_t(le32(&b[p])) | uint64_t(le32(&b[p + 4])) << 32)) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; }
        for (; p < q; ++p) h = (h ^ b[p]) * 0x100000001b3ull;
    }
    return h;
}
bool nomeSeguro(const std::string &n) { return !n.empty() && n[0] != '.' && std::all_of(n.begin(), n.end(), [](unsigned char c) { return std::isalnum(c) || c == '_' || c == '-' || c == '.'; }); }
}
int main(int argc, char **argv) try {
    px21Argumentos(argc, argv); std::setvbuf(stdout, nullptr, _IONBF, 0); // V81w
    if (argc < 3) { std::printf("uso: extrair_iso jogo.iso pasta_do_jogo [--conferir]\n"); return 2; }
    bool conferir = false, aceitar = false; for (int i = 3; i < argc; ++i) { const std::string a = argv[i]; if (a == "--conferir") conferir = true; else if (a == "--aceitar-modificada") aceitar = true; else throw Erro("opcao desconhecida: " + a); } const fs::path dst = fs::u8path(argv[2]);
    Iso iso(fs::u8path(argv[1])); const Item elf = iso.achar("SLUS_216.61"), dir = iso.achar("GAME.DIR"), wad = iso.achar("GAME.WAD"), snd = iso.achar("MODULES/LIBSD.IRX");
    // indice: quantidade; depois nome[64], bytes, setor dentro do GAME.WAD
    if (dir.bytes < 4 || dir.bytes > (4u << 20)) throw Erro("GAME.DIR invalido"); std::vector<uint8_t> d(static_cast<size_t>(dir.bytes)); iso.ler(dir.inicio, d.data(), dir.bytes);
    const uint32_t n = le32(d.data()); if (n == 0 || 4 + uint64_t(n) * 72 > dir.bytes) throw Erro("GAME.DIR invalido");
    std::vector<Item> itens; uint64_t total = 0;
    for (uint32_t i = 0; i < n; ++i) {
        const uint8_t *p = &d[4 + size_t(i) * 72]; Item it; it.nome.assign(reinterpret_cast<const char *>(p), size_t(std::find(p, p + 64, uint8_t(0)) - p));
        it.bytes = le32(p + 64); it.inicio = uint64_t(le32(p + 68)) * kSetor; // (dentro do GAME.WAD)
        if (!nomeSeguro(it.nome) || it.inicio > wad.bytes || it.bytes > wad.bytes - it.inicio) throw Erro("GAME.DIR aponta para fora do GAME.WAD: ISO danificada");
        it.inicio += wad.inicio; total += it.bytes; itens.push_back(std::move(it));
    }
    if (!aceitar) { std::printf("conferindo a ISO\n"); std::fflush(stdout); const uint64_t h = soma(iso, itens); // uma ISO dublada ou traduzida tem o mesmo programa e outros dados
        if (h != kSoma) { std::fprintf(stderr, "soma %llx\n", (unsigned long long)h); throw Erro("esta ISO tem arquivos trocados (dublagem, traducao ou copia com defeito): use a americana original. O portugues e a dublagem ja vem no port."); } }
    if (!conferir) { fs::create_directories(dst); if (fs::space(dst).available < total + (64u << 20)) std::printf("aviso: pouco espaco livre (a instalacao completa usa %llu MB)\n", (unsigned long long)(total >> 20)); }
    Montador m(iso, dst, conferir);
    
    { // o programa do jogo: precisa ser exatamente o americano (as funcoes do port foram feitas a partir dele)
        if (elf.bytes != 1464396) throw Erro("SLUS_216.61 diferente do esperado: a ISO precisa ser a americana, sem modificacoes");
        std::vector<uint8_t> b(size_t(elf.bytes)); iso.ler(elf.inicio, b.data(), b.size()); uint64_t h = 0xcbf29ce484222325ull; for (uint8_t c : b) h = (h ^ c) * 0x100000001b3ull;
        if (h != 0x707fe918e4839aeeull) throw Erro("SLUS_216.61 modificado (traducao ou remendo): use a ISO americana original");
        b[1293225] = '2'; // HEAPSIZE 23.0 -> 22.0 MB: o valor com que o port sempre rodou
        m.gravar(b.data(), b.size(), fs::path("dados") / "slus_216.61");
    }
    m.copiar("SYSTEM.CNF", fs::path("dados") / "SYSTEM.CNF"); m.copiar("GAME.DIR", fs::path("dados") / "GAME.DIR");
    { uint8_t t[720]; if (snd.bytes < 0x4E68 + 720) throw Erro("LIBSD.IRX inesperado"); iso.ler(snd.inicio + 0x4E68, t, 720); // V80ya: tabela de eco do som
      if (le32(t) != 2 || le32(t + 28) != 0x3008) throw Erro("tabela de eco do som nao reconhecida: precisa ser a versao americana (SLUS-216.61)"); m.copiar(snd.inicio + 0x4E68, 720, fs::path("dados") / "som" / "reverb.bin"); }
    const bool pak = fs::exists(dst / "CGs" / "cgs.pak"); size_t k = 0; int ult = -1; // com as CGs prontas os .bik nao sao usados
    for (const Item &i : itens) {
        const bool cg = i.nome.size() > 4 && maiusculas(i.nome.substr(i.nome.size() - 4)) == ".BIK"; if (!(cg && pak)) m.copiar(i.inicio, i.bytes, fs::path(cg ? "CGs" : "dados") / i.nome);
        const int pc = int(++k * 100 / itens.size()); if (pc / 10 != ult) { ult = pc / 10; std::printf("%d%%\n", pc); std::fflush(stdout); }
    }
    if (!conferir) { const fs::path w = dst / "dados" / "GAME.WAD"; if (!fs::exists(w) || fs::file_size(w) != wad.bytes) { { std::ofstream s(w, std::ios::binary | std::ios::trunc); } fs::resize_file(w, wad.bytes); } } // vazio: o jogo so confere nome e tamanho
    else if (fs::file_size(dst / "dados" / "GAME.WAD") != wad.bytes) { ++m.diferentes; std::printf("DIFERENTE GAME.WAD (tamanho)\n"); }
    std::printf("%s: %zu copiados (%llu MB), %zu ja prontos, %zu diferentes; ELF de %llu bytes\n", conferir ? "conferido" : "pronto", m.feitos, (unsigned long long)(m.bytes >> 20), m.prontos, m.diferentes, (unsigned long long)elf.bytes);
    return m.diferentes ? 1 : 0;
} catch (const std::exception &e) { std::fprintf(stderr, "ERRO: %s\n", e.what()); return 1; }
