#pragma once
// PX21 V81u: pecas que o conversor usa em QUALQUER jogo (conversor_pc/ligar.py). O Ben 10 atual nao inclui este arquivo.
//  volta():       laco que so gira esperando a memoria mudar (achado por esperas.py). As primeiras voltas seguem direto (o sinal costuma vir logo);
//                 depois a tarefa cochila 0,1 ms por volta, em vez de queimar um nucleo, e o relogio do jogo anda o tempo que passou de verdade.
//  porPonteiro(): chamada por endereco guardado (metodo virtual, aviso). O ponto de chamada lembra o ultimo destino: igual = chamada direta, sem busca.
#include <chrono>
#include <thread>
#include "runtime/reescrita/px21_chamada.h"
#if defined(_WIN32)
extern "C" __declspec(dllimport) void *__stdcall CreateWaitableTimerExW(void *, const wchar_t *, unsigned long, unsigned long);
extern "C" __declspec(dllimport) int __stdcall SetWaitableTimer(void *, const union _LARGE_INTEGER *, long, void(__stdcall *)(void *, unsigned long, unsigned long), void *, int);
extern "C" __declspec(dllimport) unsigned long __stdcall WaitForSingleObject(void *, unsigned long);
#endif
namespace px21girando {
inline void cochilar()
{
#if defined(_WIN32) // o sono comum do Windows passa de 1 ms (ate 15): relogio de alta resolucao (Windows 10 1803+); sem ele, so cede a vez
    static thread_local void *const h = CreateWaitableTimerExW(nullptr, nullptr, 2u /*HIGH_RESOLUTION*/, 0x1F0003u);
    long long t = -1000; // 0,1 ms
    if (h && SetWaitableTimer(h, reinterpret_cast<const union _LARGE_INTEGER *>(&t), 0, nullptr, nullptr, 0)) WaitForSingleObject(h, 5u);
    else std::this_thread::yield();
#else
    std::this_thread::sleep_for(std::chrono::microseconds(100));
#endif
}
inline bool volta(PS2Runtime *rt) noexcept
{
    using R = std::chrono::steady_clock;
    static thread_local uint32_t giros = 0;
    static thread_local R::time_point ultima{};
    const auto agora = R::now();
    if (agora - ultima > std::chrono::microseconds(50)) giros = 0; // outra espera
    ultima = agora;
    if (++giros < 256u) return px21chamada::ponto(rt);
    cochilar();
    ultima = R::now();
    const auto ns = std::chrono::duration_cast<std::chrono::nanoseconds>(ultima - agora).count();
    return px21chamada::ponto(rt, static_cast<uint32_t>(std::min<long long>(ns, 5000000) * 295 / 1000) + 32u); // 294,9 MHz
}
struct Lembra { uint32_t alvo = 0; PS2Runtime::RecompiledFunction f = nullptr; };
// V81z: quem chama e o codigo que o conversor escreve (ligar.py); no Ben 10 pronto ninguem usa. NAO APAGAR.
inline bool porPonteiro(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt, Lembra &c, uint32_t alvo, uint32_t origem, uint32_t retorno)
{
    if (__builtin_expect(c.alvo != alvo || !c.f, 0))
    {
        if (!px21FibrasLigadasV80vi() || !rt->hasFunction(alvo))
            return rt->dispatchGuestBranch(rdram, ctx, alvo, origem, retorno, PS2Runtime::GuestBranchKind::IndirectCall, "JALR");
        c.f = rt->lookupFunction(alvo);
        c.alvo = alvo;
    }
    ctx->pc = alvo;
    if (px21chamada::ponto(rt, EeScheduler::kGuestDispatchCycles)) return false;
    c.f(rdram, ctx, rt);
    if (__builtin_expect(ctx->pc == retorno, 1)) return true;
    return rt->px21DepoisDaChamadaV80vl(rdram, ctx, alvo, retorno);
}
} // namespace px21girando
