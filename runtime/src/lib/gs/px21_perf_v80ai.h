// PX21 V80ai: tempo gasto em cada etapa do GS nativo (ns e chamadas). Definido em
// px21_renderizador.cpp; o GeometryProcessor tira a diferenca antes/depois de cada job da VU1.
#pragma once
#include <cstdint>

struct Px21PerfV80ai {
    std::uint64_t submitNs = 0, prims = 0, fastPrims = 0;
    std::uint64_t downloadNs = 0, downloadN = 0, decodeNs = 0, decodeN = 0, uploadNs = 0, uploadN = 0;
    std::uint64_t gpuNs = 0, gpuN = 0, targetSrcNs = 0, targetSrcN = 0, markNs = 0, markN = 0;
};
extern Px21PerfV80ai g_px21PerfV80ai;

// PX21 V80aj: linhas de detalhe restantes (motivo de cada decodificacao/descida/marcacao). O
// GeometryProcessor liga nos 2 primeiros jobs da rotina do clarao (familia 4, entrada 0x370).
extern int g_px21DetailV80aj;
