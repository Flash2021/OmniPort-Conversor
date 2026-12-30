// PX21 V80tb (diagnostico das piscadas dos efeitos): total de particulas desenhadas, contado no desenho (ps2_vif1_interpreter.cpp) e
// lido uma vez por quadro em px21_particulas_tempo.h. Separado do px21_particulas_f7.h para os dois poderem ser incluidos sem conflito.
#pragma once
#include <atomic>
#include <cstdint>
namespace px21particulas {
inline std::atomic<uint64_t> &desenhadas() { static std::atomic<uint64_t> n{0}; return n; }
}
