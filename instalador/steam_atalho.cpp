// PX21 V81v: atalho do jogo na Steam do LINUX (normal, Flatpak e Snap). Usado pelo Instalar.sh e pelo Desinstalar.sh; quem pergunta sao eles.
//   steam_atalho estado                              -> achou=N aberta=0/1 jogo=0/1 baixando=0/1 flatpak=0/1 modos="normal flatpak"
//   steam_atalho por NOME EXE PASTA ICONE ARTES GUARDA -> acrescenta o jogo e as 4 imagens; GUARDA lembra onde pos (para tirar depois)
//   steam_atalho tirar EXE GUARDA ARTES              -> tira so o que ele pos
// Regras: copia da lista antes (shortcuts.vdf.copia_ben10); os outros atalhos ficam byte a byte iguais; lista que nao se entende = nao mexe.
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <sys/stat.h>
#include <unistd.h>
#include "px21_steam_lista.h"
namespace fs = std::filesystem; using S = std::string;
struct Steam { fs::path pasta; S modo; };
static const char *kSuf[4] = {"p.png", ".png", "_hero.png", "_logo.png"}, *kArte[4] = {"capa.png", "deitada.png", "fundo.png", "logo.png"};
static S ler(const fs::path &p) { std::ifstream f(p, std::ios::binary); return {std::istreambuf_iterator<char>(f), {}}; }
static bool gravar(const fs::path &p, const S &d) { { std::ofstream o(p, std::ios::binary | std::ios::trunc); o.write(d.data(), std::streamsize(d.size())); o.close(); if (!o) return false; } return ler(p) == d; }
static bool trocar(const fs::path &vdf, const S &novo) { // grava ao lado, confere e so entao troca
    std::error_code ec; const fs::path real = fs::exists(vdf, ec) ? fs::canonical(vdf, ec) : vdf; fs::path t = real; t += ".ben10_novo"; if (!gravar(t, novo)) { fs::remove(t, ec); return false; }
    struct stat s{}; if (stat(real.c_str(), &s) == 0) chmod(t.c_str(), s.st_mode & 07777); fs::rename(t, real, ec); if (ec) { fs::remove(t, ec); return false; } return ler(vdf) == novo; }
static std::vector<Steam> steams() {
    std::vector<Steam> r; std::vector<fs::path> vistos; const char *h = std::getenv("HOME"); if (!h || !*h) return r; const fs::path H = h; std::error_code ec;
    const std::pair<const char *, const char *> onde[] = {{".local/share/Steam", "normal"}, {".steam/steam", "normal"}, {".steam/root", "normal"}, {".steam/debian-installation", "normal"},
        {".var/app/com.valvesoftware.Steam/.local/share/Steam", "flatpak"}, {".var/app/com.valvesoftware.Steam/data/Steam", "flatpak"}, {"snap/steam/common/.local/share/Steam", "snap"}};
    for (auto &[p, m] : onde) { const fs::path q = fs::canonical(H / p, ec); if (ec || !fs::is_directory(q / "userdata", ec) || std::find(vistos.begin(), vistos.end(), q) != vistos.end()) continue; vistos.push_back(q); r.push_back({q, m}); }
    return r; }
// de quem e a biblioteca: a marcada como ultima; a de entrada mais nova; a pasta mexida por ultimo
static uint32_t conta(const fs::path &steam) {
    std::error_code ec; const fs::path ud = steam / "userdata"; uint32_t nova = 0; fs::file_time_type quando{}; bool tem = false;
    for (fs::directory_iterator i(ud, ec), z; !ec && i != z; i.increment(ec)) { const S n = i->path().filename().string(); if (n == "0" || n.empty() || n.size() > 10 || n.find_first_not_of("0123456789") != S::npos) continue;
        std::error_code e2; const auto q = fs::last_write_time(i->path() / "config" / "localconfig.vdf", e2); const auto t = e2 ? fs::file_time_type::min() : q; if (!tem || t > quando) { tem = true; quando = t; nova = uint32_t(std::strtoul(n.c_str(), nullptr, 10)); } }
    const auto l = px21steam::contas(ler(steam / "config" / "loginusers.vdf")); auto ha = [&](uint32_t id) { std::error_code e; return id && fs::exists(ud / std::to_string(id), e); };
    for (auto &x : l) if (x.recente && ha(x.id)) return x.id;
    uint32_t r = 0; unsigned long long h = 0; for (auto &x : l) if (ha(x.id) && x.hora > h) { h = x.hora; r = x.id; }
    return r ? r : nova; }
struct Vivo { bool steam = false, jogo = false; };
static Vivo processos() { // so os desta pessoa
    Vivo v; std::error_code ec; const uid_t eu = getuid();
    for (fs::directory_iterator i("/proc", ec), z; !ec && i != z; i.increment(ec)) { const S n = i->path().filename().string(); if (n.find_first_not_of("0123456789") != S::npos) continue; struct stat s{}; if (stat(i->path().c_str(), &s) || s.st_uid != eu) continue;
        S c = ler(i->path() / "comm"); while (!c.empty() && c.back() == '\n') c.pop_back(); if (c == "steam") v.steam = true; else if (c == "reaper" && ler(i->path() / "cmdline").find("SteamLaunch") != S::npos) v.jogo = true; }
    return v; }
static int estado() {
    int achou = 0; bool bx = false; S modos; std::error_code ec; for (auto &s : steams()) { if (!conta(s.pasta)) continue; ++achou; modos += (modos.empty() ? "" : " ") + s.modo; for (fs::directory_iterator i(s.pasta / "steamapps" / "downloading", ec), z; !ec && i != z; i.increment(ec)) if (i->is_directory(ec)) bx = true; }
    const Vivo v = processos(); std::printf("achou=%d\naberta=%d\njogo=%d\nbaixando=%d\nmodos=\"%s\"\n", achou, v.steam, v.jogo, bx, modos.c_str()); return achou ? 0 : 3; }
static std::vector<S> outros(const S &v, uint32_t id) { std::vector<S> r; for (auto &i : px21steam::ler(v).itens) if (i.id != id) r.push_back(i.nome + '\n' + i.exe + '\n' + std::to_string(i.id)); return r; }
static int por(char **a) {
    const S nome = a[0], exe = S("\"") + a[1] + "\"", dir = S("\"") + a[2] + "\""; const fs::path artes = a[4], guarda = a[5]; std::error_code ec; S g = ler(guarda); int bons = 0, ruins = 0;
    for (auto &s : steams()) {
        const uint32_t c = conta(s.pasta); if (!c) continue; const fs::path cfg = s.pasta / "userdata" / std::to_string(c) / "config", vdf = cfg / "shortcuts.vdf", grid = cfg / "grid"; fs::create_directories(cfg, ec);
        const bool havia = fs::exists(vdf, ec); const S v = havia ? ler(vdf) : px21steam::vazia(); const auto L = px21steam::ler(v); if (!L.ok) { std::fprintf(stderr, "AVISO: a lista de atalhos da Steam (%s) tem um formato que nao reconheco; nao mexi nela\n", s.modo.c_str()); ++ruins; continue; }
        uint32_t id = 0; for (auto &i : L.itens) if (i.exe == exe && i.temId) id = i.id; // instalado de novo por cima: fica o que ja existe
        if (!id) {
            px21steam::Novo n; n.nome = nome; n.exe = exe; n.pasta = dir; n.icone = a[3]; n.id = id = px21steam::numeroNovo(L, exe, nome); const S novo = px21steam::acrescentar(v, n); fs::path copia = vdf; copia += ".copia_ben10";
            if (novo.empty() || (havia && !gravar(copia, v)) || !trocar(vdf, novo) || outros(v, id) != outros(ler(vdf), id)) { if (havia) trocar(vdf, v); std::fprintf(stderr, "AVISO: nao consegui gravar o atalho na Steam (%s); a lista ficou como estava\n", s.modo.c_str()); ++ruins; continue; }
        }
        fs::create_directories(grid, ec); int im = 0; for (int k = 0; k < 4; ++k) { const fs::path d = grid / (std::to_string(id) + kSuf[k]); const S x = ler(artes / kArte[k]); if (fs::exists(d, ec)) ++im; else im += !x.empty() && gravar(d, x); } // arte que ja existe nunca e trocada
        const S linha = std::to_string(id) + "|" + cfg.string() + "\n"; if (g.find(linha) == S::npos) g += linha; ++bons; std::printf("%s: numero %u, %d de 4 imagens, %zu outros atalhos iguais\n", s.modo.c_str(), id, im, L.itens.size());
    }
    if (bons) gravar(guarda, g); return bons ? 0 : ruins ? 1 : 3; }
static int tirar(char **a) {
    const S exe = S("\"") + a[0] + "\"", g = ler(a[1]); const fs::path artes = a[2]; std::error_code ec; int sobrou = 0;
    for (size_t p = 0; p < g.size();) { const size_t e = std::min(g.find('\n', p), g.size()); const S l = g.substr(p, e - p); p = e + 1; const size_t b = l.find('|'); if (b == S::npos) continue; const uint32_t id = uint32_t(std::strtoul(l.c_str(), nullptr, 10)); const fs::path cfg = l.substr(b + 1), vdf = cfg / "shortcuts.vdf"; if (!id || !fs::exists(vdf, ec)) continue;
        const S v = ler(vdf), n = px21steam::tirar(v, id, exe); bool certo = true; if (!n.empty()) certo = trocar(vdf, n); else { const auto L = px21steam::ler(v); certo = L.ok; for (auto &i : L.itens) if (i.id == id) certo = false; }
        if (!certo) { std::fprintf(stderr, "AVISO: nao consegui tirar o atalho da Steam; remova por ela: botao direito no jogo > Gerenciar > Remover\n"); ++sobrou; continue; }
        int im = 0; for (int k = 0; k < 4; ++k) { const fs::path d = cfg / "grid" / (std::to_string(id) + kSuf[k]); if (fs::exists(d, ec) && ler(d) == ler(artes / kArte[k]) && fs::remove(d, ec)) ++im; } std::printf("tirado: %s, %d imagens\n", n.empty() ? "ja nao estava na lista" : "atalho", im); }
    return sobrou ? 1 : 0; }
int main(int n, char **v) { const S c = n > 1 ? v[1] : ""; if (c == "estado") return estado(); if (c == "por" && n == 8) return por(v + 2); if (c == "tirar" && n == 5) return tirar(v + 2); std::fputs("uso: steam_atalho estado | por NOME EXE PASTA ICONE ARTES GUARDA | tirar EXE GUARDA ARTES\n", stderr); return 2; }
