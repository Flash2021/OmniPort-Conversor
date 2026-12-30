#pragma once
// PX21 V80wc (etapa 13, itens 1 e 2): mede a RAM do computador e a memoria da placa e da os limites dos caches a partir delas.
// Antes: limites fixos (iguais num celular de 3 GB e num PC de 32 GB). Agora a referencia (os limites antigos) vale para ~8 GB de
// RAM; com menos memoria os caches encolhem, com mais eles crescem (menos descarte = menos conversao refeita no meio da luta).
//   PX21_RAM_MB=n    faz de conta que o computador tem n MB de RAM (testes)
//   PX21_VRAM_MB=n   faz de conta que a placa tem n MB
// Portabilidade: Linux/Android/BSD (sysconf), macOS/iOS (sysctl), Windows (GlobalMemoryStatusEx). Sem resposta: limites antigos.
#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "runtime/reescrita/px21_windows.h" // V81w
#elif defined(__APPLE__)
#include <sys/types.h>
#include <sys/sysctl.h>
#else
#include <unistd.h>
#endif

namespace px21memoria {
constexpr uint64_t kMb = 1ull << 20;
inline uint64_t doAmbiente(const char *nome) { const char *v = std::getenv(nome); return v ? std::strtoull(v, nullptr, 10) * kMb : 0u; }
inline uint64_t medirRam() {
    if (const uint64_t v = doAmbiente("PX21_RAM_MB")) return v;
#if defined(_WIN32)
    MEMORYSTATUSEX s; s.dwLength = sizeof s; return GlobalMemoryStatusEx(&s) ? uint64_t(s.ullTotalPhys) : 0u;
#elif defined(__APPLE__)
    uint64_t v = 0; size_t n = sizeof v; return sysctlbyname("hw.memsize", &v, &n, nullptr, 0) == 0 ? v : 0u;
#else
    const long p = sysconf(_SC_PHYS_PAGES), t = sysconf(_SC_PAGESIZE); return p > 0 && t > 0 ? uint64_t(p) * uint64_t(t) : 0u;
#endif
}
inline uint64_t ram() { static const uint64_t v = medirRam(); return v; }
// quanto os caches da RAM podem crescer em relacao aos limites antigos, em quartos (4 = igual): 0,5x (ate 4 GB) a 4x (32 GB ou mais)
inline uint32_t quartos() {
    static const uint32_t q = [] {
        const uint64_t r = ram(); if (!r) return 4u;
        const uint32_t k = uint32_t(std::clamp<uint64_t>((r + 1024u * kMb) / (2048u * kMb), 2u, 16u)); // +1 GB: o sistema esconde um pedaco da RAM
        std::fprintf(stderr, "[PX21-MEMORIA-V80wc] RAM %llu MB: caches a %.2fx dos limites de referencia\n", (unsigned long long)(r / kMb), double(k) / 4.0);
        return k;
    }();
    return q;
}
inline uint64_t bytes(uint64_t ref) { return ref / 4u * quartos(); }       // limite em bytes
inline size_t entradas(size_t ref) { return ref / 4u * quartos(); }         // limite em numero de entradas
// tamanho da arena de vertices dos modelos na placa (os indices ficam com 1/4). 'placa' = memoria local da placa (0 = desconhecida);
// 'unificada' = a placa usa a RAM do computador (integrada, celular): nao passa da referencia, porque sai da mesma memoria do jogo.
// PX21 V80we: o que o renderizador soube da placa (0 = ainda nao sabe)
inline std::atomic<uint64_t> &placaConhecida() { static std::atomic<uint64_t> v{0}; return v; }
inline std::atomic<bool> &placaUnificada() { static std::atomic<bool> v{false}; return v; }
inline uint64_t arenaVertices(uint64_t placa, bool unificada) {
    if (const uint64_t v = doAmbiente("PX21_VRAM_MB")) { placa = v; unificada = false; }
    placaConhecida().store(placa); placaUnificada().store(unificada); // V80we
    const uint64_t ref = 256u * kMb;
    uint64_t r = ref;
    if (unificada) r = ram() && ram() < 5120u * kMb ? ref / 2u : ref;
    else if (placa) r = placa < 1536u * kMb ? ref / 4u : placa < 3072u * kMb ? ref / 2u : placa < 7168u * kMb ? ref : ref * 2u;
    std::fprintf(stderr, "[PX21-MEMORIA-V80wc] placa %llu MB%s: arena dos modelos %llu MB\n", (unsigned long long)(placa / kMb), unificada ? " (unificada)" : "", (unsigned long long)(r / kMb));
    return r;
}
// PX21 V80we: bytes para as texturas do EE na placa. Referencia 512 MB; placa dedicada: ~35% dela (128 MB a 4 GB); integrada (usa a
// RAM do computador): a referencia escalada pela RAM, no maximo 1/6 dela; placa ainda desconhecida: a referencia.
inline uint64_t texturasPlaca() {
    uint64_t placa = placaConhecida().load(); bool unif = placaUnificada().load();
    if (const uint64_t v = doAmbiente("PX21_VRAM_MB")) { placa = v; unif = false; }
    const uint64_t ref = 512u * kMb;
    if (!placa) return ref;
    if (unif) return std::min<uint64_t>(bytes(ref), ram() ? ram() / 6u : ref);
    return std::clamp<uint64_t>(placa / 20u * 7u, 128u * kMb, 4096u * kMb);
}
// PX21 V80xk4: o mesmo para as texturas do pacote. Elas sao 8x (64 vezes os pontos da original, 16 vezes em BC7): a referencia dobra.
// Placa dedicada: a mesma parte dela (~35%); integrada: sai da RAM do computador, no maximo 1/6.
inline uint64_t texturasPacote() {
    const uint64_t placa = placaConhecida().load(), ref = 1024u * kMb;
    if (doAmbiente("PX21_VRAM_MB") || (placa && !placaUnificada().load())) return texturasPlaca();
    return std::min<uint64_t>(bytes(ref), ram() ? ram() / 6u : ref);
}
} // namespace px21memoria
