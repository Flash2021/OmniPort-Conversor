#pragma once
// PX21 V80de: organizacao do topo da RAM do EE (32 MB).
// PX21_TOPO_LIVRE_V80DE=0: como antes da V80dc - pool do CMemoryManager de 20 MB, heap do jogo ate
// 0x01F00000 e as areas do port no topo (RPC 0x01F00000/0x01F10000, TLS 0x01F20000, modo de boot 0x01F30000, pilhas
// de callback de 0x02000000 para baixo).
// Padrao desde a V80dh (ou =1): como no PS2 - as areas do port vao para a regiao baixa (0x00080000..0x000F1000, abaixo
// do jogo, que carrega em 0x00100000), o heap do jogo vai ate 0x01FE0000 (a pilha principal comeca em 0x01FF0000 e
// desce) e o pool volta ao tamanho original que o jogo pede (21 MB). Antes de usar, a regiao baixa e conferida (zeros).
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdint>
#include <cstdio>
#include <cstdlib>

namespace px21v80de {
inline uint32_t heapLimite() {
    // V80df: com o topo livre, ate a pilha principal (ultimos 64 KiB, como no PS2; ver SetupThread)
    return 0x01FF0000u ;
}
inline uint32_t rpcPacketBase() { return 0x000C0000u ; } // 64 KiB
inline uint32_t rpcServerBase() { return 0x000D0000u ; } // 64 KiB
inline uint32_t tlsBase() { return 0x000E0000u ; }       // 64 KiB
inline uint32_t bootModeBase() { return 0x000F0000u ; }  // 4 KiB
inline uint32_t callbackPilhasPiso() { return 0x00080000u; }                       // so com o topo livre
inline uint32_t callbackPilhasTopo() { return 0x000C0000u; }                       // 256 KiB = 16 pilhas de 16 KiB
// Confere uma vez que a regiao baixa esta zerada (nada do jogo/kernel ali) e avisa no log.
inline void conferirRegiaoBaixa(const uint8_t *rdram) {
    static bool feito = false;
    if (feito || !rdram ) return;
    feito = true;
    uint32_t naoZero = 0, primeiro = 0;
    for (uint32_t a = 0x00080000u; a < 0x00100000u; ++a)
        if (rdram[a]) { if (!naoZero) primeiro = a; ++naoZero; }
    if (naoZero) std::fprintf(stderr, "[PX21-MEM-V80de] AVISO: regiao baixa 0x80000..0x100000 tinha %u bytes nao zero (primeiro em %08x)\n", naoZero, primeiro);
}
} // namespace px21v80de
