#pragma once
// PX21 V80vi (etapa 17): fibras portateis. Cada thread do jogo (e cada chamada de interrupcao) roda na sua propria pilha do PC;
// pausar = trocar de pilha, sem desmanchar a pilha do C++. Base para o codigo do EE virar chamadas diretas (sem ctx->pc e sem
// rotulos de retomada).
// Windows: CreateFiber/SwitchToFiber. Linux/macOS: ucontext (swapcontext). Android/iOS/ARM: trocar aqui por uma troca em assembly
// (mesma interface: daThreadAtual, criar, trocar, destruir) quando chegar a vez desses ports.
#include <cstddef>
#include <cstdlib>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "runtime/reescrita/px21_windows.h" // V81w
#else
#include <sys/mman.h>
#include <ucontext.h>
#include <unistd.h>
#endif
#include <cstdint>

// PX21 V80vj: x86-64 fora do Windows troca a pilha em assembly (salva rbx, rbp, r12-r15, MXCSR e controle do x87; ~10 ns, sem sistema).
#if !defined(_WIN32) && defined(__x86_64__)
#define PX21_FIBRA_ASM_X64 1
extern "C" void px21_trocar_x64(void **salvarSp, void *novoSp);
#ifndef PX21_FIBRA_ASM_DEFINIDO
#define PX21_FIBRA_ASM_DEFINIDO
__asm__(
    ".text\n"
    ".globl px21_trocar_x64\n"
#if defined(__APPLE__)
    ".globl _px21_trocar_x64\n_px21_trocar_x64:\n"
#else
    ".type px21_trocar_x64,@function\n"
#endif
    "px21_trocar_x64:\n"
    "    pushq %rbp\n"
    "    pushq %rbx\n"
    "    pushq %r12\n"
    "    pushq %r13\n"
    "    pushq %r14\n"
    "    pushq %r15\n"
    "    subq $8, %rsp\n"
    "    stmxcsr (%rsp)\n"
    "    fnstcw 4(%rsp)\n"
    "    movq %rsp, (%rdi)\n"
    "    movq %rsi, %rsp\n"
    "    ldmxcsr (%rsp)\n"
    "    fldcw 4(%rsp)\n"
    "    addq $8, %rsp\n"
    "    popq %r15\n"
    "    popq %r14\n"
    "    popq %r13\n"
    "    popq %r12\n"
    "    popq %rbx\n"
    "    popq %rbp\n"
    "    ret\n"
#if !defined(__APPLE__)
    ".size px21_trocar_x64,.-px21_trocar_x64\n"
#endif
);
#endif
#endif

namespace px21fibra {

struct Fibra
{
#if defined(_WIN32)
    void *f = nullptr;
#else
    ucontext_t uc{};
    void *sp = nullptr; // PX21 V80vj: pilha salva (troca em assembly)
    void *pilha = nullptr;
    size_t tamanho = 0;
#endif
    void (*corpo)(void *) = nullptr;
    void *arg = nullptr;
    bool daThread = false; // a fibra da propria thread (agendador): sem pilha propria
};

#if defined(_WIN32)
inline void WINAPI entradaWin(void *p)
{
    Fibra *f = static_cast<Fibra *>(p);
    f->corpo(f->arg);
    std::abort(); // o corpo nunca termina (laco)
}
#else
inline thread_local Fibra *g_entrando = nullptr; // a fibra que esta sendo ligada (makecontext nao passa ponteiro de forma portavel)
inline void entradaPosix()
{
    Fibra *f = g_entrando;
    f->corpo(f->arg);
    std::abort(); // o corpo nunca termina (laco)
}
#endif

// A thread atual vira fibra (para poder trocar com as outras e voltar).
inline Fibra *daThreadAtual()
{
    Fibra *f = new Fibra;
    f->daThread = true;
#if defined(_WIN32)
    f->f = ConvertThreadToFiber(nullptr);
    if (!f->f)
        f->f = GetCurrentFiber();
#endif
    return f;
}

// Nova fibra com pilha propria; corpo(arg) roda na primeira troca para ela.
inline Fibra *criar(size_t tamanho, void (*corpo)(void *), void *arg)
{
    Fibra *f = new Fibra;
    f->corpo = corpo;
    f->arg = arg;
#if defined(_WIN32)
    f->f = CreateFiber(tamanho, entradaWin, f);
    if (!f->f)
        std::abort();
#else
    const size_t pagina = size_t(sysconf(_SC_PAGESIZE));
    f->tamanho = tamanho + pagina;
    int flags = MAP_PRIVATE | MAP_ANONYMOUS;
#ifdef MAP_STACK
    flags |= MAP_STACK;
#endif
    f->pilha = mmap(nullptr, f->tamanho, PROT_READ | PROT_WRITE, flags, -1, 0); // so as paginas tocadas ocupam memoria
    if (f->pilha == MAP_FAILED)
        std::abort();
    mprotect(f->pilha, pagina, PROT_NONE); // pagina de guarda: estouro de pilha vira falha imediata, nao corrupcao
#if defined(PX21_FIBRA_ASM_X64)
    // Pilha inicial no formato que px21_trocar_x64 desempilha: [MXCSR|FCW][r15 r14 r13 r12 rbx rbp][retorno = entradaPosix][0].
    // Na entrada da entradaPosix o rsp fica = 8 (mod 16), como numa chamada normal.
    uintptr_t topo = (reinterpret_cast<uintptr_t>(f->pilha) + f->tamanho) & ~uintptr_t(15);
    uint64_t *s = reinterpret_cast<uint64_t *>(topo);
    *--s = 0;                                                   // retorno falso da entradaPosix (nunca usado)
    *--s = reinterpret_cast<uint64_t>(&entradaPosix);           // o "ret" da primeira troca cai aqui
    for (int i = 0; i < 6; ++i) *--s = 0;                       // rbp rbx r12 r13 r14 r15
    uint32_t csr = 0; uint16_t cw = 0;
    __asm__ volatile("stmxcsr %0" : "=m"(csr));
    __asm__ volatile("fnstcw %0" : "=m"(cw));
    *--s = uint64_t(csr) | (uint64_t(cw) << 32);                // herda o modo de FPU da thread que cria (como o getcontext fazia)
    f->sp = s;
#else
    getcontext(&f->uc);
    f->uc.uc_stack.ss_sp = f->pilha;
    f->uc.uc_stack.ss_size = f->tamanho;
    f->uc.uc_link = nullptr;
    makecontext(&f->uc, entradaPosix, 0);
#endif
#endif
    return f;
}

// Sai de "de" (guardando onde estava) e entra em "para".
inline void trocar(Fibra *de, Fibra *para)
{
#if defined(_WIN32)
    (void)de;
    SwitchToFiber(para->f);
#else
    g_entrando = para;
#if defined(PX21_FIBRA_ASM_X64)
    px21_trocar_x64(&de->sp, para->sp);
#else
    swapcontext(&de->uc, &para->uc);
#endif
#endif
}

// So para fibras que nao estao rodando.
inline void destruir(Fibra *f)
{
    if (!f)
        return;
#if defined(_WIN32)
    if (!f->daThread && f->f)
        DeleteFiber(f->f);
#else
    if (f->pilha)
        munmap(f->pilha, f->tamanho);
#endif
    delete f;
}

} // namespace px21fibra
