PX21MUD1
=sub_0012EEA0_0x12eea0.cpp 2831
a0 4
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/px21_topo_livre_v80de.h" // V80de
#include <cstdio>
#include <cstdlib> // V80dc
d3 1
d5 2
a6 1
#include "runtime/reescrita/px21_chamada.h" // PX21 V80vl
d12 1
a13 4
#ifdef PS2_FUNCTION_LOG_TRACKER
#include "ps2_log.h"
#endif
#include "px21_codigo_pc.h" // PX21 V81p: passada do conversor + V81q: ligada
d15 1
a15 1
// Function: sub_0012EEA0
a16 15
// BEN10-DOC-FUNCTION-MAP-V2 — FUNC 0x0012EEA0
//
// EE heap/pool init. O port usa pool ampliado ~20.5 MiB e heap limit 0x01F00000. Fix permanente; nao aumentar
// novamente para tratar a tela preta.
static void px21ilha_0(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) { // V81s: trecho nosso separado pelo conversor
    (void)rdram; (void)ctx; (void)runtime;
    {
        // V80de: o pool original (21 MB) so cabe com o topo da RAM livre; sem ele, 20 MB como antes (PX21_POOL_ORIGINAL_V80DC=1 forca)
        const uint32_t original = READ32(ADD32(GPR_U32(ctx, 2), 2056));
        uint32_t reduced = original;
        // V80dc: PX21_POOL_KIB_V80DC=N fixa o tamanho em KiB (teste de folga acima do original; o pool sai do mesmo heap das
        // outras reservas do jogo, ate 0x01F00000 - se nao couber, o log mostra o ERRO logo abaixo)
        SET_GPR_S32(ctx, 16, (int32_t)reduced);
    }
}
d26 1
a26 1
            px21RetomadaPerdidaV80vp(ctx->pc, 0x0012EEA0u); // PX21 V80vt: retorno de chamada nao e mais retomavel
a52 1
    ctx->pc = 0x12EECCu;
d54 1
a54 7
    // BEN10-POOL21-TEST: experimento temporario, nao e correcao definitiva.
    // PX21 V80dc: o experimento acima (21 MB -> 20 MB) fazia o CMemoryManager do jogo ficar sem memoria e parar em
    // 0x1385c0 ("Out of memory in CMemoryManager::Allocate", teste 180833: faltaram 164k para um pedido de 1024k).
    // Padrao agora: o tamanho ORIGINAL que o jogo pede (como no PS2). PX21_POOL_ORIGINAL_V80DC=0 volta aos 20 MB.
    PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g2,2); PC_G(g29,29); PC_G(g31,31); PC_G(g4,4); PC_G(g5,5);
    px21ilha_0(rdram, ctx, runtime);
    PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g2,2); PC_L(g29,29); PC_L(g31,31); PC_L(g4,4); PC_L(g5,5);
a58 2
    ;

a68 2
    if (PC_U32(g2) && READ32(PC_U32(g2)) == 0u) // V80dc: campo +0 = inicio do pool (malloc de func_138488)
        std::fprintf(stderr, "[PX21-POOL-V80dc] ERRO: o malloc do pool do CMemoryManager devolveu 0 (falta de heap)\n");
d79 1
a79 1
    PC_L(g2,2); PC_LIXO(LG(g31,31) LG(g4,4) LG(g5,5))
d83 1
a83 1
    PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g2,2); PC_G(g29,29); PC_G(g31,31); PC_G(g4,4); PC_G(g5,5);
d85 1
a85 1
    PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g2,2); PC_L(g29,29); PC_L(g31,31); PC_L(g4,4); PC_L(g5,5);
d101 1
a101 1
    PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g2,2); PC_G(g29,29); return;

~sub_0012EEA0_0x12eea0.cpp 788ff9c427f39cc9
=sub_00148178_0x148178.cpp 98616
a1 1
#include "runtime/reescrita/px21_blocos_jogo.h" // PX21 V80uk
d3 1
d5 3
d14 2
a16 5
#ifdef PS2_FUNCTION_LOG_TRACKER
#include "ps2_log.h"
#endif
#include "runtime/reescrita/px21_chamada.h" // PX21 V80vl
#include "px21_codigo_pc.h" // PX21 V81p: passada do conversor + V81q: ligada
d18 1
a18 1
// Function: sub_00148178
a19 1
// PX21 V80vr: rotulos desta funcao que podem ser destino de salto (os do switch de entrada)
a21 1

d23 2
a24 3
    uint64_t g1 = 0; __m128i g2 = _mm_setzero_si128(); __m128i g3 = _mm_setzero_si128(); __m128i g4 = _mm_setzero_si128(); __m128i g5 = _mm_setzero_si128(); __m128i g6 = _mm_setzero_si128(); uint64_t g7 = 0; uint64_t g8 = 0; uint64_t g9 = 0; uint64_t g10 = 0; uint64_t g11 = 0; uint64_t g12 = 0; uint64_t g13 = 0; uint64_t g14 = 0; uint64_t g16 = 0; uint64_t g17 = 0; uint64_t g18 = 0; uint64_t g19 = 0; uint64_t g20 = 0; uint64_t g21 = 0; uint64_t g22 = 0; uint64_t g23 = 0; uint64_t g29 = 0; uint64_t g30 = 0; uint64_t g31 = 0; float pf0 = 0; float pf1 = 0; float pf2 = 0; float pf3 = 0; float pf4 = 0; float pf5 = 0; float pf20 = 0; float pf21 = 0; float pf22 = 0; float pf23 = 0; float pf24 = 0; float pf25 = 0; float pf26 = 0; float pf27 = 0; float pf28 = 0; float pf29 = 0; __m128 pv0 = _mm_setzero_ps(); __m128 pv1 = _mm_setzero_ps(); __m128 pv2 = _mm_setzero_ps(); __m128 pv3 = _mm_setzero_ps(); __m128 pv4 = _mm_setzero_ps(); __m128 pv5 = _mm_setzero_ps(); __m128 pv6 = _mm_setzero_ps(); __m128 pv7 = _mm_setzero_ps(); __m128 pv8 = _mm_setzero_ps(); __m128 pv9 = _mm_setzero_ps(); __m128 pv10 = _mm_setzero_ps(); __m128 pv11 = _mm_setzero_ps(); __m128 pv12 = _mm_setzero_ps();
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    px21bloco::Zona z(rdram, runtime, "148178"); // PX21 V80uk: sem lista (gerado por roteiros/gerar_direto.py)
d26 1
a26 1
px21_salto_local_V80vr: // PX21 V80vr: entrada dos saltos locais (ctx->pc = destino)
d3424 1
a3424 1
            px21RetomadaPerdidaV80vp(ctx->pc, 0x00148178u); // PX21 V80vt: retorno de chamada nao e mais retomavel
d3542 3
a3544 6
    ctx->pc = 0x205600u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x205600u, 0x1481F0u, 0x1481F8u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d3917 1
a3917 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d3976 1
a3976 1
        const bool branch_taken_0x14839c = (PC_S32V(g2) <= 0);
d4044 1
a4044 1
    PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g6,6); PC_G(g8,8); PC_G(g9,9); ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d4203 1
a4203 1
    PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d4375 1
a4375 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d4579 3
a4581 6
    ctx->pc = 0x10DB50u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x10DB50u, 0x1485F8u, 0x148600u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d4600 3
a4602 6
    ctx->pc = 0x10DA08u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x10DA08u, 0x148608u, 0x148610u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d4767 1
a4767 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 8), PC_U32V(g4));
d4805 1
a4805 1
    if (z.on) z.nMat = 12; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d4814 1
a4814 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d4820 1
a4820 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d4826 1
a4826 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d4832 1
a4832 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d4847 1
a4847 1
    if (z.on) { z.vetor(4, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 0), PC_VEC(g6));
d4853 1
a4853 1
    if (z.on) { z.vetor(5, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 16), PC_VEC(g6));
d4859 1
a4859 1
    if (z.on) { z.vetor(6, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 32), PC_VEC(g6));
d4865 1
a4865 1
    if (z.on) { z.vetor(7, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 48), PC_VEC(g6));
d4880 1
a4880 1
    if (z.on) { z.vetor(8, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d4886 1
a4886 1
    if (z.on) { z.vetor(9, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d4892 1
a4892 1
    if (z.on) { z.vetor(10, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d4899 1
a4899 1
    if (z.on) { z.vetor(11, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d4977 1
a4977 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d4986 1
a4986 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 0), PC_VEC(g6));
d4992 1
a4992 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 16), PC_VEC(g6));
d4998 1
a4998 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 32), PC_VEC(g6));
d5004 1
a5004 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 48), PC_VEC(g6));
d5016 1
a5016 1
    if (z.on) { z.vetor(4, PC_VEC(g2)); } else WRITE128(ADD32(PC_U32V(g5), 64), PC_VEC(g2));
d5031 1
a5031 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d5152 1
a5152 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d5161 1
a5161 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 0), PC_VEC(g6));
d5167 1
a5167 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 16), PC_VEC(g6));
d5173 1
a5173 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 32), PC_VEC(g6));
d5179 1
a5179 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 48), PC_VEC(g6));
d5191 1
a5191 1
    if (z.on) { z.vetor(4, PC_VEC(g2)); } else WRITE128(ADD32(PC_U32V(g5), 64), PC_VEC(g2));
d5206 1
a5206 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d5241 1
a5241 1
    if (z.on) z.nMat = 4; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d5250 1
a5250 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d5256 1
a5256 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d5262 1
a5262 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d5268 1
a5268 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d5298 1
a5298 1
    if (z.on) { z.matrizes(4, 0, z.nMat, false); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d5332 3
a5334 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x148934u, 0x14893Cu, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d5357 3
a5359 6
    ctx->pc = 0x1196A8u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1196A8u, 0x148948u, 0x148950u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d5487 1
a5487 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), 0u);
d5502 1
a5502 1
    if (z.on) { z.reg[0] = PC_U64V(g2); } else WRITE64(ADD32(PC_U32V(g5), 20), PC_U64V(g2));
d5505 1
a5505 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64V(g4));
d5508 1
a5508 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g9));
d5511 1
a5511 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d5526 1
a5526 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 4), PC_U64V(g4));
d5532 1
a5532 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d5541 1
a5541 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 4), PC_U32V(g2));
d5544 1
a5544 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g7));
d5617 1
a5617 2
        z.fechar();
        if (px21CasoLocalV80vr(jumpTarget)) { // PX21 V80vr: destino dentro desta funcao: salto local
d5619 1
a5619 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d5623 1
a5623 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
d5625 1
a5625 2
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
        z.abrir();
d5683 1
a5683 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d5689 1
a5689 1
    if (z.on) { z.reg[0] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64(g8));
d5692 1
a5692 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g9));
d5696 1
a5696 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g10));
d5702 1
a5702 1
        if (z.on) { z.reg[1] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64V(g4));
d5708 1
a5708 1
        if (z.on) { z.reg[1] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64V(g4));
d6027 1
a6027 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d6033 1
a6033 1
    if (z.on) { z.reg[0] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64(g8));
d6036 1
a6036 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64V(g4));
d6039 1
a6039 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g9));
d6042 1
a6042 1
    if (z.on) { z.reg[1] = PC_U64(g10); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g10));
d6057 1
a6057 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d6063 1
a6063 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d6072 1
a6072 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d6075 1
a6075 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d6096 1
a6096 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d6244 1
a6244 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d6250 1
a6250 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d6253 1
a6253 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g9));
d6256 1
a6256 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g10));
d6259 1
a6259 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d6274 1
a6274 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d6280 1
a6280 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d6289 1
a6289 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d6292 1
a6292 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d6313 1
a6313 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d6364 1
a6364 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g3), 3), (uint8_t)PC_U32V(g5));
d6370 1
a6370 1
    if (z.on) { z.cadeia = PC_U32V(g4); } else WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g4));
d6376 1
a6376 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g3), 2), (uint8_t)0u);
d6394 1
a6394 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 8), 0u);
d6406 1
a6406 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 12), PC_U32(g7));
d6415 1
a6415 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 16), PC_U32(g8));
d6424 1
a6424 1
    if (z.on) { z.cor0 = PC_U32V(g2); } else WRITE32(ADD32(PC_U32(g9), 20), PC_U32V(g2));
d6430 1
a6430 1
    if (z.on) { z.cor1 = PC_U32(g20); } else WRITE32(ADD32(PC_U32V(g5), 4), PC_U32(g20));
d6516 1
a6516 1
    if (z.on) { z.programa = PC_U32V(g2); } else WRITE32(ADD32(PC_U32(g9), 28), PC_U32V(g2));
d6538 1
a6538 1
    if (z.on) { z.programa = 0u; } else WRITE32(ADD32(PC_U32(g9), 28), 0u);
d6565 1
a6565 1
    if (z.on) { z.parte(); } else WRITE16(ADD32(PC_U32V(g4), 0), (uint16_t)PC_U32V(g2));
d6710 1
a6710 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d6873 3
a6875 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x148FACu, 0x148FB4u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d6933 1
a6933 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), 0u);
d6939 1
a6939 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 12), PC_U32(g7));
d6948 1
a6948 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d6957 1
a6957 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 4), PC_U32V(g2));
d6966 1
a6966 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), PC_U32V(g2));
d6975 1
a6975 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32V(g2));
d6993 1
a6993 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 0, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 16), 0u);
d7005 1
a7005 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 1, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 20), 0u);
d7017 1
a7017 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 2, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d7029 1
a7029 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 3, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 28), 0u);
d7041 1
a7041 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 4, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 32), 0u);
d7053 1
a7053 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 5, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 36), 0u);
d7059 1
a7059 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 6, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 40), PC_U32(g17));
d7065 1
a7065 1
    if (z.on) { const auto x = PC_U32(g20); std::memcpy(z.vw + 7, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 44), PC_U32(g20));
d7071 1
a7071 1
    if (z.on) { const auto x = PC_U32(g12); std::memcpy(z.vw + 8, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 48), PC_U32(g12));
d7077 1
a7077 1
    if (z.on) { const auto x = PC_U32(g12); std::memcpy(z.vw + 9, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 52), PC_U32(g12));
d7083 1
a7083 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 10, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 56), PC_U32(g17));
d7089 1
a7089 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 11, &x, 4); z.vertices((px21fluxo::r32(rdram, 0x267e04u) >> 15) & 0x7FFu, 1, 0, {0x01, 0x05, 0x05}); } else WRITE32(ADD32(PC_U32V(g3), 60), 0u);
d7110 1
a7110 1
    if (z.on) { z.fechar(); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d7143 1
a7143 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), PC_U32V(g2));
d7149 1
a7149 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32(g7), 20), PC_U64V(g4));
d7152 1
a7152 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g13));
d7167 1
a7167 1
    if (!z.on) WRITE64(ADD32(PC_U32(g7), 4), PC_U64V(g4));
d7173 1
a7173 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d7182 1
a7182 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d7185 1
a7185 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g18));
d7206 1
a7206 1
    if (z.on) { z.estado({0x42}); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d7240 3
a7242 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x149184u, 0x14918Cu, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d7291 1
a7291 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), 0u);
d7303 1
a7303 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 12), PC_U32(g8));
d7312 1
a7312 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d7321 1
a7321 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g3));
d7330 1
a7330 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 8), PC_U32V(g4));
d7339 1
a7339 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 12), PC_U32V(g3));
d7390 1
a7390 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 0, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d7405 1
a7405 1
    if (z.on) { const auto x = PC_U32V(g3); std::memcpy(z.vw + 1, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 20), PC_U32V(g3));
d7420 1
a7420 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 2, &x, 4);  } else WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d7432 1
a7432 1
    if (z.on) { const auto x = PC_U32(g14); std::memcpy(z.vw + 3, &x, 4);  } else WRITE32(ADD32(PC_U32(g7), 8), PC_U32(g14));
d7444 1
a7444 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 4, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 32), 0u);
d7453 1
a7453 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 5, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 36), 0u);
d7459 1
a7459 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 6, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 40), 0u);
d7465 1
a7465 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 7, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 44), 0u);
d7495 1
a7495 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 8, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 48), PC_U32V(g2));
d7525 1
a7525 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 9, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 52), PC_U32V(g2));
d7531 1
a7531 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 10, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 56), PC_U32(g17));
d7537 1
a7537 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 11, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 60), 0u);
d7571 3
a7573 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14932Cu, 0x149334u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d7592 1
a7592 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 12, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 0), PC_U32V(g2));
d7616 1
a7616 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 13, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 0), PC_U32V(g2));
d7628 1
a7628 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 14, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 4), 0u);
d7640 1
a7640 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 15, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 8), 0u);
d7670 1
a7670 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 16, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 12), PC_U32V(g2));
d7700 1
a7700 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 17, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 16), PC_U32V(g2));
d7706 1
a7706 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 18, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 20), PC_U32(g17));
d7712 1
a7712 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 19, &x, 4); z.vertices((px21fluxo::r32(rdram, 0x267e14u) >> 15) & 0x7FFu, 1, 0, {0x01, 0x03, 0x05, 0x03, 0x05}); } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d7733 1
a7733 1
    if (z.on) { z.fechar(); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d7766 1
a7766 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), PC_U32V(g2));
d7772 1
a7772 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32(g7), 20), PC_U64V(g4));
d7775 1
a7775 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g11));
d7790 1
a7790 1
    if (!z.on) WRITE64(ADD32(PC_U32(g7), 4), PC_U64V(g4));
d7796 1
a7796 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d7805 1
a7805 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d7808 1
a7808 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g18));
d7829 1
a7829 1
    if (z.on) { z.estado({0x4E}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d7860 3
a7862 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14949Cu, 0x1494A4u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d7924 3
a7926 6
    ctx->pc = 0x1CD650u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1CD650u, 0x1494D4u, 0x1494DCu, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d7959 3
a7961 6
    ctx->pc = 0x1CCF38u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1CCF38u, 0x1494E8u, 0x1494F0u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d8168 1
a8168 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d8213 1
a8213 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d8270 1
a8270 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d8399 1
a8399 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 8), PC_U32(g16));
d8405 1
a8405 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g3));
d8417 1
a8417 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d8423 1
a8423 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d8429 1
a8429 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d8435 1
a8435 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d8585 1
a8585 1
    if (z.on) { z.vetor(4, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32(g7), 80), PC_VEC(g3));
d8741 1
a8741 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d8780 1
a8780 1
    if (z.on) { z.matrizes(4, 0, z.nMat, false); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d8811 3
a8813 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x149948u, 0x149950u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d8874 1
a8874 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d8880 1
a8880 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d8883 1
a8883 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d8886 1
a8886 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g19));
d8889 1
a8889 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g18));
d8904 1
a8904 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d8910 1
a8910 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d8919 1
a8919 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d8922 1
a8922 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d8943 1
a8943 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d8959 3
a8961 6
    ctx->pc = 0x1196A8u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1196A8u, 0x149A00u, 0x149A08u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d8994 1
a8994 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g4), 3), (uint8_t)PC_U32V(g5));
d9018 1
a9018 1
    if (z.on) { z.cadeia = PC_U32(g7); } else WRITE32(ADD32(PC_U32V(g2), 4), PC_U32(g7));
d9033 1
a9033 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g2), 2), (uint8_t)0u);
d9051 1
a9051 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 8), 0u);
d9063 1
a9063 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 12), PC_U32(g16));
d9075 1
a9075 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 16), PC_U32(g9));
d9081 1
a9081 1
    if (z.on) { z.cor0 = PC_U32V(g6); } else WRITE32(ADD32(PC_U32V(g3), 20), PC_U32V(g6));
d9087 1
a9087 1
    if (z.on) { z.cor1 = 0u; } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d9105 1
a9105 1
    if (z.on) { z.programa = PC_U32V(g2); } else WRITE32(ADD32(PC_U32V(g3), 28), PC_U32V(g2));
d9123 1
a9123 1
    if (z.on) { z.parte(); } else WRITE16(ADD32(PC_U32V(g2), 0), (uint16_t)PC_U32V(g4));
d9171 1
a9171 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), PC_U32(g13));
d9177 1
a9177 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d9180 1
a9180 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 40), PC_U64(g14));
d9183 1
a9183 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g18));
d9186 1
a9186 1
    if (z.on) { z.reg[1] = PC_U64(g7); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g7));
d9189 1
a9189 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g19));
d9192 1
a9192 1
    if (z.on) { z.reg[2] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 32), PC_U64(g8));
d9207 1
a9207 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d9213 1
a9213 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d9222 1
a9222 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d9225 1
a9225 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g10));
d9246 1
a9246 1
    if (z.on) { z.estado({0x42, 0x47, 0x4E}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d9273 1
a9273 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d9309 1
a9309 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g2), 2), (uint8_t)0u);
d9333 1
a9333 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g2), 3), (uint8_t)PC_U32V(g3));
d9339 1
a9339 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g5));
d9345 1
a9345 1
    if (z.on) { z.programaVu(0x21c830u); } else WRITE16(ADD32(PC_U32V(g3), 0), (uint16_t)PC_U32V(g4));
d9363 1
a9363 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 8), 0u);
d9369 1
a9369 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 12), 0u);
d9739 1
a9739 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d9798 1
a9798 1
        const bool branch_taken_0x149da4 = (PC_S32V(g2) <= 0);
d9866 1
a9866 1
    PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g6,6); PC_G(g8,8); PC_G(g9,9); ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d10025 1
a10025 1
    PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d10197 1
a10197 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d10401 3
a10403 6
    ctx->pc = 0x10DB50u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x10DB50u, 0x14A000u, 0x14A008u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d10422 3
a10424 6
    ctx->pc = 0x10DA08u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x10DA08u, 0x14A010u, 0x14A018u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d10589 1
a10589 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 8), PC_U32V(g4));
d10627 1
a10627 1
    if (z.on) z.nMat = 12; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d10636 1
a10636 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d10642 1
a10642 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d10648 1
a10648 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d10654 1
a10654 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d10669 1
a10669 1
    if (z.on) { z.vetor(4, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 0), PC_VEC(g6));
d10675 1
a10675 1
    if (z.on) { z.vetor(5, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 16), PC_VEC(g6));
d10681 1
a10681 1
    if (z.on) { z.vetor(6, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 32), PC_VEC(g6));
d10687 1
a10687 1
    if (z.on) { z.vetor(7, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g2), 48), PC_VEC(g6));
d10702 1
a10702 1
    if (z.on) { z.vetor(8, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d10708 1
a10708 1
    if (z.on) { z.vetor(9, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d10714 1
a10714 1
    if (z.on) { z.vetor(10, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d10721 1
a10721 1
    if (z.on) { z.vetor(11, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d10799 1
a10799 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d10808 1
a10808 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 0), PC_VEC(g6));
d10814 1
a10814 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 16), PC_VEC(g6));
d10820 1
a10820 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 32), PC_VEC(g6));
d10826 1
a10826 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 48), PC_VEC(g6));
d10838 1
a10838 1
    if (z.on) { z.vetor(4, PC_VEC(g2)); } else WRITE128(ADD32(PC_U32V(g5), 64), PC_VEC(g2));
d10853 1
a10853 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d10974 1
a10974 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d10983 1
a10983 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 0), PC_VEC(g6));
d10989 1
a10989 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 16), PC_VEC(g6));
d10995 1
a10995 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 32), PC_VEC(g6));
d11001 1
a11001 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g5), 48), PC_VEC(g6));
d11013 1
a11013 1
    if (z.on) { z.vetor(4, PC_VEC(g2)); } else WRITE128(ADD32(PC_U32V(g5), 64), PC_VEC(g2));
d11028 1
a11028 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d11063 1
a11063 1
    if (z.on) z.nMat = 4; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g2));
d11072 1
a11072 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d11078 1
a11078 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d11084 1
a11084 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d11090 1
a11090 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d11120 1
a11120 1
    if (z.on) { z.matrizes(4, 0, z.nMat, false); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d11178 3
a11180 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14A34Cu, 0x14A354u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d11226 3
a11228 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14A36Cu, 0x14A374u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d11251 3
a11253 6
    ctx->pc = 0x1196A8u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1196A8u, 0x14A380u, 0x14A388u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d11381 1
a11381 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), 0u);
d11396 1
a11396 1
    if (z.on) { z.reg[0] = PC_U64V(g2); } else WRITE64(ADD32(PC_U32V(g5), 20), PC_U64V(g2));
d11399 1
a11399 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64V(g4));
d11402 1
a11402 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g9));
d11405 1
a11405 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d11420 1
a11420 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 4), PC_U64V(g4));
d11426 1
a11426 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d11435 1
a11435 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 4), PC_U32V(g2));
d11438 1
a11438 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g7));
d11511 1
a11511 2
        z.fechar();
        if (px21CasoLocalV80vr(jumpTarget)) { // PX21 V80vr: destino dentro desta funcao: salto local
d11513 1
a11513 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d11517 1
a11517 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
d11519 1
a11519 2
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
        z.abrir();
d11577 1
a11577 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d11583 1
a11583 1
    if (z.on) { z.reg[0] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64(g8));
d11586 1
a11586 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g9));
d11590 1
a11590 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g10));
d11596 1
a11596 1
        if (z.on) { z.reg[1] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64V(g4));
d11602 1
a11602 1
        if (z.on) { z.reg[1] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64V(g4));
d11921 1
a11921 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d11927 1
a11927 1
    if (z.on) { z.reg[0] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64(g8));
d11930 1
a11930 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64V(g4));
d11933 1
a11933 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g9));
d11936 1
a11936 1
    if (z.on) { z.reg[1] = PC_U64(g10); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g10));
d11951 1
a11951 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d11957 1
a11957 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d11966 1
a11966 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d11969 1
a11969 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d11990 1
a11990 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d12138 1
a12138 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d12144 1
a12144 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d12147 1
a12147 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g9));
d12150 1
a12150 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g10));
d12153 1
a12153 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d12168 1
a12168 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d12174 1
a12174 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d12183 1
a12183 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d12186 1
a12186 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d12207 1
a12207 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d12258 1
a12258 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g3), 3), (uint8_t)PC_U32V(g5));
d12264 1
a12264 1
    if (z.on) { z.cadeia = PC_U32V(g4); } else WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g4));
d12270 1
a12270 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g3), 2), (uint8_t)0u);
d12288 1
a12288 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 8), 0u);
d12300 1
a12300 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 12), PC_U32(g7));
d12309 1
a12309 1
    if (!z.on) WRITE32(ADD32(PC_U32(g9), 16), PC_U32(g8));
d12318 1
a12318 1
    if (z.on) { z.cor0 = PC_U32V(g2); } else WRITE32(ADD32(PC_U32(g9), 20), PC_U32V(g2));
d12324 1
a12324 1
    if (z.on) { z.cor1 = PC_U32(g20); } else WRITE32(ADD32(PC_U32V(g5), 4), PC_U32(g20));
d12410 1
a12410 1
    if (z.on) { z.programa = PC_U32V(g2); } else WRITE32(ADD32(PC_U32(g9), 28), PC_U32V(g2));
d12432 1
a12432 1
    if (z.on) { z.programa = 0u; } else WRITE32(ADD32(PC_U32(g9), 28), 0u);
d12459 1
a12459 1
    if (z.on) { z.parte(); } else WRITE16(ADD32(PC_U32V(g4), 0), (uint16_t)PC_U32V(g2));
d12604 1
a12604 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d12767 3
a12769 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14A9E4u, 0x14A9ECu, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d12827 1
a12827 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), 0u);
d12833 1
a12833 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 12), PC_U32(g7));
d12842 1
a12842 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d12851 1
a12851 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 4), PC_U32V(g2));
d12860 1
a12860 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), PC_U32V(g2));
d12869 1
a12869 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32V(g2));
d12887 1
a12887 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 0, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 16), 0u);
d12899 1
a12899 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 1, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 20), 0u);
d12911 1
a12911 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 2, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d12923 1
a12923 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 3, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 28), 0u);
d12935 1
a12935 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 4, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 32), 0u);
d12947 1
a12947 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 5, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 36), 0u);
d12953 1
a12953 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 6, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 40), PC_U32(g17));
d12959 1
a12959 1
    if (z.on) { const auto x = PC_U32(g20); std::memcpy(z.vw + 7, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 44), PC_U32(g20));
d12965 1
a12965 1
    if (z.on) { const auto x = PC_U32(g12); std::memcpy(z.vw + 8, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 48), PC_U32(g12));
d12971 1
a12971 1
    if (z.on) { const auto x = PC_U32(g12); std::memcpy(z.vw + 9, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 52), PC_U32(g12));
d12977 1
a12977 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 10, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 56), PC_U32(g17));
d12983 1
a12983 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 11, &x, 4); z.vertices((px21fluxo::r32(rdram, 0x267e04u) >> 15) & 0x7FFu, 1, 0, {0x01, 0x05, 0x05}); } else WRITE32(ADD32(PC_U32V(g3), 60), 0u);
d13004 1
a13004 1
    if (z.on) { z.fechar(); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d13037 1
a13037 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), PC_U32V(g2));
d13043 1
a13043 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32(g7), 20), PC_U64V(g4));
d13046 1
a13046 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g13));
d13061 1
a13061 1
    if (!z.on) WRITE64(ADD32(PC_U32(g7), 4), PC_U64V(g4));
d13067 1
a13067 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d13076 1
a13076 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d13079 1
a13079 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g18));
d13100 1
a13100 1
    if (z.on) { z.estado({0x42}); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d13134 3
a13136 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14ABBCu, 0x14ABC4u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d13185 1
a13185 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 8), 0u);
d13197 1
a13197 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 12), PC_U32(g8));
d13206 1
a13206 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d13215 1
a13215 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g3));
d13224 1
a13224 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 8), PC_U32V(g4));
d13233 1
a13233 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 12), PC_U32V(g3));
d13284 1
a13284 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 0, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 16), PC_U32V(g2));
d13299 1
a13299 1
    if (z.on) { const auto x = PC_U32V(g3); std::memcpy(z.vw + 1, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 20), PC_U32V(g3));
d13314 1
a13314 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 2, &x, 4);  } else WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d13326 1
a13326 1
    if (z.on) { const auto x = PC_U32(g14); std::memcpy(z.vw + 3, &x, 4);  } else WRITE32(ADD32(PC_U32(g7), 8), PC_U32(g14));
d13338 1
a13338 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 4, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 32), 0u);
d13347 1
a13347 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 5, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 36), 0u);
d13353 1
a13353 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 6, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 40), 0u);
d13359 1
a13359 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 7, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 44), 0u);
d13389 1
a13389 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 8, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 48), PC_U32V(g2));
d13419 1
a13419 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 9, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 52), PC_U32V(g2));
d13425 1
a13425 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 10, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 56), PC_U32(g17));
d13431 1
a13431 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 11, &x, 4);  } else WRITE32(ADD32(PC_U32V(g4), 60), 0u);
d13465 3
a13467 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14AD64u, 0x14AD6Cu, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf0,0) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d13486 1
a13486 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 12, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 0), PC_U32V(g2));
d13510 1
a13510 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 13, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 0), PC_U32V(g2));
d13522 1
a13522 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 14, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 4), 0u);
d13534 1
a13534 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 15, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 8), 0u);
d13564 1
a13564 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 16, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 12), PC_U32V(g2));
d13594 1
a13594 1
    if (z.on) { const auto x = PC_U32V(g2); std::memcpy(z.vw + 17, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 16), PC_U32V(g2));
d13600 1
a13600 1
    if (z.on) { const auto x = PC_U32(g17); std::memcpy(z.vw + 18, &x, 4);  } else WRITE32(ADD32(PC_U32V(g3), 20), PC_U32(g17));
d13606 1
a13606 1
    if (z.on) { const auto x = 0u; std::memcpy(z.vw + 19, &x, 4); z.vertices((px21fluxo::r32(rdram, 0x267e14u) >> 15) & 0x7FFu, 1, 0, {0x01, 0x03, 0x05, 0x03, 0x05}); } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d13627 1
a13627 1
    if (z.on) { z.fechar(); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d13660 1
a13660 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 8), PC_U32V(g2));
d13666 1
a13666 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32(g7), 20), PC_U64V(g4));
d13669 1
a13669 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g11));
d13684 1
a13684 1
    if (!z.on) WRITE64(ADD32(PC_U32(g7), 4), PC_U64V(g4));
d13690 1
a13690 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 24), PC_U64V(g3));
d13699 1
a13699 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 4), PC_U32V(g2));
d13702 1
a13702 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 12), PC_U32(g18));
d13723 1
a13723 1
    if (z.on) { z.estado({0x4E}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d13754 3
a13756 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14AED4u, 0x14AEDCu, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d13818 3
a13820 6
    ctx->pc = 0x1CD650u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1CD650u, 0x14AF0Cu, 0x14AF14u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d13853 3
a13855 6
    ctx->pc = 0x1CCF38u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1CCF38u, 0x14AF20u, 0x14AF28u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d14062 1
a14062 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d14107 1
a14107 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d14164 1
a14164 1
    pv0 = _mm_set_ps(1.0f, 0.0f, 0.0f, 0.0f); // BEN10-VF0-V11: constant; guest write ignored.
d14293 1
a14293 1
    if (!z.on) WRITE32(ADD32(PC_U32(g7), 8), PC_U32(g16));
d14299 1
a14299 1
    if (z.on) z.nMat = 6; else WRITE32(ADD32(PC_U32(g7), 12), PC_U32V(g3));
d14311 1
a14311 1
    if (z.on) { z.vetor(0, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 0), PC_VEC(g6));
d14317 1
a14317 1
    if (z.on) { z.vetor(1, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g6));
d14323 1
a14323 1
    if (z.on) { z.vetor(2, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 32), PC_VEC(g6));
d14329 1
a14329 1
    if (z.on) { z.vetor(3, PC_VEC(g6)); } else WRITE128(ADD32(PC_U32V(g4), 48), PC_VEC(g6));
d14479 1
a14479 1
    if (z.on) { z.vetor(4, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32(g7), 80), PC_VEC(g3));
d14635 1
a14635 1
    if (z.on) { z.vetor(5, PC_VEC(g3)); } else WRITE128(ADD32(PC_U32V(g4), 16), PC_VEC(g3));
d14674 1
a14674 1
    if (z.on) { z.matrizes(4, 0, z.nMat, false); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d14705 3
a14707 5
        z.fechar();
    PC_G(g10,10); PC_G(g11,11); PC_GV(g2,2); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
        if (!runtime->dispatchGuestBranch(rdram, ctx, jumpTarget, 0x14B380u, 0x14B388u, PS2Runtime::GuestBranchKind::IndirectCall, "JALR")) { return; }
    PC_LV(g2,2); PC_LV(g3,3); pf0=ctx->f[0]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9]; PC_LIXO(LG(g1,1) LG(g10,10) LG(g11,11) LG(g12,12) LG(g13,13) LG(g14,14) LG(g31,31) LV(g4,4) LV(g5,5) LV(g6,6) LG(g7,7) LG(g8,8) LG(g9,9) LF(pf1,1) LF(pf2,2) LF(pf3,3) LF(pf4,4) LF(pf5,5))
        z.abrir();
d14768 1
a14768 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), 0u);
d14774 1
a14774 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d14777 1
a14777 1
    if (z.on) { z.reg[1] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g8));
d14780 1
a14780 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g19));
d14783 1
a14783 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g18));
d14798 1
a14798 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d14804 1
a14804 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d14813 1
a14813 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d14816 1
a14816 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g7));
d14837 1
a14837 1
    if (z.on) { z.estado({0x42, 0x47}); } else WRITE64(ADD32(PC_U32V(g4), 0), PC_U64V(g2));
d14853 3
a14855 6
    ctx->pc = 0x1196A8u;
    z.fechar();
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    if (!runtime->dispatchGuestBranch(rdram, ctx, 0x1196A8u, 0x14B438u, 0x14B440u, PS2Runtime::GuestBranchKind::DirectCall, "JAL")) { return; }
    PC_L(g1,1); PC_L(g10,10); PC_L(g11,11); PC_L(g12,12); PC_L(g13,13); PC_L(g14,14); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g21,21); PC_L(g22,22); PC_L(g23,23); PC_L(g29,29); PC_LV(g3,3); PC_L(g30,30); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); PC_L(g7,7); PC_L(g8,8); PC_L(g9,9); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf20=ctx->f[20]; pf21=ctx->f[21]; pf22=ctx->f[22]; pf23=ctx->f[23]; pf24=ctx->f[24]; pf25=ctx->f[25]; pf26=ctx->f[26]; pf27=ctx->f[27]; pf28=ctx->f[28]; pf29=ctx->f[29]; pf3=ctx->f[3]; pf4=ctx->f[4]; pf5=ctx->f[5]; pv0=ctx->vu0_vf[0]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    z.abrir();
d14888 1
a14888 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g4), 3), (uint8_t)PC_U32V(g5));
d14912 1
a14912 1
    if (z.on) { z.cadeia = PC_U32(g7); } else WRITE32(ADD32(PC_U32V(g2), 4), PC_U32(g7));
d14927 1
a14927 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g2), 2), (uint8_t)0u);
d14945 1
a14945 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 8), 0u);
d14957 1
a14957 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 12), PC_U32(g16));
d14969 1
a14969 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g3), 16), PC_U32(g9));
d14975 1
a14975 1
    if (z.on) { z.cor0 = PC_U32V(g6); } else WRITE32(ADD32(PC_U32V(g3), 20), PC_U32V(g6));
d14981 1
a14981 1
    if (z.on) { z.cor1 = 0u; } else WRITE32(ADD32(PC_U32V(g3), 24), 0u);
d14999 1
a14999 1
    if (z.on) { z.programa = PC_U32V(g2); } else WRITE32(ADD32(PC_U32V(g3), 28), PC_U32V(g2));
d15017 1
a15017 1
    if (z.on) { z.parte(); } else WRITE16(ADD32(PC_U32V(g2), 0), (uint16_t)PC_U32V(g4));
d15065 1
a15065 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 8), PC_U32(g13));
d15071 1
a15071 1
    if (z.on) { z.reg[0] = PC_U64V(g4); } else WRITE64(ADD32(PC_U32V(g6), 20), PC_U64V(g4));
d15074 1
a15074 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 40), PC_U64(g14));
d15077 1
a15077 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 8), PC_U64(g18));
d15080 1
a15080 1
    if (z.on) { z.reg[1] = PC_U64(g7); } else WRITE64(ADD32(PC_U32V(g3), 16), PC_U64(g7));
d15083 1
a15083 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g3), 24), PC_U64(g19));
d15086 1
a15086 1
    if (z.on) { z.reg[2] = PC_U64(g8); } else WRITE64(ADD32(PC_U32V(g3), 32), PC_U64(g8));
d15101 1
a15101 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g6), 4), PC_U64V(g4));
d15107 1
a15107 1
    if (!z.on) WRITE64(ADD32(PC_U32V(g5), 24), PC_U64V(g3));
d15116 1
a15116 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g6), 4), PC_U32V(g2));
d15119 1
a15119 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g5), 12), PC_U32(g10));
d15140 1
a15140 1
    if (z.on) { z.estado({0x42, 0x47, 0x4E}); } else WRITE64(ADD32(PC_U32V(g3), 0), PC_U64V(g2));
d15166 1
a15166 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g17,17); PC_G(g18,18); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d15191 1
a15191 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g2), 2), (uint8_t)0u);
d15203 1
a15203 1
    if (!z.on) WRITE8(ADD32(PC_U32V(g3), 3), (uint8_t)PC_U32V(g6));
d15209 1
a15209 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 4), PC_U32V(g5));
d15215 1
a15215 1
    if (z.on) { z.programaVu(0u); } else WRITE16(ADD32(PC_U32V(g3), 0), (uint16_t)PC_U32V(g4));
d15233 1
a15233 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 8), 0u);
d15239 1
a15239 1
    if (!z.on) WRITE32(ADD32(PC_U32V(g2), 12), 0u);
d15317 1
a15317 1
    PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); ctx->f[0]=pf0; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d15321 1
a15321 1
    PC_G(g1,1); PC_G(g10,10); PC_G(g11,11); PC_G(g12,12); PC_G(g13,13); PC_G(g14,14); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g21,21); PC_G(g22,22); PC_G(g23,23); PC_G(g29,29); PC_GV(g3,3); PC_G(g30,30); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); PC_G(g7,7); PC_G(g8,8); PC_G(g9,9); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[20]=pf20; ctx->f[21]=pf21; ctx->f[22]=pf22; ctx->f[23]=pf23; ctx->f[24]=pf24; ctx->f[25]=pf25; ctx->f[26]=pf26; ctx->f[27]=pf27; ctx->f[28]=pf28; ctx->f[29]=pf29; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->f[5]=pf5; ctx->vu0_vf[0]=pv0; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;

~sub_00148178_0x148178.cpp 18ad74e0819cc042
=sub_00160D40_0x160d40.cpp 16880
a0 7
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdio>
#include <cstring> // PX21 V80rv
#include "runtime/reescrita/px21_tique_script.h" // PX21 V80rv: tique dos scripts das entidades
#include "runtime/reescrita/px21_lapide_painel.h" // V81x
#include "runtime/reescrita/px21_musica_volta.h" // V81x
#include <cstring>
a1 3
#include <array> // PX21 V80xg
#include <cstdio>
#include <cstring>
d3 1
d5 3
a7 2
#include "runtime/reescrita/px21_chamada.h" // PX21 V80vl
#include "runtime/ee_scheduler.h" // PX21 V80rx: GuestInvocation (repeticao do texto)
d14 1
a15 4
#ifdef PS2_FUNCTION_LOG_TRACKER
#include "ps2_log.h"
#endif
#include "px21_codigo_pc.h" // PX21 V81p: passada do conversor + V81q: ligada
d17 1
a17 1
// Function: sub_00160D40
a18 112
static void px21ilha_0(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) { // V81s: trecho nosso separado pelo conversor
    (void)rdram; (void)ctx; (void)runtime;
}
static bool px21ilha_1(uint8_t* rdram, R5900Context* ctx, PS2Runtime *runtime) { // V81s: trecho nosso separado pelo conversor
    (void)rdram; (void)ctx; (void)runtime;
    { // PX21 V80rv: script de comportamento da entidade ($s0) no tique para o qual foi feito (px21_tique_script.h)
        float dtV80rv; { const uint32_t bits = READ32(0x266CC4u); std::memcpy(&dtV80rv, &bits, 4); }
        { uint32_t args[4]; // V81x: musica de luta que se perdeu na derrota (px21_musica_volta.h)
          if (px21FibrasLigadasV80vi() && px21musica::naHora(rdram, args)) {
              const uint32_t buf = (GPR_U32(ctx, 29) - 0x400u) & ~0xFu; std::memcpy(rdram + (buf & 0x1FFFFFFu), args, sizeof args);
              std::vector<GuestInvocation> chamadas(1); GuestInvocation &inv = chamadas[0]; inv.kind = GuestInvocationKind::HleCall; inv.context.pc = px21musica::kMandar;
              SET_GPR_U32(&inv.context, 4, GPR_U32(ctx, 16)); SET_GPR_U32(&inv.context, 5, buf); SET_GPR_U32(&inv.context, 28, GPR_U32(ctx, 28));
              SET_GPR_U32(&inv.context, 29, (buf - 0x100u) & ~0xFu); SET_GPR_U32(&inv.context, 31, 0u);
              px21chamada::sequencia(rdram, ctx, runtime, chamadas);
          } }
        if (!px21lapide::antes(px21tique::rodar(GPR_U32(ctx, 16), dtV80rv, rdram), rdram, GPR_U32(ctx, 16))) { // V81x: painel espera a lapide // V80ry: rdram (scripts da camera pelo nome)
            ctx->pc = 0x161140u;
            px21tique::espalharQuadro(rdram, GPR_U32(ctx, 16)); // PX21 V80sa: a parte deste quadro do passo do ultimo tique
            px21tique::devolverAjustesOsso(rdram, GPR_U32(ctx, 16)); // PX21 V80sh: ossos ajustados pelo script continuam ajustados
            // PX21 V80sj: pecas/efeitos presos ao osso de outra entidade se grudam de novo neste quadro (mesmas nativas e argumentos
            // do ultimo tique; px21_tique_script.h). Os argumentos vao para a pilha, abaixo do $sp atual; cada chamada roda em sequencia.
            // PX21 V80tf: a trava de regiao (ass_ForceInsideRegion) do ultimo tique tambem roda neste quadro, ANTES das demais
            const bool regiaoV80tf = px21tique::regiaoNoQuadro(GPR_U32(ctx, 16));
            static const std::vector<px21tique::NativaRep> semNativasV80tf;
            const auto *natsV80tf = px21tique::nativasDe(GPR_U32(ctx, 16));
            if (regiaoV80tf || natsV80tf) {
                const auto *nats = natsV80tf ? natsV80tf : &semNativasV80tf;
                std::vector<GuestInvocation> chamadas; chamadas.reserve(nats->size() + 1u);
                const uint32_t base = (GPR_U32(ctx, 29) - 0x400u) & ~0xFu;
                if (regiaoV80tf) { GuestInvocation inv{}; inv.kind = GuestInvocationKind::HleCall; inv.context.pc = 0x168040u;
                    SET_GPR_U32(&inv.context, 4, GPR_U32(ctx, 16)); SET_GPR_U32(&inv.context, 5, 0u);
                    SET_GPR_U32(&inv.context, 28, GPR_U32(ctx, 28));
                    SET_GPR_U32(&inv.context, 29, (base - 0x40u * uint32_t(nats->size()) - 0x100u) & ~0xFu);
                    SET_GPR_U32(&inv.context, 31, 0u); chamadas.push_back(std::move(inv)); }
                for (size_t i = 0; i < nats->size(); ++i) {
                    const uint32_t buf = base - 0x40u * uint32_t(i + 1u);
                    std::memcpy(rdram + (buf & 0x1FFFFFFu), (*nats)[i].args, sizeof (*nats)[i].args);
                    GuestInvocation inv{}; inv.kind = GuestInvocationKind::HleCall;
                    inv.context.pc = (*nats)[i].fn;
                    SET_GPR_U32(&inv.context, 4, GPR_U32(ctx, 16));
                    SET_GPR_U32(&inv.context, 5, buf);
                    SET_GPR_U32(&inv.context, 28, GPR_U32(ctx, 28));
                    SET_GPR_U32(&inv.context, 29, (base - 0x40u * uint32_t(nats->size()) - 0x100u) & ~0xFu);
                    SET_GPR_U32(&inv.context, 31, 0u);
                    chamadas.push_back(std::move(inv));
                }
                // PX21 V80te: depois da ultima, o giro que o script grava como constante volta (fogo do Chama em pe)
                if (!nats->empty()) { const uint32_t entV80te = GPR_U32(ctx, 16);
                    chamadas.back().onComplete = [rdram, entV80te](const R5900Context &, R5900Context &) { px21tique::fixarGiroConstante(rdram, entV80te); }; }
                // PX21 V80zzd (contagem de golpes piscando; registro da partida do usuario de 24/12: 27 faltas, todas no quadro sem tique): aqui havia
                // um "goto label_161140" que pulava a repeticao dos TEXTOS logo abaixo sempre que o personagem tinha regiao de golpe ou nativa de
                // grudar no tique, ou seja, bem na hora de bater. Agora segue para os textos.
                if (px21FibrasLigadasV80vi()) px21chamada::sequencia(rdram, ctx, runtime, chamadas); // PX21 V80vp
                else runtime->eeScheduler().invokeCurrentSequence(std::move(chamadas));
            }
            // PX21 V80rx (etapa 10f): quadro sem tique: os textos que o script desta entidade pediu no ultimo tique sao pedidos de
            // novo pela propria sub_0016D8D0 (sem isso a letra piscava: legendas, menu de pausa). Depois volta em 0x161140.
            if (const auto *textos = px21tique::textosDe(GPR_U32(ctx, 16))) {
                auto &rep = px21tique::g().repetindo; rep = *textos;
                std::vector<GuestInvocation> chamadas; chamadas.reserve(rep.size());
                // PX21 V80sn (usuario 06/12: falas "bugando" com a V80sm; log: as linhas de uma fala usam o MESMO buffer temporario do
                // jogo, 0x01E975E0): cada repeticao recebe a sua propria copia do texto guardado num espaco reservado na pilha (abaixo
                // do $sp atual); nada e escrito na memoria do jogo (antes, V80ry, escrever de volta em a0 apagava o texto do menu ao sair
                // da fase). Todas as repeticoes rodam com a pilha abaixo de todas as copias.
                const uint32_t baseV80sn = (GPR_U32(ctx, 29) - 0x2000u) & ~0xFu;
                const uint32_t spV80sn = (baseV80sn - 0x80u * uint32_t(rep.size()) - 0x100u) & ~0xFu;
                for (size_t i = 0; i < rep.size(); ++i) {
                    GuestInvocation inv{}; inv.kind = GuestInvocationKind::HleCall; // (contexto da thread, nao de interrupcao)
                    inv.context.pc = rep[i].fn; // V80ry: a mesma funcao de texto que o script usou
                    SET_GPR_U32(&inv.context, 4, rep[i].a0);
                    const bool copiaV80sn = rep[i].nStr > 0u;
                    if (copiaV80sn) { const uint32_t buf = baseV80sn - 0x80u * uint32_t(i + 1u);
                        std::memcpy(rdram + (buf & 0x1FFFFFFu), rep[i].str, rep[i].nStr + 1u); SET_GPR_U32(&inv.context, 4, buf); }
                    SET_GPR_U32(&inv.context, 25, px21tique::kMarcaRepeticao | uint32_t(i));
                    SET_GPR_U32(&inv.context, 28, rep[i].gp);
                    // V80ry: a pilha ATUAL do jogo (como uma chamada normal deste ponto; as repeticoes rodam uma depois da outra e a
                    // sub_00160D40 so continua depois delas). Antes (sp 0) cada repeticao reservava 16 KB de pilha de chamada assincrona por
                    // profundidade: com as 3 funcoes de texto a tela de opcoes dentro da fase passou do limite -> "EE invocation stack space
                    // exhausted" e o jogo fechava (teste do usuario 03/12/2026, pausa -> Options dentro da fase).
                    { // PX21 V80sa (teste do usuario 04/12, sem limite: o NUMERO do combo piscava, o rotulo nao): o script formata o numero
                      // num buffer NA PILHA (a0 0x01FFFA90 = $sp do script no tique) e aqui o $sp e mais alto (0x01FFFB50): o buffer ficava
                      // abaixo da pilha e o proprio quadro da funcao de texto o apagava antes de desenhar (4 a 7 de 10 quadros sem o
                      // numero). Texto ate 64 KB abaixo da pilha: a repeticao roda com a pilha abaixo dele (128 bytes de folga).
                      uint32_t spV80sa = GPR_U32(ctx, 29) & ~0xFu; const uint32_t a0V80sa = rep[i].a0 & 0x1FFFFFFu, sp0V80sa = spV80sa & 0x1FFFFFFu;
                      if (a0V80sa < sp0V80sa && a0V80sa + 0x10000u > sp0V80sa && a0V80sa > 0x100000u + 0x80u)
                          spV80sa = (spV80sa & 0xFE000000u) | ((a0V80sa - 0x80u) & ~0xFu);
                      SET_GPR_U32(&inv.context, 29, copiaV80sn ? spV80sn : spV80sa); } // V80sn
                    SET_GPR_U32(&inv.context, 31, 0u);
                    inv.context.f[12] = rep[i].f12; inv.context.f[13] = rep[i].f13;
                    chamadas.push_back(std::move(inv));
                }
                // PX21 V80xg: o estado dos textos (0x220520..0x220547: fonte, escala, CORTE 0x528..0x534, alinhamento) e a cor sao do jogo: os
                // scripts ligam e desligam (a barra do chefe liga o corte nas linhas 364..418, escreve e desliga). Cada repeticao poe o estado
                // guardado do texto dela; sem devolver o de antes, o corte ficava ligado e, acabada a luta, todos os textos saiam cortados ou
                // sumiam. Depois da ultima repeticao volta tudo como estava.
                if (!chamadas.empty()) {
                    std::array<uint8_t, 44> antes; std::memcpy(antes.data(), rdram + 0x220520u, 40); std::memcpy(antes.data() + 40, rdram + 0x26F0B0u, 4);
                    chamadas.back().onComplete = [rdram, antes](const R5900Context &, R5900Context &) {
                        static int avisos = 0;
                        if (std::memcmp(rdram + 0x220528u, antes.data() + 8, 16) != 0 && avisos < 12) { ++avisos; int32_t d[4], v[4]; std::memcpy(d, rdram + 0x220528u, 16); std::memcpy(v, antes.data() + 8, 16);
                            }
                        std::memcpy(rdram + 0x220520u, antes.data(), 40); std::memcpy(rdram + 0x26F0B0u, antes.data() + 40, 4);
                    };
                }
                if (px21FibrasLigadasV80vi()) { px21chamada::sequencia(rdram, ctx, runtime, chamadas); return true; } // PX21 V80vp
                runtime->eeScheduler().invokeCurrentSequence(std::move(chamadas));
            }
            return true;
        }
    }
    return false;
}
d20 1
a20 1
    uint64_t g1 = 0; __m128i g2 = _mm_setzero_si128(); __m128i g3 = _mm_setzero_si128(); __m128i g4 = _mm_setzero_si128(); __m128i g5 = _mm_setzero_si128(); __m128i g6 = _mm_setzero_si128(); uint64_t g16 = 0; uint64_t g17 = 0; uint64_t g18 = 0; uint64_t g19 = 0; uint64_t g20 = 0; uint64_t g29 = 0; uint64_t g31 = 0; float pf0 = 0; float pf1 = 0; float pf2 = 0; float pf3 = 0; float pf4 = 0; __m128 pv1 = _mm_setzero_ps(); __m128 pv2 = _mm_setzero_ps(); __m128 pv3 = _mm_setzero_ps(); __m128 pv4 = _mm_setzero_ps(); __m128 pv5 = _mm_setzero_ps(); __m128 pv6 = _mm_setzero_ps(); __m128 pv7 = _mm_setzero_ps(); __m128 pv8 = _mm_setzero_ps(); __m128 pv9 = _mm_setzero_ps(); __m128 pv10 = _mm_setzero_ps(); __m128 pv11 = _mm_setzero_ps(); __m128 pv12 = _mm_setzero_ps(); bool px21c = false;
d40 1
a40 1
            px21RetomadaPerdidaV80vp(ctx->pc, 0x00160D40u); // PX21 V80vt: retorno de chamada nao e mais retomavel
a60 1
    px21tique::paredeInicio(rdram, PC_U32(g16)); // PX21 V80zzd
d293 1
a293 1
    PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g29,29); PC_GV(g3,3); PC_GV(g6,6); ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9; return;
d505 1
a505 1
    do { uint32_t _value = static_cast<uint32_t>(PC_U32V(g6));  FAST_WRITE32(0x26EF20u, _value); } while (0);
d537 1
a537 1
    do { uint32_t _value = static_cast<uint32_t>(0u);  FAST_WRITE32(0x220510u, _value); } while (0);
d551 1
a551 1
    do { uint32_t _value = static_cast<uint32_t>(PC_U32V(g6));  FAST_WRITE32(0x26EF20u, _value); } while (0);
a561 2
    px21tique::paredeMeio(rdram, PC_U32(g16)); // PX21 V80zzd
    px21tique::foraNoComeco(rdram, PC_U32(g16)); // PX21 V80xi: o que outro roteiro escreveu na posicao desde a ultima atualizacao
a590 2
            // PX21 V80sh: guarda a lista de ajustes de osso do ultimo tique antes de zerar (devolvida abaixo se o script nao rodar)
            px21tique::guardarAjustesOsso(PC_U32(g16), PC_U32V(g3), READ32(ADD32(PC_U32V(g3), 2668)));
a638 2
    // PX21 V80rv (11a): a avaliacao de gatilhos (sub_00163DE0) roda em todo quadro; so os gatilhos por contagem de quadros descontam nos
    // tiques (la dentro). (10a pulava a avaliacao inteira fora dos tiques: o gatilho do topo do pulo se perdia.)
a650 1
    ctx->pc = 0x16113Cu;
a652 12
    PC_G(g1,1); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    px21ilha_0(rdram, ctx, runtime);
    PC_L(g1,1); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g29,29); PC_LV(g3,3); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf3=ctx->f[3]; pf4=ctx->f[4]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    PC_G(g1,1); PC_G(g16,16); PC_G(g17,17); PC_G(g18,18); PC_G(g19,19); PC_GV(g2,2); PC_G(g20,20); PC_G(g29,29); PC_GV(g3,3); PC_G(g31,31); PC_GV(g4,4); PC_GV(g5,5); PC_GV(g6,6); ctx->f[0]=pf0; ctx->f[1]=pf1; ctx->f[2]=pf2; ctx->f[3]=pf3; ctx->f[4]=pf4; ctx->vu0_vf[1]=pv1; ctx->vu0_vf[10]=pv10; ctx->vu0_vf[11]=pv11; ctx->vu0_vf[12]=pv12; ctx->vu0_vf[2]=pv2; ctx->vu0_vf[3]=pv3; ctx->vu0_vf[4]=pv4; ctx->vu0_vf[5]=pv5; ctx->vu0_vf[6]=pv6; ctx->vu0_vf[7]=pv7; ctx->vu0_vf[8]=pv8; ctx->vu0_vf[9]=pv9;
    px21c = px21ilha_1(rdram, ctx, runtime);
    PC_L(g1,1); PC_L(g16,16); PC_L(g17,17); PC_L(g18,18); PC_L(g19,19); PC_LV(g2,2); PC_L(g20,20); PC_L(g29,29); PC_LV(g3,3); PC_L(g31,31); PC_LV(g4,4); PC_LV(g5,5); PC_LV(g6,6); pf0=ctx->f[0]; pf1=ctx->f[1]; pf2=ctx->f[2]; pf3=ctx->f[3]; pf4=ctx->f[4]; pv1=ctx->vu0_vf[1]; pv10=ctx->vu0_vf[10]; pv11=ctx->vu0_vf[11]; pv12=ctx->vu0_vf[12]; pv2=ctx->vu0_vf[2]; pv3=ctx->vu0_vf[3]; pv4=ctx->vu0_vf[4]; pv5=ctx->vu0_vf[5]; pv6=ctx->vu0_vf[6]; pv7=ctx->vu0_vf[7]; pv8=ctx->vu0_vf[8]; pv9=ctx->vu0_vf[9];
    if (px21c) goto label_161140; 
    // V80rv (3a): as contas do script feitas pelo dt (ex.: a gravidade do pulo) veem o tempo do TIQUE inteiro (dt do quadro x pedidas /
    // usadas), nao so o do quadro; restaurado depois da chamada (fisica e animacoes do quadro seguem com o dt do quadro).
    px21tique::paredeAntes(rdram, PC_U32(g16)); // PX21 V80zzd: a parede e conferida desde o tique anterior
    px21tique::espalharAntes(rdram, PC_U32(g16)); // PX21 V80sa: posicao antes do script do tique (o resto do tique anterior entra)
    px21tique::aplicarDtTique(rdram); // V80rv (4a): o script pode rodar DEPOIS deste retorno (despachante); o dt volta so em label_161140
a656 3
    px21tique::paredeDepois(rdram, PC_U32(g16)); // PX21 V80zzd (antes de esquecer qual roteiro rodou)
    px21tique::restaurarDtTique(rdram); // V80rv (4a): volta do script (chamada direta ou pelo despachante)
    px21tique::espalharDepois(rdram, PC_U32(g16)); // PX21 V80sa: o passo do script no tique vira passo pelo tempo (px21_tique_script.h)
a702 1
    px21tique::espalharDesloc(rdram, PC_U32(g16)); // PX21 V80sa (3a): deslocamento so do tique (bola) espalhado pelo tempo
a739 1
    px21tique::foraNoFim(rdram, PC_U32(g16)); // PX21 V80xi

~sub_00160D40_0x160d40.cpp e2502ccd9991f225
