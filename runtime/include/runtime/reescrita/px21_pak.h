#pragma once
// PX21 V80wi: PACOTE DE TEXTURAS DO JOGO (textures/<pacote>/texturas.pak). Um arquivo so, formato proprio, compactado (zstd) e com
// soma de verificacao; sem criptografia. Criado por roteiros/criar_pak.py. Tudo little-endian:
//   cabecalho 64 bytes: "B10TEXPK", u32 versao (1), u32 quantas, u64 posicao do indice, u64 FNV-1a do indice, 32 zeros
//   dados: um quadro zstd (com checksum) por textura = RGBA8 com o alfa do GS (0x80 = opaco), pronto para a placa
//   indice: quantas x 64 bytes (Registro)
// V80ws: versao 2, formato 1 = BC7 modo 6 com todos os mipmaps em sequencia (px21_bc7.h), alfa do GS como no formato 0.
// O arquivo pode vir de outro jogador: todo tamanho e posicao e conferido antes de usar; estragado = pacote ignorado / textura original.
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <mutex>
#include <string>
#include <vector>
#if defined(PX21_TEM_ZSTD)
#include <zstd.h>
#endif

namespace px21pak {
struct Registro { uint64_t textura, paleta, posicao; uint32_t compactado, ow, oh, nw, nh; int32_t csa; uint32_t formato, zero[3]; };
static_assert(sizeof(Registro) == 64, "registro do pacote: 64 bytes");
constexpr uint32_t kMaxLado = 8192, kMaxTexturas = 1000000;

class Arquivo {
public:
    ~Arquivo() { if (f_) std::fclose(f_); }
    bool aberto() const { return f_ != nullptr; }
    bool abrir(const std::filesystem::path &p, std::vector<Registro> &r, std::string &erro) {
#if !defined(PX21_TEM_ZSTD)
        (void)p; (void)r; erro = "compilado sem zstd"; return false;
#else
        std::error_code ec; const uint64_t total = std::filesystem::file_size(p, ec);
        if (ec || total < 64) { erro = "arquivo curto"; return false; }
        std::FILE *f = std::fopen(p.string().c_str(), "rb");
        if (!f) { erro = "nao abriu"; return false; }
        unsigned char c[64]; uint32_t versao = 0, n = 0; uint64_t pos = 0, soma = 0;
        bool ok = std::fread(c, 1, 64, f) == 64 && std::memcmp(c, "B10TEXPK", 8) == 0;
        if (ok) { std::memcpy(&versao, c + 8, 4); std::memcpy(&n, c + 12, 4); std::memcpy(&pos, c + 16, 8); std::memcpy(&soma, c + 24, 8); }
        ok = ok && (versao == 1 || versao == 2) && n <= kMaxTexturas && pos >= 64 && pos <= total && uint64_t(n) * 64u == total - pos;
        if (ok) { r.resize(n); ok = ir(f, pos) && (n == 0 || std::fread(r.data(), 64, n, f) == n); }
        if (ok) {
            uint64_t h = 1469598103934665603ull; const unsigned char *b = reinterpret_cast<const unsigned char *>(r.data());
            for (size_t i = 0; i < size_t(n) * 64u; ++i) h = (h ^ b[i]) * 1099511628211ull;
            ok = h == soma;
        }
        for (size_t i = 0; ok && i < r.size(); ++i) {
            const Registro &e = r[i];
            ok = e.formato <= (versao == 2 ? 1u : 0u) && e.ow && e.oh && e.nw && e.nh && e.ow <= kMaxLado && e.oh <= kMaxLado && e.nw <= kMaxLado && e.nh <= kMaxLado &&
                 e.compactado && e.posicao >= 64 && e.posicao <= pos && e.compactado <= pos - e.posicao;
        }
        if (!ok) { std::fclose(f); r.clear(); erro = "estragado ou de outra versao"; return false; }
        f_ = f; return true;
#endif
    }
    // V80ws: de qualquer thread (so a leitura do disco e em fila; descompactar e por conta de quem chamou). 'bytes' = tamanho exato esperado
    bool lerBytes(const Registro &e, size_t bytes, std::vector<uint8_t> &out) {
#if !defined(PX21_TEM_ZSTD)
        (void)e; (void)bytes; (void)out; return false;
#else
        if (!f_) return false;
        std::vector<char> z(e.compactado);
        { std::lock_guard<std::mutex> lk(mx_); if (!ir(f_, e.posicao) || std::fread(z.data(), 1, z.size(), f_) != z.size()) return false; }
        out.resize(bytes); return ZSTD_decompress(out.data(), bytes, z.data(), z.size()) == bytes;
#endif
    }
    bool ler(const Registro &e, std::vector<uint32_t> &rgba) {
#if !defined(PX21_TEM_ZSTD)
        (void)e; (void)rgba; return false;
#else
        if (!f_) return false;
        z_.resize(e.compactado); rgba.resize(size_t(e.nw) * e.nh);
        if (!ir(f_, e.posicao) || std::fread(z_.data(), 1, z_.size(), f_) != z_.size()) return false;
        return ZSTD_decompress(rgba.data(), rgba.size() * 4u, z_.data(), z_.size()) == rgba.size() * 4u; // erro de soma = codigo de erro
#endif
    }
private:
    static bool ir(std::FILE *f, uint64_t p) {
#if defined(_WIN32)
        return _fseeki64(f, (long long)p, SEEK_SET) == 0;
#else
        return fseeko(f, off_t(p), SEEK_SET) == 0;
#endif
    }
    std::FILE *f_ = nullptr;
    std::mutex mx_; // V80ws
    std::vector<char> z_;
};
} // namespace px21pak
