#pragma once
// PX21 V80vw (etapa 13, parte 1): rastreador de escritas por pagina na RAM do PS2 (32 MB = 8192 paginas de 4 KB).
//
// Para que serve: o lado do PC converte dados do jogo (texturas, modelos) e guarda o resultado. Para reaproveitar sem reler nem
// comparar os bytes a cada quadro, as paginas de onde o dado veio ficam SO LEITURA ("vigiadas"). A primeira escrita do jogo (ou de
// qualquer codigo do PC) numa pagina vigiada cai no tratador de falha: a pagina ganha uma geracao nova e volta a aceitar escrita.
// Quem guardou o resultado confere a soma das geracoes das paginas: igual = nada mudou desde a conversao.
//
// Regras:
//  - So paginas da RAM principal; a 1a pagina tambem existe espelhada depois do fim (V80vv): as duas sao protegidas juntas.
//  - Leitura feita pelo SISTEMA (read/fread direto na RAM do jogo) nao passa pelo tratador (o kernel devolveria EFAULT): quem le
//    arquivo para a RAM chama antesDoSistema() antes.
//  - Pagina que muda demais (escrita viva misturada com dado fixo) vira "quente": deixa de ser vigiada e quem usa volta a comparar.
//  - PX21_PAGINAS=0 desliga (tudo volta a comparar os bytes, como antes).
//
// Portabilidade (V81q): Linux/macOS/BSD (mprotect + sigaction), chip Apple com paginas de 16 KB, Windows (VirtualProtect + tratador vetorado).
// Sistema com outro tamanho de pagina: desligado, quem usa compara os bytes como antes.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <atomic>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#if defined(__linux__) || defined(__APPLE__) || defined(__FreeBSD__)
#include <csignal>
#define PX21_PAGINAS_POSIX 1
#endif
#include "runtime/reescrita/px21_ram.h" // V81q
#if defined(PX21_PAGINAS_POSIX) || defined(_WIN32)
#define PX21_PAGINAS_VIGIA 1
#endif

namespace px21paginas {
#if defined(__aarch64__) && !defined(_WIN32)
constexpr uint32_t kPag = 16384u; // V81q: chip Apple e Android novo (16 KB); num sistema de 4 KB cada pedaco cobre 4 paginas
#else
constexpr uint32_t kPag = 4096u;
#endif
constexpr uint32_t kRamBytes = 32u * 1024u * 1024u;
constexpr uint32_t kN = kRamBytes / kPag;
constexpr uint32_t kQuente = 48u; // falhas numa pagina ate ela deixar de ser vigiada

struct Estado {
    uint8_t *base = nullptr;
    bool ok = false;
    std::atomic<uint32_t> gen[kN];
    std::atomic<uint8_t> prot[kN];
    std::atomic<uint16_t> falhas[kN];
    std::atomic<uint64_t> poupadas{0};
#if defined(PX21_PAGINAS_POSIX)
    struct sigaction velha{};
#endif
};
inline Estado &e() { static Estado x; return x; }
inline bool ligado() { return e().ok; }

#if defined(PX21_PAGINAS_VIGIA)
inline void liberarPagina(uint32_t i) {
    Estado &E = e();
    px21ram::proteger(E.base + size_t(i) * kPag, kPag, true);
    if (i == 0u) px21ram::proteger(E.base + kRamBytes, kPag, true); // espelho da 1a pagina (V80vv)
}
// Falha de escrita no endereco 'a': true = era pagina vigiada (avisada e liberada), a instrucao pode repetir. So atomicos e a protecao.
inline bool escreveu(const uint8_t *a) {
    Estado &E = e();
    if (E.ok && a >= E.base && a < E.base + kRamBytes + kPag) {
        uint32_t i = uint32_t((a - E.base) / kPag);
        if (i >= kN) i = 0u;
        if (E.prot[i].load(std::memory_order_acquire)) {
            E.gen[i].fetch_add(1u, std::memory_order_acq_rel);
            E.prot[i].store(0u, std::memory_order_release);
            E.falhas[i].fetch_add(1u, std::memory_order_relaxed);
            
            liberarPagina(i);
            return true; // a instrucao repete e agora escreve
        }
        // pagina ja liberada por outra thread entre a falha e aqui: so repete
        if (E.prot[i].load(std::memory_order_acquire) == 0u) return true;
    }
    return false;
}
#endif
#if defined(_WIN32)
inline LONG CALLBACK aoFalhar(EXCEPTION_POINTERS *x) { // V81q: so escrita (1) proibida; o resto segue para quem tratava antes
    const EXCEPTION_RECORD &r = *x->ExceptionRecord;
    return r.ExceptionCode == EXCEPTION_ACCESS_VIOLATION && r.NumberParameters >= 2 && r.ExceptionInformation[0] == 1 &&
           escreveu(reinterpret_cast<const uint8_t *>(r.ExceptionInformation[1])) ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
}
#endif
#if defined(PX21_PAGINAS_POSIX)
inline void aoSegv(int sig, siginfo_t *info, void *uc) {
    Estado &E = e();
    if (escreveu(static_cast<const uint8_t *>(info->si_addr))) return;
    // nao e nossa: o tratador anterior (vigia de diagnostico, ou o padrao = encerra com o sinal)
    if (E.velha.sa_flags & SA_SIGINFO) { if (E.velha.sa_sigaction) { E.velha.sa_sigaction(sig, info, uc); return; } }
    else if (E.velha.sa_handler != SIG_DFL && E.velha.sa_handler != SIG_IGN && E.velha.sa_handler) { E.velha.sa_handler(sig); return; }
    signal(SIGSEGV, SIG_DFL);
    raise(SIGSEGV);
}
#endif

// Chamado uma vez, logo depois de mapear a RAM (ps2_memory.cpp).
inline void instalar(uint8_t *base) {
    Estado &E = e();
#if defined(PX21_PAGINAS_VIGIA)
    if (!base || size_t(kPag) % px21ram::pagina() != 0u) {
        return;
    }
    for (uint32_t i = 0; i < kN; ++i) { E.gen[i].store(0u); E.prot[i].store(0u); E.falhas[i].store(0u); }
    E.base = base;
#if defined(_WIN32)
    if (!AddVectoredExceptionHandler(1, aoFalhar)) { return; }
#else
    struct sigaction sa{};
    sa.sa_flags = SA_SIGINFO | SA_NODEFER;
    sigemptyset(&sa.sa_mask);
    sa.sa_sigaction = aoSegv;
    if (sigaction(SIGSEGV, &sa, &E.velha) != 0) { std::fprintf(stderr, "[PX21-PAGINAS-V80vw] sigaction falhou: desligado\n"); return; }
#if defined(__APPLE__)
    sigaction(SIGBUS, &sa, nullptr); // macOS entrega escrita em pagina protegida como SIGBUS
#endif
#endif
    E.ok = true;
#else
    (void)base; (void)E;
#endif
}

inline bool dentro(const uint8_t *p, size_t n) {
    const Estado &E = e();
    return E.ok && n && p >= E.base && p + n <= E.base + kRamBytes;
}
// Soma das geracoes das paginas de [p, p+n). Muda se qualquer pagina foi escrita desde a ultima vigia.
inline uint64_t soma(const uint8_t *p, size_t n) {
    Estado &E = e();
    const uint32_t i0 = uint32_t((p - E.base) / kPag), i1 = uint32_t((p + n - 1 - E.base) / kPag);
    uint64_t s = 0;
    for (uint32_t i = i0; i <= i1; ++i) s += E.gen[i].load(std::memory_order_acquire);
    return s;
}
// true = todas as paginas de [p, p+n) estao vigiadas agora (nenhuma escrita desde entao passou sem aviso).
inline bool todasVigiadas(const uint8_t *p, size_t n) {
    Estado &E = e();
    const uint32_t i0 = uint32_t((p - E.base) / kPag), i1 = uint32_t((p + n - 1 - E.base) / kPag);
    for (uint32_t i = i0; i <= i1; ++i) if (!E.prot[i].load(std::memory_order_acquire)) return false;
    return true;
}
// Passa a vigiar [p, p+n). false = alguma pagina e quente (nao vigiada): quem chama compara os bytes.
inline bool vigiar(const uint8_t *p, size_t n) {
#if defined(PX21_PAGINAS_VIGIA)
    Estado &E = e();
    const uint32_t i0 = uint32_t((p - E.base) / kPag), i1 = uint32_t((p + n - 1 - E.base) / kPag);
    bool todas = true;
    for (uint32_t i = i0; i <= i1; ++i) {
        if (E.falhas[i].load(std::memory_order_relaxed) >= kQuente) { todas = false; continue; }
        if (E.prot[i].load(std::memory_order_acquire)) continue;
        uint32_t j = i; // junta paginas seguidas numa chamada so
        while (j + 1u <= i1 && !E.prot[j + 1u].load(std::memory_order_acquire) && E.falhas[j + 1u].load(std::memory_order_relaxed) < kQuente) ++j;
        for (uint32_t k = i; k <= j; ++k) E.prot[k].store(1u, std::memory_order_release);
        px21ram::proteger(E.base + size_t(i) * kPag, size_t(j - i + 1u) * kPag, false);
        if (i == 0u) px21ram::proteger(E.base + kRamBytes, kPag, false);
        
        i = j;
    }
    return todas;
#else
    (void)p; (void)n; return false;
#endif
}
// Antes do SISTEMA escrever em [p, p+n) (read/fread de arquivo direto na RAM): libera as paginas e marca como escritas.
inline void antesDoSistema(const void *pv, size_t n) {
#if defined(PX21_PAGINAS_VIGIA)
    Estado &E = e();
    const uint8_t *p = static_cast<const uint8_t *>(pv);
    if (!E.ok || !n || p + n <= E.base || p >= E.base + kRamBytes + kPag) return;
    const uint8_t *ini = p < E.base ? E.base : p;
    const uint8_t *fim = p + n > E.base + kRamBytes ? E.base + kRamBytes : p + n;
    if (fim <= ini) { ini = E.base; fim = E.base + 1; } // so o espelho: e a pagina 0
    const uint32_t i0 = uint32_t((ini - E.base) / kPag), i1 = uint32_t((fim - 1 - E.base) / kPag);
    for (uint32_t i = i0; i <= i1; ++i) {
        if (!E.prot[i].load(std::memory_order_acquire)) continue;
        E.gen[i].fetch_add(1u, std::memory_order_acq_rel);
        E.prot[i].store(0u, std::memory_order_release);
        liberarPagina(i);
        
    }
#else
    (void)pv; (void)n;
#endif
}
// PX21 V80zc: pagina quente que apareceu igual em 60 comparacoes seguidas (ex.: so foi escrita durante o carregamento) volta a ser
// vigiada, com 4 chances; se voltar a mudar muito, fica quente de novo.
constexpr uint32_t kEsfria = 60u;
inline void esfriou(uint32_t i) { e().falhas[i].store(uint16_t(kQuente - 4u), std::memory_order_relaxed); }
inline void relatorio() {
    const Estado &E = e();
    if (!E.ok) return;
}
} // namespace px21paginas
