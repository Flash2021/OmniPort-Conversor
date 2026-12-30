#ifndef PS2_VU1_H
#define PS2_VU1_H

#include <array>
#include <cstdint>


struct VU1State
{
    float vf[32][4];
    int32_t vi[16];
    float acc[4];
    float q;
    float p;
    float i;
    uint32_t r;
    uint32_t pc;
    uint32_t mac;
    uint32_t clip;
    uint32_t status;
    uint64_t cycles;
    bool ebit;
    bool haltAfterDelaySlot;
    bool dBitEnabled;
    bool tBitEnabled;
    bool stoppedByD;
    bool stoppedByT;
    uint32_t top;  // VIF TOP visible to XTOP
    uint32_t itop; // VIF ITOP visible to XITOP

    bool branchPending;
    uint32_t branchTarget;
    uint32_t branchDelay;
};

// PX21 V80oy (etapas 8/17, limpeza): a classe VU1Interpreter (interpretador da VU1/VU0, ps2_vu1_core/upper/lower.cpp) saiu
// do build; o original esta em PX21_DOCUMENTACAO_V46_FIX4/removidos_8i/vu0/. Fica so o VU1State, usado pelas folhas nativas
// do skinning da VU0 (NativeSkinningV37.h).

#endif
