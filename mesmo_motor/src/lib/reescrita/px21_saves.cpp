// PX21 V80ww (etapa 15): saves em arquivos do PC. Ver px21_saves.h.
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_enderecos.h"
#include "runtime/reescrita/px21_servicos.h"
#include "ps2_runtime_macros.h"
#include <algorithm>
#include <array>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <future>
#include <string>
#include <vector>
#if defined(_WIN32)
#include <io.h>
#else
#include <unistd.h>
#endif

namespace fs = std::filesystem;
namespace px21saves {
namespace {
constexpr uint32_t kRam = 0x01FFFFFFu, kSlot = 0x1FF0u, kMascara = 0x5FD0u, kTotal = 0x5FD8u; // 3 slots + mascara + soma
// variaveis do jogo: 424 gerente, 428 montado, 42C erro, 430 operacao, 434 anterior, 438 pedida, 43C ultima, 440 passo, 44C sobrescrever,
// 450 slot, 460 memoria dos 3 slots, 468 soma
enum : uint32_t { vGerente = px21end::E_220424, vMontado = px21end::E_220428, vErro = px21end::E_22042C, vOper = px21end::E_220430, vAnterior = px21end::E_220434, vPedida = px21end::E_220438, vUltima = px21end::E_22043C,
                  vPasso = px21end::E_220440, vSobre = px21end::E_22044C, vSlot = px21end::E_220450, vMemoria = px21end::E_220460, vSoma = px21end::E_220468, vConta = px21end::E_283A70, vCartao = px21end::E_283E58, vDados = px21end::E_266D14 };
inline uint32_t r32(const uint8_t *m, uint32_t a) { uint32_t v; std::memcpy(&v, m + (a & kRam), 4); return v; }
inline void w32(uint8_t *m, uint32_t a, uint32_t v) { std::memcpy(m + (a & kRam), &v, 4); }

uint32_t soma(const uint8_t *p, size_t n) { // a do jogo (0x119C08): CRC-32 comum, comecando em 0 e sem inverter; 0 vira 1
    static const std::array<uint32_t, 256> T = [] { std::array<uint32_t, 256> t{}; for (uint32_t i = 0; i < 256; ++i) { uint32_t c = i; for (int k = 0; k < 8; ++k) c = (c >> 1) ^ (c & 1 ? 0xEDB88320u : 0u); t[i] = c; } return t; }();
    uint32_t c = 0; for (size_t i = 0; i < n; ++i) c = T[(c ^ p[i]) & 255u] ^ (c >> 8); return c ? c : 1u;
}
uint64_t fnv(const uint8_t *p, size_t n) { uint64_t h = 1469598103934665603ull; while (n--) h = (h ^ *p++) * 1099511628211ull; return h; }

struct Cabecalho { char marca[8]; uint32_t versao, tamanho; uint64_t conferencia; int64_t hora; uint8_t zero[32]; };
static_assert(sizeof(Cabecalho) == 64);
enum class Lido { nenhum, ok, estragado };

const fs::path &pasta() { static const fs::path p = [] { fs::path x = PS2Runtime::getIoPaths().mcRoot; std::error_code ec; fs::create_directories(x, ec); return x; }(); return p; }
// Linux diferencia maiusculas: "Slot1.SAV" renomeado a mao tambem vale
fs::path arquivo(uint32_t slot) {
    const std::string nome = "slot" + std::to_string(slot + 1) + ".sav"; std::error_code ec;
    const fs::path certo = pasta() / nome; if (fs::exists(certo, ec)) return certo;
    for (fs::directory_iterator it(pasta(), ec), fim; !ec && it != fim; it.increment(ec)) {
        std::string n = it->path().filename().string(); for (char &c : n) if (c >= 'A' && c <= 'Z') c = char(c + 32);
        if (n == nome) return it->path();
    }
    return certo;
}
Lido ler(const fs::path &p, uint8_t *dados) {
    std::error_code ec; if (!fs::is_regular_file(p, ec)) return Lido::nenhum;
#if defined(_WIN32)
    std::FILE *f = _wfopen(p.c_str(), L"rb");
#else
    std::FILE *f = std::fopen(p.c_str(), "rb");
#endif
    if (!f) return Lido::estragado;
    Cabecalho c{}; std::vector<uint8_t> d(kSlot + 1);
    const bool ok = std::fread(&c, 1, sizeof c, f) == sizeof c && !std::memcmp(c.marca, px21jogo::kMarcaSave, 8) && c.versao == 1 && c.tamanho == kSlot &&
                    std::fread(d.data(), 1, d.size(), f) == kSlot && fnv(d.data(), kSlot) == c.conferencia;
    std::fclose(f); if (!ok) return Lido::estragado;
    std::memcpy(dados, d.data(), kSlot); return Lido::ok;
}
bool gravar(const fs::path &p, const std::vector<uint8_t> &dados) {
    Cabecalho c{}; std::memcpy(c.marca, px21jogo::kMarcaSave, 8); c.versao = 1; c.tamanho = uint32_t(dados.size()); c.conferencia = fnv(dados.data(), dados.size()); c.hora = int64_t(std::time(nullptr));
    fs::path t = p; t += ".tmp"; std::error_code ec;
#if defined(_WIN32)
    std::FILE *f = _wfopen(t.c_str(), L"wb");
#else
    std::FILE *f = std::fopen(t.c_str(), "wb");
#endif
    bool ok = f && std::fwrite(&c, 1, sizeof c, f) == sizeof c && std::fwrite(dados.data(), 1, dados.size(), f) == dados.size() && std::fflush(f) == 0;
#if defined(_WIN32)
    ok = ok && _commit(_fileno(f)) == 0;
#else
    ok = ok && fsync(fileno(f)) == 0;
#endif
    if (f && std::fclose(f) != 0) ok = false;
    if (ok) { fs::rename(t, p, ec); ok = !ec; }
    if (!ok) { fs::remove(t, ec); std::fprintf(stderr, "[PX21-SAVES-V80ww] ERRO ao gravar %s\n", p.string().c_str()); }
    return ok;
}

// save do cartao (3 slots num arquivo so) -> um arquivo por slot. So quando ainda nao ha nenhum slotN.sav
void converterAntigo() {
    std::error_code ec; const fs::path velha = pasta() / px21jogo::kSavePs2, arq = velha / px21jogo::kSavePs2;
    if (!fs::is_regular_file(arq, ec)) return;
    for (uint32_t s = 0; s < 3; ++s) if (fs::exists(arquivo(s), ec)) return;
    std::vector<uint8_t> d(kTotal + 1); size_t n = 0;
    if (std::FILE *f = std::fopen(arq.string().c_str(), "rb")) { n = std::fread(d.data(), 1, d.size(), f); std::fclose(f); }
    if (n != kTotal || soma(d.data(), kTotal - 4) != r32(d.data(), kTotal - 4)) { std::fprintf(stderr, "[PX21-SAVES-V80ww] save antigo estragado: nao convertido (%s)\n", arq.string().c_str()); return; }
    const uint32_t masc = r32(d.data(), kMascara); int feitos = 0;
    for (uint32_t s = 0; s < 3; ++s) if (masc >> s & 1u) { if (!gravar(arquivo(s), {d.begin() + s * kSlot, d.begin() + (s + 1) * kSlot})) return; ++feitos; }
    fs::path guardada = pasta() / "antigo_ps2"; for (int k = 2; fs::exists(guardada, ec); ++k) guardada = pasta() / ("antigo_ps2_" + std::to_string(k));
    fs::rename(velha, guardada, ec);
    std::fprintf(stderr, "[PX21-SAVES-V80ww] save antigo convertido: %d slot(s); pasta guardada em %s\n", feitos, guardada.string().c_str());
}

// os arquivos mandam: a memoria dos 3 slots e refeita a cada operacao (arquivo trocado ou renomeado com o jogo aberto tambem vale)
std::array<bool, 3> g_estragado{}; // V80wx
std::array<Lido, 3> recarregar(uint8_t *m) {
    uint8_t *b = m + (r32(m, vMemoria) & kRam); std::array<Lido, 3> r{}; uint32_t masc = 0;
    for (uint32_t s = 0; s < 3; ++s) { std::memset(b + s * kSlot, 0, kSlot); r[s] = ler(arquivo(s), b + s * kSlot); if (r[s] == Lido::ok) masc |= 1u << s;
        g_estragado[s] = r[s] == Lido::estragado;
        if (r[s] == Lido::estragado) std::fprintf(stderr, "[PX21-SAVES-V80ww] %s estragado ou de outro programa\n", arquivo(s).string().c_str()); }
    std::memcpy(b + kMascara, &masc, 4); return r;
}
uint32_t somar(uint8_t *m) { uint8_t *b = m + (r32(m, vMemoria) & kRam); const uint32_t c = soma(b, kTotal - 4); std::memcpy(b + kTotal - 4, &c, 4); w32(m, vSoma, c); return c; }

void fim(uint8_t *m) { w32(m, vAnterior, r32(m, vOper)); w32(m, vOper, 0); w32(m, vPasso, 0); }                       // 0x134E00
void pedir(uint8_t *m, uint32_t op) { if (!r32(m, vPedida)) w32(m, vPedida, op); }                                    // 0x134E20
void contar(uint8_t *m) { const uint32_t o = r32(m, vOper); w32(m, vUltima, o); w32(m, vConta + 4 * o, r32(m, vConta + 4 * o) + 1); } // 0x134E40

std::future<bool> g_gravacao; std::atomic<bool> g_gravando{false};

void quadro(uint8_t *m, R5900Context *ctx, PS2Runtime *) { // 0x134EA8
    ctx->pc = GPR_U32(ctx, 31);
    if (!r32(m, vGerente) || !r32(m, vMontado)) return;
    w32(m, vCartao, 2); w32(m, vCartao + 4, 8000); w32(m, vCartao + 8, 1); // "cartao" sempre presente, com espaco e formatado
    const uint32_t slot = r32(m, vSlot); uint8_t *b = m + (r32(m, vMemoria) & kRam); const uint32_t dados = r32(m, vDados);
    const uint32_t op = r32(m, vOper); const bool valido = slot < 3 && dados;
    if (op >= 2 && !valido) { w32(m, vErro, op == 6 ? 1 : 0); fim(m); return; }
    switch (op) {
    case 0: if (const uint32_t p = r32(m, vPedida)) { w32(m, vOper, p); w32(m, vAnterior, 0); w32(m, vPedida, 0); w32(m, vPasso, 0); } break;
    case 1: contar(m); fim(m); break; // formatar: nao ha o que formatar (e nada e apagado)
    case 2: { contar(m); const uint32_t sobre = r32(m, vSobre); w32(m, vSobre, 0); pedir(m, sobre == 1 ? 4 : 3); fim(m); break; }
    case 3: case 4: // junta os dados do jogo ao slot e manda gravar
        recarregar(m); std::memcpy(b + slot * kSlot, m + (dados & kRam), kSlot); pedir(m, 5); fim(m); contar(m); break;
    case 5:
        if (r32(m, vPasso) == 0) {
            uint32_t masc = r32(b, kMascara) | 1u << slot; std::memcpy(b + kMascara, &masc, 4); somar(m);
            g_gravando = true; w32(m, vPasso, 1);
            g_gravacao = std::async(std::launch::async, [p = arquivo(slot), ruim = g_estragado[slot], d = std::vector<uint8_t>(b + slot * kSlot, b + (slot + 1) * kSlot)] {
                if (ruim) { // V80wx: nao passa por cima de um arquivo estragado (pode ser recuperavel)
                    std::error_code ec; fs::path g = p.parent_path() / (p.stem().string() + "_estragado.sav"); for (int k = 2; fs::exists(g, ec); ++k) g = p.parent_path() / (p.stem().string() + "_estragado" + std::to_string(k) + ".sav");
                    fs::rename(p, g, ec);
                    if (ec) { g_gravando = false; return false; } // V80wy: sem guardar o estragado, nao grava por cima
                }
                const bool ok = gravar(p, d); g_gravando = false; return ok; });
            g_estragado[slot] = false;
        } else if (!g_gravacao.valid()) { w32(m, vErro, 0); fim(m); }
        else if (g_gravacao.wait_for(std::chrono::seconds(0)) == std::future_status::ready) {
            const bool ok = g_gravacao.get(); std::fprintf(stderr, "[PX21-SAVES-V80ww] slot %u %s\n", slot + 1, ok ? "salvo" : "NAO salvo");
            if (!ok) { w32(m, vErro, 0); fim(m); } else { fim(m); contar(m); }
        }
        break;
    case 6: {
        const auto r = recarregar(m); somar(m); std::fprintf(stderr, "[PX21-SAVES-V80ww] carregar slot %u: %s\n", slot + 1, r[slot] == Lido::ok ? "ok" : r[slot] == Lido::nenhum ? "vazio" : "estragado");
        // V80wy: so arquivos estragados tambem e "nenhum save" (senao o menu oferecia Continue com os tres vazios)
        if (r[0] != Lido::ok && r[1] != Lido::ok && r[2] != Lido::ok) {
            // V80wz: sem save a soma fica 0 ("cartao ainda nao conhecido"), como no original (0x135C08 sai antes de somar). Com a soma da
            // memoria vazia, os roteiros (0x184AD8) achavam que o cartao tinha sido trocado logo depois do 1o save e nao saiam dali.
            w32(m, vSoma, 0); w32(m, vErro, 5); fim(m); break; } // nenhum save
        if (r[slot] == Lido::ok) std::memcpy(m + (dados & kRam), b + slot * kSlot, kSlot);
        // V80wx: estragado tambem aparece como vazio. Com o erro 1 (do cartao, um arquivo so) o jogo recusava os tres slots.
        else w32(m, vErro, 6);
        fim(m); contar(m); break; }
    default: fim(m); break;
    }
}
void ligar(uint8_t *m, R5900Context *ctx, PS2Runtime *) { // 0x137BF0: ligava a biblioteca do cartao
    w32(m, GPR_U32(ctx, 4) + 0x98, 1); w32(m, GPR_U32(ctx, 4) + 0xB8, 0);
    static bool feito = false; if (!feito) { feito = true; converterAntigo(); std::fprintf(stderr, "[PX21-SAVES-V80ww] saves em %s\n", pasta().string().c_str()); }
    SET_GPR_U32(ctx, 2, 1); ctx->pc = GPR_U32(ctx, 31);
}
} // namespace

PS2Runtime::RecompiledFunction lookup(uint32_t pc) {
    if (pc != px21end::E_134EA8 && pc != px21end::E_137BF0) return nullptr;
    return pc == px21end::E_134EA8 ? quadro : ligar;
}
bool gravando() { return g_gravando; }
} // namespace px21saves
