#pragma once

#include "runtime/geometry/GeometryJob.h"

#include <array>
#include <memory>

namespace b10or::geometry {
// PX21 V58: programa direto da familia reconhecida neste banco (ou nenhum).
struct GeometryContext;
namespace direct { struct Result; }
using DirectRunnerV58 = direct::Result (*)(GeometryContext&, std::uint32_t, unsigned);

// PX21 V63: o banco de 16 KiB da VU1 vira so o programa direto da familia cujo
// microprograma inteiro e identico ao banco (GeometryDirect.h, detectV58). O
// catalogo de rotinas por endereco foi removido; um banco desconhecido nao tem
// executor e o job que o usa falha (GeometryProcessor), com o estado salvo.
class GeometryProgram {
public:
    GeometryProgram()=default;
    GeometryProgram(const GeometryProgram&)=delete;
    GeometryProgram& operator=(const GeometryProgram&)=delete;
    GeometryProgram(GeometryProgram&&)=delete;
    GeometryProgram& operator=(GeometryProgram&&)=delete;
    std::uint64_t generation() const noexcept { return revision; }
    DirectRunnerV58 directRunner() const noexcept { return directV58; }
    unsigned directFamily() const noexcept { return directFamilyV58; }
private:
    std::uint64_t revision = 0;
    DirectRunnerV58 directV58 = nullptr;
    unsigned directFamilyV58 = 0;
};

using GeometryProgramHandle = std::shared_ptr<const GeometryProgram>;

// PX21 V80oy: GeometryPrograms (reconhecimento dos bancos da VU1) saiu com a casca do despachante (removidos_8i/vu0/).

} // namespace b10or::geometry
