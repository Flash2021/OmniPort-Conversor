#pragma once
// PX21 V58: execucao direta da VU1. Cada familia de microprograma vira um
// programa C++ gerado (compiled/GeometryDirect<F>.cpp) em que todas as esperas
// do pipeline foram calculadas na geracao (vu1_gerador/gerador.py). Os
// registradores ficam no Frame; o GeometryContext so e escrito na saida, no
// mesmo formato (valores, datas pendentes, historicos MAC/clip, admissao) que
// o motor por regioes teria naquele ponto.
// PX21 V59: nos inicios de laco que o motor atual executa em lote (pontes
// nativas e percurso de cabecalhos), o programa direto sai com Status::Hook;
// o motor atual roda o laco e o runner, chamado com kResumeEntry, procura o
// bloco cujo estado de entrada e o estado atual do contexto e continua dali.
// PX21 V61: o proprio bloco gerado chama a ponte nativa no gancho (sem sair do
// programa direto e sem o laco do motor atual). Recusa: o bloco continua esta
// volta. Laco executado: o bloco devolve kRebind e runBlocks procura o bloco do
// novo estado do contexto (mesma busca da V59) e segue no mesmo trampolim. So
// sem bloco para esse estado o controle volta ao motor atual (Status::Hook).
// Excecao: 0x2078 da familia 5 (varredura/percurso de cabecalhos) continua
// pelo caminho da V59. PX21_VU1_BRIDGE_V61=0 volta ao caminho da V59.
// PX21 V62: suspensao e Continue sem o motor atual (SuspendV62, abaixo), 0x2078
// inline no programa direto e retornos de BAL/JALR como destinos de JR.
// PX21 V63: o programa direto e o unico executor da VU1. O motor por regioes, o
// catalogo de rotinas, o caminho da V59 (kResumeEntry) e as chaves de volta
// (PX21_VU1_DIRECT_V58, PX21_VU1_BRIDGE_V61, PX21_VU1_WALK_V62) foram removidos.
// JR para destino desconhecido, Continue sem Frame guardado e estado sem bloco
// depois de uma ponte viram falha do job (GeometryProcessor), com o estado salvo.
#include "geometry/GeometryContext.h"
#include <algorithm>
#include <bit>
#include <cstddef>
#include <cstdint>

namespace b10or::geometry::direct {

enum class Status : std::uint8_t {NotHandled, Finished, Bail, Fault, Hook};
struct Result {Status status=Status::NotHandled; std::uint8_t reason=0; std::uint32_t reporter=0;};

// Item pendente numa saida: kind 0 = lane de vetor (a=reg,b=lane), 1 = inteiro
// (a=reg,b=escrita com atraso>1), 2 = MAC (a=slot,b=maduro), 3 = clip.
struct ExitItem {std::uint8_t kind,a,b; std::int16_t off;};
struct ExitDesc {
    const ExitItem* items; std::uint16_t count;
    std::int8_t q;                  // -1 nenhum Q pendente; >=0 offset da data
    std::uint8_t bi, finishing, done;
    Status status; std::uint8_t reason; // 0 limite, 1 JR desconhecido, 2 XGKICK, 3 gancho
    std::uint16_t reporter;
};

struct Frame {
    alignas(16) math::Vector V[32];
    alignas(16) math::Vector VV[32];
    math::Vector ACC;
    std::int32_t I[16], IV[16];
    std::uint32_t IMM, Q, QN, MC, CC, CH, MP[4], CP[8];
    std::uint32_t skipHook=0xFFFFFFFFu; // V59: gancho ja recusado neste pc
    std::uint32_t hookPc=0;             // V61: pc do gancho cuja ponte rodou

    void load(GeometryContext& c) noexcept {
        for(unsigned r=0;r<32;++r){V[r]=c.vectors[r];VV[r]=c.visibleVectors[r];}
        ACC=c.accumulator;
        for(unsigned n=0;n<16;++n){I[n]=c.integers[n].value;IV[n]=c.integers[n].visible;}
        I[0]=IV[0]=0;
        IMM=c.immediate;Q=c.q;QN=c.qNext;
        MC=c.mac.read(c.date);CC=c.clip.read(c.date);CH=c.clipHistory;
        for(auto& m:MP)m=0;
        for(auto& m:CP)m=0;
    }

    // Escreve o estado deste ponto no GeometryContext. base = data a que os
    // offsets se referem; date = c.date resultante; pc/delayed = admissao.
    Result exit(GeometryContext& c,const ExitDesc& e,std::uint64_t base,std::uint64_t date,
                std::uint32_t pc,std::int32_t delayed) {
        c.date=date;
        for(unsigned r=1;r<32;++r){c.vectors[r]=V[r];c.visibleVectors[r]=VV[r];}
        c.accumulator=ACC;c.immediate=IMM;
        for(unsigned n=1;n<16;++n){c.integers[n].value=I[n];c.integers[n].visible=IV[n];}
        std::uint64_t latest=c.latestVectorDate;
        std::uint32_t mask=0;
        std::uint32_t macFirst=MC,clipFirst=CC;
        for(unsigned i=0;i<e.count;++i){
            const auto& it=e.items[i];
            if(it.kind==0){
                const auto at=base+std::uint64_t(it.off);
                c.vectorDates[it.a][it.b]=at;latest=std::max(latest,at);
            } else if(it.kind==1){
                c.integers[it.a].available=base+std::uint64_t(it.off);
                if(it.b)mask|=1u<<it.a;
            } else if(it.kind==2 && it.b)macFirst=MP[it.a];
            else if(it.kind==3 && it.b)clipFirst=CP[it.a];
        }
        c.latestVectorDate=latest;c.pendingIntegerMask=mask;
        c.q=Q;c.qNext=QN;c.qDate=e.q<0?0u:base+std::uint64_t(e.q);
        // Historicos: versao madura ainda nao lida vira o valor consolidado
        // (qualquer leitura a partir desta data devolve o mesmo valor).
        c.mac.reset(macFirst);c.clip.reset(clipFirst);
        for(unsigned i=0;i<e.count;++i){
            const auto& it=e.items[i];
            if(it.kind==2 && !it.b)(void)c.mac.publish(MP[it.a],base+std::uint64_t(it.off)-4u,4);
            else if(it.kind==3 && !it.b)(void)c.clip.publish(CP[it.a],base+std::uint64_t(it.off)-4u,4);
        }
        c.clipHistory=CH;
        c.branchInput=e.bi;
        c.admission.directPosition(pc,delayed,e.finishing!=0,e.done!=0);
        return {e.status,e.reason,e.reporter};
    }
};

constexpr std::uint32_t kExit=0xFFFFFFFFu;
constexpr std::uint32_t kRebind=0xFFFFFFFEu; // V61: a ponte rodou; achar o proximo bloco pelo estado
using Block=std::uint32_t(*)(Frame&,GeometryContext&,std::uint64_t&,Result&);

// Estado de entrada de um bloco: itens na ordem canonica (vetores por
// registrador/lane, inteiros, MAC e clip pendentes); q -1 nenhum, -2 maduro.
struct ResumeDesc {
    std::uint16_t pc; std::uint8_t bi; std::int8_t q;
    std::uint8_t macMature, clipMature, vectors, integers, macs, clips;
    std::uint16_t block; const ExitItem* items;
};
// V61: trampolim comum (entrada normal, Continue e kRebind depois da ponte).
Result runBlocks(Frame& F,GeometryContext& c,std::uint64_t date,const Block* blocks,
                 std::uint32_t block,const ResumeDesc* table,std::size_t count);

// PX21 V62: suspensao sem o motor atual. O limite de ciclos e conferido no
// inicio de cada bloco B (data do primeiro par) e no cabecalho do XGKICK. Ao
// suspender, o estado vai para o contexto (como antes) e o Frame, o bloco e a
// data base ficam guardados aqui; o Continue (entrada kSuspendEntry) retoma o
// mesmo bloco na mesma base, exatamente como o motor atual continuaria dali.
// Um bloco que comeca antes do limite roda inteiro: o job pode suspender alguns
// pares depois do motor atual (so muda o ponto da suspensao, nao os valores).
// Existe um unico GeometryProcessor; o acesso e serializado por ele.
constexpr std::uint32_t kSuspendEntry=0x20000u;
struct SuspendV62 {
    bool valid=false; unsigned family=0; std::uint32_t block=0;
    std::uint64_t base=0,date=0;
    Frame F;
    std::uint64_t saved=0,resumed=0,misses=0;
};
SuspendV62& suspendV62() noexcept;
inline void saveSuspendV62(const Frame& F,const GeometryContext& c,unsigned family,std::uint32_t block,
                           std::uint64_t base,std::uint64_t date) noexcept {
    auto& s=suspendV62();
    // Falha de pacote: o processador trata como falha (nao ha Continue).
    if(c.failed || c.packets.fault()){s.valid=false;return;}
    s.valid=true;s.family=family;s.block=block;s.base=base;s.date=date;s.F=F;++s.saved;
}
using Runner=Result(*)(GeometryContext&,std::uint32_t,unsigned);

// Imagem do microprograma de uma familia: o banco carregado so usa o programa
// direto se a memoria de codigo da VU1 for identica a imagem inteira.
struct FamilyImage {unsigned family; const std::uint64_t* words; std::uint32_t pairs; Runner run;};
extern const FamilyImage kFamily3,kFamily4,kFamily5,kFamily7,kFamily8;
// PX21 V65: microprogramas da VU0 (compiled/Vu0Direct<F>.cpp, F = 50 + imagem);
// usados so por vu/Vu0DirectV65.cpp.
extern const FamilyImage kVu0Family55;
Runner detectV58(const std::uint8_t* bytes,std::size_t size,unsigned& family) noexcept;

} // namespace b10or::geometry::direct
