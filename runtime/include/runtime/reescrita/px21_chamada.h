#pragma once
// PX21 V80vl (etapa 17, item 14): chamada direta (jal) do codigo do EE. O destino e fixo, entao o ponteiro da funcao fica guardado no
// proprio ponto de chamada (static por ponto): sem busca em tabela a cada chamada. O ponto seguro e o mesmo de antes; o resto (salto de
// cauda, nativo que nao mexe no pc, parada) vai para px21DepoisDaChamadaV80vl. Sem fibras (PX21_FIBRAS=0): dispatchGuestBranch.
#include "ps2_runtime.h"
#include "runtime/ee_scheduler.h" // PX21 V80vp: GuestInvocation (sequencia)
#include "runtime/reescrita/px21_sem_pausa.h" // PX21 V81q
#include <vector>

bool px21FibrasLigadasV80vi() noexcept;

namespace px21chamada {
// PX21 V81q: ponto seguro no lugar (volta de laco e chamada): soma o ciclo e compara; so entra no agendador quando ha o que fazer
inline bool ponto(PS2Runtime *rt, uint32_t ciclos = 32u) noexcept
{
    if (px21pausa::segurada() > 0) return false;
    return g_px21Ee ? g_px21Ee->pontoRapido(ciclos) : rt->eeCheckpointDue(ciclos);
}
inline bool chamar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt, PS2Runtime::RecompiledFunction &f, uint32_t alvo, uint32_t origem,
                   uint32_t retorno)
{
    ctx->pc = alvo;
    if (__builtin_expect(f == nullptr, 0))
    {
        if (!px21FibrasLigadasV80vi() || !rt->hasFunction(alvo))
            return rt->dispatchGuestBranch(rdram, ctx, alvo, origem, retorno, PS2Runtime::GuestBranchKind::DirectCall, "JAL");
        f = rt->lookupFunction(alvo);
    }
    if (rt->px21PontoSeguroChamadaV80vl())
        return false; // fora da fibra o ponto seguro pede o agendador (como antes)
    f(rdram, ctx, rt);
    if (__builtin_expect(ctx->pc == retorno, 1))
        return true;
    return rt->px21DepoisDaChamadaV80vl(rdram, ctx, alvo, retorno);
}
// PX21 V80vp: sequencia de chamadas (cada uma com o proprio contexto, como uma invocacao) feita direto, na fibra atual.
// PX21 V81q: chamada pelo NOME da funcao (conversor_pc/ligar.py): o compilador pode junta-la aqui. Se o jogo trocou a funcao na tabela
// (replaceFunction), vale a da tabela.
template <PS2Runtime::RecompiledFunction Fn>
inline bool chamar(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt, PS2Runtime::RecompiledFunction &f, uint32_t alvo, uint32_t origem, uint32_t retorno)
{
    if (__builtin_expect(f != Fn, 0))
        return chamar(rdram, ctx, rt, f, alvo, origem, retorno); // 1a vez (resolve f) ou funcao trocada
    ctx->pc = alvo;
    if (g_px21Ee && ponto(rt, EeScheduler::kGuestDispatchCycles))
        return false;
    Fn(rdram, ctx, rt);
    if (__builtin_expect(ctx->pc == retorno, 1))
        return true;
    return rt->px21DepoisDaChamadaV80vl(rdram, ctx, alvo, retorno);
}
inline void sequencia(uint8_t *rdram, R5900Context *ctx, PS2Runtime *rt, std::vector<GuestInvocation> &v)
{
    for (GuestInvocation &inv : v)
    {
        R5900Context c = inv.context;
        const uint32_t alvo = c.pc;
        if (alvo == 0u || !rt->hasFunction(alvo))
            continue;
        rt->lookupFunction(alvo)(rdram, &c, rt);
        if (c.pc != 0u && !rt->px21DepoisDaChamadaV80vl(rdram, &c, alvo, 0u))
            return; // parada pedida
        if (inv.onComplete)
            inv.onComplete(c, *ctx);
    }
}
} // namespace px21chamada
