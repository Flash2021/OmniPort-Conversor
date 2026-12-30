// PX21 V80zt: pacote unico do port. "criar" junta a pasta do jogo num arquivo bem compactado; "abrir" devolve os arquivos IDENTICOS (FNV de cada um).
//   pacotes criar pasta saida.dat pasta_bik     pacotes abrir pacote.dat pasta_do_jogo
// O que economiza: (1) .pak de textura/HUD: cada imagem sai do zstd e vai em LZMA; ao abrir, volta ao zstd (mesmo nivel = mesmos bytes, conferido
// ao criar); (2) cgs.pak: a trilha de som original (.som) NAO vai: e refeita dos .bik que sairam da ISO da pessoa; (3) o resto em LZMA quando ajuda.
// Formato: "PX21PCT1", u64 posicao do indice, u64 FNV do indice; pedacos; indice = arquivos {nome, bytes, modo, fnv, n} + pedacos {destino, bytes, tipo, posicao, guardado}
#include "../px21_args_win.h" // V81w
#include <algorithm>
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <functional>
#include <mutex>
#include <stdexcept>
#include <string>
#include <thread>
#include <vector>
#include <lzma.h>
#include <zstd.h>
namespace fs = std::filesystem; using u8 = uint8_t; using u32 = uint32_t; using u64 = uint64_t; using V = std::vector<u8>;
[[noreturn]] static void erro(const std::string &s) { throw std::runtime_error(s); }
static u64 fnv(const u8 *p, size_t n, u64 h = 0xcbf29ce484222325ull) { size_t i = 0; for (; i + 8 <= n; i += 8) { u64 w; std::memcpy(&w, p + i, 8); h = (h ^ w) * 0x9E3779B97F4A7C15ull; h ^= h >> 32; } for (; i < n; ++i) h = (h ^ p[i]) * 0x100000001b3ull; return h; }
template <class T> static T le(const V &b, size_t p) { T v; if (p > b.size() || b.size() - p < sizeof v) erro("pacote com defeito"); std::memcpy(&v, &b[p], sizeof v); return v; }
static V ler(const fs::path &p) { std::ifstream f(p, std::ios::binary); if (!f) erro(std::string("nao abriu ") + reinterpret_cast<const char *>(p.u8string().c_str())); f.seekg(0, std::ios::end); V b(size_t(f.tellg())); f.seekg(0); f.read(reinterpret_cast<char *>(b.data()), std::streamsize(b.size())); if (!f) erro("leitura incompleta"); return b; }
// ---- LZMA2 cru com ajuste por tipo (blocos de 16 bytes das texturas; amostras de 16 bits do som)
static lzma_options_lzma op(int j) { lzma_options_lzma o; lzma_lzma_preset(&o, 9 | LZMA_PRESET_EXTREME); o.dict_size = 1u << 26; if (j == 1) { o.lc = 0; o.lp = 3; o.pb = 3; } else if (j >= 2) { o.lc = 3; o.lp = 1; o.pb = 1; } return o; }
static void filtros(int j, lzma_options_lzma &o, lzma_options_delta &d, lzma_filter f[3]) { int k = 0; if (j == 3) { d = {}; d.type = LZMA_DELTA_TYPE_BYTE; d.dist = 2; f[k++] = {LZMA_FILTER_DELTA, &d}; } f[k++] = {LZMA_FILTER_LZMA2, &o}; f[k] = {LZMA_VLI_UNKNOWN, nullptr}; }
static V aperta(const V &e, int j) { auto o = op(j); o.dict_size = u32(std::clamp<size_t>(e.size(), 4096, 1u << 26)); lzma_options_delta d; lzma_filter f[3]; filtros(j, o, d, f); V s(e.size() + e.size() / 1000 + 65536); size_t n = 0; if (lzma_raw_buffer_encode(f, nullptr, e.data(), e.size(), s.data(), &n, s.size()) != LZMA_OK) return {}; s.resize(n); return s; }
static V solta(const u8 *e, size_t t, size_t n, int j) { auto o = op(j); o.dict_size = u32(std::clamp<size_t>(n, 4096, 1u << 26)); lzma_options_delta d; lzma_filter f[3]; filtros(j, o, d, f); V s(n); size_t a = 0, b = 0; const lzma_ret r = lzma_raw_buffer_decode(f, nullptr, e, &a, t, s.data(), &b, n); if ((r != LZMA_OK && r != LZMA_STREAM_END) || b != n) erro("pacote com defeito"); return s; }
static V zs(const V &e) { V z(ZSTD_compressBound(e.size())); ZSTD_CCtx *c = ZSTD_createCCtx(); ZSTD_CCtx_setParameter(c, ZSTD_c_compressionLevel, 12); ZSTD_CCtx_setParameter(c, ZSTD_c_checksumFlag, 1); const size_t t = ZSTD_compress2(c, z.data(), z.size(), e.data(), e.size()); ZSTD_freeCCtx(c); if (ZSTD_isError(t)) erro("zstd"); z.resize(t); return z; }
// ---- trilha de som de uma CG: o .bik com o video trocado por 4 bytes (igual a roteiros/criar_cgs_pak.py)
static V som(const V &b) {
    const u32 n = le<u32>(b, 8), na = le<u32>(b, 40); if (n > 100000 || na > 16) erro("CG com defeito"); const size_t p = 44 + 12 * size_t(na), fim = p + 4 * (size_t(n) + 1); (void)le<u32>(b, fim - 4); V o(b.begin(), b.begin() + long(fim)); std::vector<u32> novo; u32 maior = 0;
    for (u32 i = 0; i < n; ++i) { const u32 x = le<u32>(b, p + 4 * size_t(i)); const size_t a = x & ~1u; size_t q = a; for (u32 k = 0; k < na; ++k) q += 4 + size_t(le<u32>(b, q)); if (q > b.size()) erro("CG com defeito");
        if (o.size() & 1) o.push_back(0); novo.push_back(u32(o.size()) | (x & 1)); o.insert(o.end(), b.begin() + long(a), b.begin() + long(q)); o.insert(o.end(), 4, 0); if (o.size() & 1) o.push_back(0); maior = std::max(maior, u32(o.size()) - (novo.back() & ~1u)); }
    novo.push_back(u32(o.size())); std::memcpy(&o[p], novo.data(), novo.size() * 4); const u32 t = u32(o.size()) - 8; std::memcpy(&o[4], &t, 4); std::memcpy(&o[12], &maior, 4); return o;
}
// ---- V81w: repeticoes longe uma da outra (a mesma fala em varias fases do .voz): cada trecho repetido (64 bytes ou mais) vira {posicao do primeiro, tamanho}.
// Formato: u64 bytes do original, u64 quantos, quantos x {u64 literais antes, u64 posicao de onde copiar, u64 bytes}, literais. No indice do pacote: modo & 2.
static V semRepetir(const V &b) {
    constexpr size_t J = 32, M = 64; const size_t n = b.size(); std::vector<u32> tb(size_t(1) << 24, 0xFFFFFFFFu); std::vector<u64> op; V lit; if (n < M || n >= 0xFFFFFFFFull) return {};
    constexpr u64 B = 0x100000001b3ull; u64 sai = 1; for (size_t i = 1; i < J; ++i) sai *= B; const auto cas = [](u64 h) { return size_t((h * 0x9E3779B97F4A7C15ull) >> 40); }; u64 h = 0; for (size_t i = 0; i < J; ++i) h = h * B + b[i];
    size_t ini = 0, i = 0, livre = 0; // ini = comeco dos literais ainda nao guardados; livre = daqui para tras a tabela ja tem
    const auto anda = [&] { if (i % 16 == 0 && i >= livre) { tb[cas(h)] = u32(i); livre = i + 1; } h = (h - b[i] * sai) * B + (i + J < n ? b[i + J] : 0); ++i; };
    while (i + J <= n) { const u32 q = tb[cas(h)]; size_t a = i, o = q, t = 0; if (q != 0xFFFFFFFFu && q < i && !std::memcmp(&b[q], &b[i], J)) { while (i + t < n && b[o + t] == b[i + t]) ++t; while (a > ini && o > 0 && b[o - 1] == b[a - 1]) { --a; --o; ++t; } }
        if (t < M) { anda(); continue; } op.insert(op.end(), {u64(a - ini), u64(o), u64(t)}); lit.insert(lit.end(), b.begin() + long(ini), b.begin() + long(a)); ini = a + t; while (i < ini && i + J <= n) anda(); if (i < ini) break; }
    lit.insert(lit.end(), b.begin() + long(ini), b.end()); V s(16 + op.size() * 8 + lit.size()); const u64 cab[2] = {n, op.size() / 3}; std::memcpy(s.data(), cab, 16); if (!op.empty()) std::memcpy(&s[16], op.data(), op.size() * 8); if (!lit.empty()) std::memcpy(&s[16 + op.size() * 8], lit.data(), lit.size()); return s;
}
static V repete(const V &e) {
    const u64 n = le<u64>(e, 0), q = le<u64>(e, 8); if (n > (1ull << 32) || q > (e.size() - 16) / 24) erro("pacote com defeito"); V s; s.reserve(n); size_t l = 16 + size_t(q) * 24;
    for (u64 k = 0; k < q; ++k) { const size_t p = 16 + size_t(k) * 24; const u64 a = le<u64>(e, p), o = le<u64>(e, p + 8), t = le<u64>(e, p + 16); if (a > e.size() - l || a > n - s.size()) erro("pacote com defeito"); s.insert(s.end(), e.begin() + long(l), e.begin() + long(l + a)); l += a; if (o >= s.size() || t > n - s.size()) erro("pacote com defeito"); for (u64 i = 0; i < t; ++i) s.push_back(s[o + i]); }
    s.insert(s.end(), e.begin() + long(l), e.end()); if (s.size() != n) erro("pacote com defeito"); return s;
}
enum Tipo : u32 { kIgual, kLzma /* +j<<8 */, kZstd /* lzma do conteudo, refeito em zstd; +j<<8 */, kSom /* refeito do .bik; nome guardado no lugar dos dados */ };
struct Pedaco { u64 destino, bytes, pos, guardado, cru; u32 tipo, arq; }; struct Arq { std::string nome; u64 bytes, soma; u32 modo; };
static unsigned nucleos() { return std::clamp(std::thread::hardware_concurrency(), 2u, 8u) - 1u; }
static void paralelo(size_t n, const std::function<void(size_t)> &f) { std::atomic<size_t> k{0}; std::mutex mx; std::string e; std::vector<std::thread> t; for (unsigned i = 0; i < nucleos(); ++i) t.emplace_back([&] { try { for (size_t j; (j = k++) < n;) f(j); } catch (const std::exception &x) { std::lock_guard<std::mutex> l(mx); if (e.empty()) e = x.what(); k = n; } }); for (auto &x : t) x.join(); if (!e.empty()) erro(e); }
static fs::path achaBik(const fs::path &d, std::string n) { for (const auto &e : fs::directory_iterator(d)) { std::string x = e.path().filename().string(); std::transform(x.begin(), x.end(), x.begin(), [](unsigned char c) { return char(std::tolower(c)); }); if (x == n) return e.path(); } erro("falta a CG " + n); }
static int criar(const fs::path &D, const fs::path &S, const fs::path &B) {
    std::vector<fs::path> L; for (const auto &e : fs::recursive_directory_iterator(D)) if (e.is_regular_file()) L.push_back(fs::relative(e.path(), D)); std::sort(L.begin(), L.end());
    std::FILE *o = std::fopen(S.string().c_str(), "wb"); if (!o) erro("saida"); u8 cab[64] = {}; std::fwrite(cab, 1, 64, o); u64 pos = 64; std::vector<Arq> A; std::vector<Pedaco> P; std::mutex mx;
    for (const auto &r : L) {
        V b = ler(D / r); const u32 arq = u32(A.size()); A.push_back({r.generic_string(), b.size(), fnv(b.data(), b.size()), (fs::status(D / r).permissions() & fs::perms::owner_exec) != fs::perms::none ? 1u : 0u});
        bool rep = false; if (r.extension() == ".voz") { V x = semRepetir(b); if (!x.empty() && x.size() < b.size() * 9 / 10) { if (repete(x) != b) erro("a retirada das repeticoes nao voltou igual"); b = std::move(x); A.back().bytes = b.size(); A.back().modo |= 2; rep = true; } } /* V81w */
        std::vector<std::pair<u64, u64>> c; std::vector<std::string> nomeSom; const u64 antes = pos;
        const bool tex = b.size() > 64 && !std::memcmp(b.data(), "B10TEXPK", 8), cg = b.size() > 64 && !std::memcmp(b.data(), "PX21CGPK", 8);
        if (tex) { const u32 q = le<u32>(b, 12); const u64 ix = le<u64>(b, 16); u64 p = 64; while (p < ix) { const size_t t = ZSTD_findFrameCompressedSize(&b[p], size_t(ix - p)); if (ZSTD_isError(t)) break; c.push_back({p, t}); p += t; } (void)q; }
        if (cg) { const u32 q = le<u32>(b, 12); const u64 ix = le<u64>(b, 16); for (u32 i = 0; i < q; ++i) c.push_back({le<u64>(b, ix + i * 96 + 64), le<u64>(b, ix + i * 96 + 72)}); }
        if (rep) for (u64 p = 0; p < b.size(); p += 1u << 24) c.push_back({p, std::min<u64>(1u << 24, b.size() - p)});
        std::sort(c.begin(), c.end()); std::vector<std::pair<u64, u64>> t; u64 fim = 0; for (auto &x : c) { if (x.first < fim) erro("indice"); if (x.first > fim) t.push_back({fim, x.first - fim}); t.push_back(x); fim = x.first + x.second; } if (fim < b.size()) t.push_back({fim, b.size() - fim});
        paralelo(t.size(), [&](size_t i) { const auto [d, n] = t[i]; const V e(b.begin() + long(d), b.begin() + long(d + n)); V m = e; Pedaco p{d, n, 0, 0, n, kIgual, arq};
            if (cg && n > 44 && !std::memcmp(e.data(), "BIK", 3) && r.filename() == "cgs.pak") { const u64 ix = le<u64>(b, 16); for (u32 k = 0; k < le<u32>(b, 12); ++k) if (le<u64>(b, ix + k * 96 + 64) == d) { std::string x(reinterpret_cast<const char *>(&b[ix + k * 96])); x = x.substr(0, x.size() - 4) + ".bik"; if (som(ler(achaBik(B, x))) != e) erro("o som de " + x + " nao saiu igual"); m.assign(x.begin(), x.end()); p.tipo = kSom; } }
            else {
                const auto tenta = [&](const V &x, u32 tp, int j) { V z = aperta(x, j); if (!z.empty() && z.size() < m.size()) { m = std::move(z); p.tipo = tp | u32(j) << 8; p.cru = x.size(); } };
                const bool video = n > 4 && e[0] == 0x1A && e[1] == 0x45; if (tex && n > 32 && ZSTD_getFrameContentSize(e.data(), e.size()) < (1ull << 30)) { V x(size_t(ZSTD_getFrameContentSize(e.data(), e.size()))); const size_t g = ZSTD_decompress(x.data(), x.size(), e.data(), e.size()); if (g == x.size() && zs(x) == e) { tenta(x, kZstd, 1); tenta(x, kZstd, 0); } }
                if (!video && p.tipo == kIgual) { tenta(e, kLzma, 0); if (cg || rep) { tenta(e, kLzma, 2); tenta(e, kLzma, 3); } }
            }
            std::lock_guard<std::mutex> l(mx); p.pos = pos; p.guardado = m.size(); if (std::fwrite(m.data(), 1, m.size(), o) != m.size()) erro("gravar"); pos += m.size(); P.push_back(p); });
        std::printf("%s: %.1f -> %.1f MB (%zu pedacos)\n", r.string().c_str(), double(b.size()) / 1e6, double(pos - antes) / 1e6, t.size()); std::fflush(stdout);
    }
    V x; const auto poe = [&](const void *p, size_t n) { x.insert(x.end(), static_cast<const u8 *>(p), static_cast<const u8 *>(p) + n); }; const auto p32 = [&](u32 v) { poe(&v, 4); }; const auto p64 = [&](u64 v) { poe(&v, 8); };
    p32(u32(A.size())); p32(u32(P.size())); for (auto &a : A) { p32(u32(a.nome.size())); poe(a.nome.data(), a.nome.size()); p64(a.bytes); p64(a.soma); p32(a.modo); } for (auto &p : P) { p64(p.destino); p64(p.bytes); p64(p.pos); p64(p.guardado); p64(p.cru); p32(p.tipo); p32(p.arq); }
    std::fwrite(x.data(), 1, x.size(), o); const u64 n = x.size(), h = fnv(x.data(), x.size()); std::memcpy(cab, "PX21PCT1", 8); std::memcpy(cab + 8, &pos, 8); std::memcpy(cab + 16, &n, 8); std::memcpy(cab + 24, &h, 8); std::fseek(o, 0, SEEK_SET); std::fwrite(cab, 1, 64, o); if (std::fclose(o)) erro("gravar"); std::printf("total %.1f MB\n", double(pos + n) / 1e6); return 0;
}
static int abrir(const fs::path &S, const fs::path &D) {
    std::ifstream f(S, std::ios::binary); V c(64); if (!f.read(reinterpret_cast<char *>(c.data()), 64) || std::memcmp(c.data(), "PX21PCT1", 8)) erro("o pacote do jogo esta incompleto: baixe de novo"); const u64 pi = le<u64>(c, 8), ni = le<u64>(c, 16), tam = fs::file_size(S); if (pi > tam || ni > tam - pi) erro("o pacote do jogo esta incompleto: baixe de novo");
    V x(ni); f.seekg(std::streamoff(pi)); f.read(reinterpret_cast<char *>(x.data()), std::streamsize(ni)); if (!f || fnv(x.data(), x.size()) != le<u64>(c, 24)) erro("o pacote do jogo esta com defeito: baixe de novo");
    size_t k = 0; const auto g32 = [&] { const u32 v = le<u32>(x, k); k += 4; return v; }; const auto g64 = [&] { const u64 v = le<u64>(x, k); k += 8; return v; }; const u32 na = g32(), np = g32(); std::vector<Arq> A; std::vector<Pedaco> P;
    for (u32 i = 0; i < na; ++i) { Arq a; const u32 t = g32(); if (t > 4096 || t > x.size() - k) erro("pacote com defeito"); a.nome.assign(reinterpret_cast<const char *>(&x[k]), t); k += t; a.bytes = g64(); a.soma = g64(); a.modo = g32(); const fs::path q(a.nome); if (q.is_absolute()) erro("nome invalido"); for (const auto &y : q) if (y == "..") erro("nome invalido"); A.push_back(a); }
    for (u32 i = 0; i < np; ++i) { Pedaco p; p.destino = g64(); p.bytes = g64(); p.pos = g64(); p.guardado = g64(); p.cru = g64(); p.tipo = g32(); p.arq = g32(); if (p.arq >= na || p.bytes > A[p.arq].bytes || p.destino > A[p.arq].bytes - p.bytes || p.pos > pi || p.guardado > pi - p.pos || p.cru > (1ull << 31)) erro("pacote com defeito"); P.push_back(p); }
    for (const auto &a : A) { const fs::path q = D / fs::path(a.nome), t = fs::path(q) += ".novo"; fs::create_directories(q.parent_path()); std::ofstream(t, std::ios::binary).close(); fs::resize_file(t, a.bytes); }
    u64 total = 0, ult = 0; for (auto &p : P) total += p.bytes; std::atomic<u64> feito{0}; std::mutex mx;
    paralelo(P.size(), [&](size_t i) { const Pedaco &p = P[i]; V e(p.guardado); { std::ifstream g(S, std::ios::binary); g.seekg(std::streamoff(p.pos)); g.read(reinterpret_cast<char *>(e.data()), std::streamsize(e.size())); if (!g) erro("leitura do pacote"); }
        const int j = int(p.tipo >> 8); switch (p.tipo & 255u) { case kIgual: break; case kLzma: e = solta(e.data(), e.size(), size_t(p.cru), j); break; case kZstd: e = zs(solta(e.data(), e.size(), size_t(p.cru), j)); break; case kSom: { const std::string n(e.begin(), e.end()); if (n.find_first_of("/\\") != std::string::npos) erro("nome invalido"); e = som(ler(achaBik(D / "CGs", n))); break; } default: erro("pacote de uma versao mais nova"); }
        if (e.size() != p.bytes) erro("pacote com defeito"); std::fstream s(D / fs::path(A[p.arq].nome + ".novo"), std::ios::binary | std::ios::in | std::ios::out); s.seekp(std::streamoff(p.destino)); s.write(reinterpret_cast<const char *>(e.data()), std::streamsize(e.size())); s.close(); if (!s) erro("nao consegui gravar: o disco encheu?");
        const u64 q = (feito += p.bytes) * 20 / std::max<u64>(1, total); std::lock_guard<std::mutex> l(mx); if (q > ult) { ult = q; std::printf("%d%%\n", int(q * 5)); std::fflush(stdout); } });
    paralelo(A.size(), [&](size_t i) { const fs::path q = D / fs::path(A[i].nome), t = fs::path(q) += ".novo"; { V b = ler(t); if (A[i].modo & 2) { b = repete(b); std::ofstream w(t, std::ios::binary | std::ios::trunc); w.write(reinterpret_cast<const char *>(b.data()), std::streamsize(b.size())); w.close(); if (!w) erro("nao consegui gravar: o disco encheu?"); } if (fnv(b.data(), b.size()) != A[i].soma) erro("o arquivo " + A[i].nome + " nao saiu igual"); } if (A[i].modo & 1) fs::permissions(t, fs::perms(0755)); fs::rename(t, q); });
    std::printf("%u arquivos prontos e conferidos\n", na); return 0;
}
int main(int n, char **v) try { px21Argumentos(n, v); const auto cam = [&](int i) { return fs::u8path(v[i]); }; if (n == 5 && !std::strcmp(v[1], "criar")) return criar(cam(2), cam(3), cam(4)); if (n == 4 && !std::strcmp(v[1], "abrir")) return abrir(cam(2), cam(3)); std::puts("uso: pacotes criar pasta saida.dat pasta_bik | pacotes abrir pacote.dat pasta"); return 2; } catch (const std::exception &e) { std::fprintf(stderr, "ERRO: %s\n", e.what()); return 1; }
