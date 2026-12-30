#pragma once
#include "runtime/geometry/GeometryProgram.h"
#include <cstdint>
#include <utility>

namespace b10or::geometry {
// Native continuation ownership and admission. PX21 V63: o programa direto
// (GeometryDirect.h) e o unico executor da VU1; a admissao guarda so enderecos
// (proximo par, desvio esperando o delay slot, bit E) e o banco fixado pelo job.
// O catalogo de rotinas ligadas por endereco (LinkedEntry) foi removido.
class GeometryAdmission {
    enum class Branch : std::uint8_t { None, AfterDelay };
    GeometryProgramHandle bank;
    std::uint32_t next = 0, delayed = 0;
    Branch branch = Branch::None;
    std::uint64_t deadline = 0;
    bool finishing = false, done = false;

public:
    void reset() noexcept {
        bank.reset();next=delayed=0;branch=Branch::None;
        deadline=0;finishing=done=false;
    }
    void begin(const GeometryProgramHandle& program,bool resume,std::uint32_t entry,
               std::uint64_t date,std::uint32_t budget) {
        // Continue mantem o proximo par e o desvio pendente da suspensao.
        bank=program;
        if(!resume){next=entry&16383u;delayed=0;branch=Branch::None;finishing=false;}
        deadline=date+budget;done=false;
    }
    const GeometryProgramHandle& program() const noexcept {return bank;}
    std::uint32_t address() const noexcept {return next;}
    std::uint32_t branchAddress() const noexcept {return branch==Branch::None?0u:delayed;}
    unsigned branchDelay() const noexcept {return 0u;}
    bool branchPending() const noexcept {return branch!=Branch::None;}
    bool finishingAfterPair() const noexcept {return finishing;}
    bool finished() const noexcept {return done;}
    std::uint64_t limit() const noexcept {return deadline;}
    bool admitsValues() const noexcept {return branch==Branch::None && !finishing && !done;}

    // Pontes nativas (loops/GeometryLoopBridge_*.cpp): saida do laco gerada.
    void afterValuesAt(std::uint32_t address,bool end=false) noexcept {
        next=address&16383u;done=end;
    }
    void complete() noexcept {finishing=false;}
    // PX21 V58: o programa direto devolve o controle neste ponto (proximo par,
    // desvio ja emitido esperando o delay slot, bit E).
    void directPosition(std::uint32_t address,std::int32_t delayedAddress,bool finishingAfter,bool finished) noexcept {
        next=address&16383u;
        if(delayedAddress>=0){delayed=std::uint32_t(delayedAddress)&16383u;branch=Branch::AfterDelay;}
        else {delayed=0;branch=Branch::None;}
        finishing=finishingAfter;done=finished;
    }
};
}
