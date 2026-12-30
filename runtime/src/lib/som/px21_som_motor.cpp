// PX21 V80tj (etapa 11, parte 3): motor de vozes nativo. Ver px21_som_motor.h.
// Regras de som portadas de ps2xIOP/src/emulator/core/iop_spu2.cpp (V49 vozes/ADSR/loops, V49b reverb,
// ruído e PMON, V80aw EVOL/AVOL/BVOL sem rampa, V80u AVOL máximo até ser escrito), sem registradores.
#include "runtime/som/px21_som_motor.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <new>

namespace px21som
{
    namespace
    {
        constexpr int32_t kFiltro0[5] = {0, 60, 115, 98, 122};
        constexpr int32_t kFiltro1[5] = {0, 0, -52, -55, -60};

        inline int32_t limitar16(int32_t v) noexcept { return std::clamp(v, -32768, 32767); }

        // Passo de envelope/varredura da SPU2 (mesma conta da V49).
        inline void passo(int32_t &nivel, uint32_t &contador, bool exponencial, bool descendo, int shift, int degrau) noexcept
        {
            uint32_t ciclos = 1u << std::max(0, shift - 11);
            int32_t delta = degrau * (1 << std::max(0, 11 - shift));
            if (exponencial && !descendo && nivel > 0x6000)
                ciclos <<= 2u;
            if (exponencial && descendo)
                delta = (delta * nivel) >> 15;
            if (++contador >= ciclos)
            {
                contador = 0;
                nivel = std::clamp(nivel + delta, 0, 0x7FFF);
            }
        }

        // EVOL/AVOL/BVOL: volume simples de 16 bits com sinal (V80aw).
        inline int32_t volumeSimples(uint16_t v) noexcept { return int32_t(int16_t(v)); }
    }

    uint16_t *Motor::reservar()
    {
        auto *p = static_cast<uint16_t *>(std::calloc(kPalavras, sizeof(uint16_t)));
        if (!p) throw std::bad_alloc();
        return p;
    }
    Motor::Motor() : m_ram(reservar()) {}

    void Motor::reiniciar()
    {
        m_ram.reset(reservar()); // V80zzg: zerar a reserva inteira ocuparia tudo; quem chama (Alasd::init) ja esta com a trava do som
        m_cores = {};
        m_contas = {};
    }

    void Motor::escreverRam(uint32_t endereco, const uint8_t *dados, uint32_t bytes)
    {
        if (!dados)
            return;
        const uint32_t palavras = bytes / 2u;
        for (uint32_t i = 0; i < palavras; ++i)
            m_ram[(endereco + i) & kMascara] = uint16_t(dados[i * 2u] | (uint16_t(dados[i * 2u + 1u]) << 8u));
    }

    void Motor::lerRam(uint32_t endereco, uint8_t *dados, uint32_t bytes) const
    {
        if (!dados)
            return;
        const uint32_t palavras = bytes / 2u;
        for (uint32_t i = 0; i < palavras; ++i)
        {
            const uint16_t w = m_ram[(endereco + i) & kMascara];
            dados[i * 2u] = uint8_t(w);
            dados[i * 2u + 1u] = uint8_t(w >> 8u);
        }
    }

    void Motor::vozParam(unsigned core, unsigned voz, ParamVoz p, uint16_t valor) noexcept
    {
        if (voz >= 24u)
            return;
        Voz &v = m_cores[core & 1u].vozes[voz];
        switch (p)
        {
        case ParamVoz::VolL: v.vol[0] = valor; break;
        case ParamVoz::VolR: v.vol[1] = valor; break;
        case ParamVoz::Pitch: v.pitch = valor; break;
        case ParamVoz::Adsr1: v.adsr1 = valor; break;
        case ParamVoz::Adsr2: v.adsr2 = valor; break;
        }
    }

    uint16_t Motor::vozParamLido(unsigned core, unsigned voz, ParamVoz p) const noexcept
    {
        if (voz >= 24u)
            return 0;
        const Voz &v = m_cores[core & 1u].vozes[voz];
        switch (p)
        {
        case ParamVoz::VolL: return v.vol[0];
        case ParamVoz::VolR: return v.vol[1];
        case ParamVoz::Pitch: return v.pitch;
        case ParamVoz::Adsr1: return v.adsr1;
        case ParamVoz::Adsr2: return v.adsr2;
        }
        return 0;
    }

    void Motor::vozInicio(unsigned core, unsigned voz, uint32_t ssa) noexcept
    {
        if (voz < 24u)
            m_cores[core & 1u].vozes[voz].ssa = ssa & kMascara;
    }

    void Motor::vozLoop(unsigned core, unsigned voz, uint32_t lsa) noexcept
    {
        if (voz >= 24u)
            return;
        Voz &v = m_cores[core & 1u].vozes[voz];
        v.lsa = lsa & kMascara;
        v.lsaEscrito = true;
        v.lsaFixo = true;
    }

    void Motor::ligar(unsigned core, uint32_t mascara) noexcept
    {
        Core &c = m_cores[core & 1u];
        for (unsigned i = 0; i < 24u; ++i)
        {
            if (!(mascara & (1u << i)))
                continue;
            Voz &v = c.vozes[i];
            v.nax = v.ssa;
            v.lsaFixo = v.lsaEscrito;
            v.lsaEscrito = false;
            if (!v.lsaFixo)
                v.lsa = v.nax;
            v.ant1 = v.ant2 = 0;
            v.historico.fill(0);
            v.contadorPitch = 0;
            v.fase = Fase::Ataque;
            v.envelope = {};
            c.endx &= ~(1u << i);
            decodificar(v);
            
        }
    }

    void Motor::desligar(unsigned core, uint32_t mascara) noexcept
    {
        Core &c = m_cores[core & 1u];
        for (unsigned i = 0; i < 24u; ++i)
        {
            if (!(mascara & (1u << i)))
                continue;
            Voz &v = c.vozes[i];
            if (v.fase != Fase::Desligada)
            {
                v.fase = Fase::Liberacao;
                v.envelope.contador = 0;
            }
        }
    }

    uint16_t Motor::envx(unsigned core, unsigned voz) const noexcept
    {
        return voz < 24u ? uint16_t(m_cores[core & 1u].vozes[voz].envelope.nivel) : 0u;
    }

    uint16_t Motor::volx(unsigned core, unsigned voz, unsigned lado) const noexcept
    {
        if (voz >= 24u)
            return 0;
        const Voz &v = m_cores[core & 1u].vozes[voz];
        return uint16_t(volumeDe(v.volume[lado & 1u], v.vol[lado & 1u]));
    }

    uint32_t Motor::nax(unsigned core, unsigned voz) const noexcept
    {
        return voz < 24u ? m_cores[core & 1u].vozes[voz].nax : 0u;
    }

    void Motor::coreParam(unsigned core, ParamCore p, uint32_t valor) noexcept
    {
        Core &c = m_cores[core & 1u];
        const uint16_t v16 = uint16_t(valor);
        const uint32_t m24 = valor & 0xFFFFFFu;
        switch (p)
        {
        case ParamCore::Mmix: c.mmix = v16; break;
        case ParamCore::Attr: c.attr = v16; break;
        case ParamCore::MvolL: c.mvol[0] = v16; break;
        case ParamCore::MvolR: c.mvol[1] = v16; break;
        case ParamCore::EvolL: c.evol[0] = v16; break;
        case ParamCore::EvolR: c.evol[1] = v16; break;
        case ParamCore::AvolL: c.avol[0] = v16; c.avolEscrito = true; break;
        case ParamCore::AvolR: c.avol[1] = v16; c.avolEscrito = true; break;
        case ParamCore::BvolL: c.bvol[0] = v16; break;
        case ParamCore::BvolR: c.bvol[1] = v16; break;
        case ParamCore::Pmon: c.pmon = m24; break;
        case ParamCore::Non: c.non = m24; break;
        case ParamCore::VmixL: c.vmixL = m24; break;
        case ParamCore::VmixR: c.vmixR = m24; break;
        case ParamCore::VmixEL: c.vmixEL = m24; break;
        case ParamCore::VmixER: c.vmixER = m24; break;
        }
    }

    uint32_t Motor::coreParamLido(unsigned core, ParamCore p) const noexcept
    {
        const Core &c = m_cores[core & 1u];
        switch (p)
        {
        case ParamCore::Mmix: return c.mmix;
        case ParamCore::Attr: return c.attr;
        case ParamCore::MvolL: return c.mvol[0];
        case ParamCore::MvolR: return c.mvol[1];
        case ParamCore::EvolL: return c.evol[0];
        case ParamCore::EvolR: return c.evol[1];
        case ParamCore::AvolL: return c.avol[0];
        case ParamCore::AvolR: return c.avol[1];
        case ParamCore::BvolL: return c.bvol[0];
        case ParamCore::BvolR: return c.bvol[1];
        case ParamCore::Pmon: return c.pmon;
        case ParamCore::Non: return c.non;
        case ParamCore::VmixL: return c.vmixL;
        case ParamCore::VmixR: return c.vmixR;
        case ParamCore::VmixEL: return c.vmixEL;
        case ParamCore::VmixER: return c.vmixER;
        }
        return 0;
    }

    void Motor::reverbInicio(unsigned core, uint32_t esa) noexcept { m_cores[core & 1u].esa = esa & kMascara; }
    void Motor::reverbFim(unsigned core, uint32_t eea) noexcept { m_cores[core & 1u].eea = (eea | 0xFFFFu) & kMascara; }
    void Motor::reverbEndereco(unsigned core, unsigned indice, uint32_t valor) noexcept
    {
        if (indice < 22u)
            m_cores[core & 1u].rvEnd[indice] = valor & kMascara;
    }
    void Motor::reverbCoef(unsigned core, unsigned indice, int16_t valor) noexcept
    {
        if (indice < 10u)
            m_cores[core & 1u].rvCoef[indice] = valor;
    }

    void Motor::decodificar(Voz &v) noexcept
    {
        const uint16_t cabecalho = m_ram[v.nax & kMascara];
        const int shift = cabecalho & 0xF;
        const unsigned filtro = std::min<unsigned>((cabecalho >> 4u) & 7u, 4u);
        v.flags = uint8_t(cabecalho >> 8u);
        if ((v.flags & 4u) && !v.lsaFixo)
            v.lsa = v.nax;
        const int shiftEfetivo = shift > 12 ? 9 : shift;
        for (unsigned i = 0; i < 28u; ++i)
        {
            const uint16_t palavra = m_ram[(v.nax + 1u + i / 4u) & kMascara];
            const int32_t nibble = (palavra >> ((i & 3u) * 4u)) & 0xF;
            const int32_t amostra = int32_t(int16_t(uint16_t(nibble << 12))) >> shiftEfetivo;
            const int32_t valor = limitar16(amostra + ((v.ant1 * kFiltro0[filtro] + v.ant2 * kFiltro1[filtro] + 32) >> 6));
            v.ant2 = v.ant1;
            v.ant1 = valor;
            v.bloco[i] = int16_t(valor);
        }
        v.posicao = 0;
    }

    int32_t Motor::proximaAmostra(Core &c, unsigned indice, Voz &v) noexcept
    {
        if (v.posicao >= 28u)
        {
            if (v.flags & 1u)
            {
                c.endx |= 1u << indice;
                v.nax = v.lsa;
                if (!(v.flags & 2u))
                {
                    v.fase = Fase::Desligada;
                    v.envelope.nivel = 0;
                }
            }
            else
                v.nax = (v.nax + 8u) & kMascara;
            decodificar(v);
        }
        return v.bloco[v.posicao++];
    }

    void Motor::passoEnvelope(Voz &v) noexcept
    {
        Rampa &e = v.envelope;
        const uint16_t a1 = v.adsr1, a2 = v.adsr2;
        switch (v.fase)
        {
        case Fase::Ataque:
            passo(e.nivel, e.contador, (a1 >> 15) & 1u, false, (a1 >> 10) & 0x1F, 7 - ((a1 >> 8) & 3));
            if (e.nivel >= 0x7FFF)
            {
                e.nivel = 0x7FFF;
                v.fase = Fase::Decaimento;
                e.contador = 0;
            }
            break;
        case Fase::Decaimento:
        {
            passo(e.nivel, e.contador, true, true, (a1 >> 4) & 0xF, -8);
            const int32_t sustentacao = std::min(((a1 & 0xF) + 1) << 11, 0x7FFF);
            if (e.nivel <= sustentacao)
            {
                v.fase = Fase::Sustentacao;
                e.contador = 0;
            }
            break;
        }
        case Fase::Sustentacao:
        {
            const bool descendo = (a2 >> 14) & 1u;
            const int bits = (a2 >> 6) & 3;
            passo(e.nivel, e.contador, (a2 >> 15) & 1u, descendo, (a2 >> 8) & 0x1F, descendo ? -8 + bits : 7 - bits);
            break;
        }
        case Fase::Liberacao:
            passo(e.nivel, e.contador, (a2 >> 5) & 1u, true, a2 & 0x1F, -8);
            if (e.nivel <= 0)
            {
                e.nivel = 0;
                v.fase = Fase::Desligada;
            }
            break;
        case Fase::Desligada:
            break;
        }
    }

    void Motor::passoVarredura(Rampa &r, uint16_t valor) noexcept
    {
        if (!(valor & 0x8000u))
            return;
        const bool descendo = (valor >> 13) & 1u;
        const int bits = valor & 3;
        passo(r.nivel, r.contador, (valor >> 14) & 1u, descendo, (valor >> 2) & 0x1F, descendo ? -8 + bits : 7 - bits);
    }

    int32_t Motor::volumeDe(const Rampa &r, uint16_t valor) noexcept
    {
        if (!(valor & 0x8000u))
            return int16_t(uint16_t(valor << 1u));
        return (valor & 0x1000u) ? -r.nivel : r.nivel;
    }

    int32_t Motor::interpolar(const Voz &v) noexcept
    {
        // Catmull-Rom entre h[5] e h[6] (padrão da V49, "cúbica").
        const auto &h = v.historico;
        const float t = float(v.contadorPitch) * (1.0f / 4096.0f);
        const float p0 = float(h[4]), p1 = float(h[5]), p2 = float(h[6]), p3 = float(h[7]);
        const float valor = 0.5f * (2.0f * p1 + (-p0 + p2) * t +
                                    (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                                    (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
        return limitar16(int32_t(std::lrint(valor)));
    }

    void Motor::passoRuido(Core &c) noexcept
    {
        const unsigned relogio = (c.attr >> 8u) & 0x3Fu;
        const int32_t degrau = 4 + int32_t(relogio & 3u);
        const unsigned shift = relogio >> 2u;
        c.tempoRuido -= degrau;
        const int32_t nivel = c.ruido;
        const int32_t paridade = ((nivel >> 15) ^ (nivel >> 12) ^ (nivel >> 11) ^ (nivel >> 10) ^ 1) & 1;
        if (c.tempoRuido < 0)
        {
            c.ruido = int32_t(int16_t(uint16_t((nivel << 1) | paridade)));
            c.tempoRuido += int32_t(0x20000u >> shift);
            if (c.tempoRuido < 0)
                c.tempoRuido += int32_t(0x20000u >> shift);
        }
    }

    uint32_t Motor::rvIndice(const Core &c, uint32_t desloc, int32_t delta) const noexcept
    {
        const int64_t tamanho = int64_t((c.eea - c.esa) & kMascara) + 1;
        // PX21 V80zd: divide so quando passa de uma volta (a mesma conta)
        int64_t i = int64_t(c.cursorReverb) + (int64_t(desloc) < tamanho ? int64_t(desloc) : int64_t(desloc % uint64_t(tamanho))) + delta;
        if (i >= tamanho) { i -= tamanho; if (i >= tamanho) i %= tamanho; }
        else if (i < 0) { i += tamanho; if (i < 0) { i %= tamanho; if (i < 0) i += tamanho; } }
        return (c.esa + uint32_t(i)) & kMascara;
    }

    int32_t Motor::rvLer(const Core &c, uint32_t desloc, int32_t delta) const noexcept
    {
        return int16_t(m_ram[rvIndice(c, desloc, delta)]);
    }

    void Motor::rvGravar(const Core &c, uint32_t desloc, int32_t valor) noexcept
    {
        m_ram[rvIndice(c, desloc, 0)] = uint16_t(int16_t(limitar16(valor)));
    }

    void Motor::reverb(Core &c, int32_t inL, int32_t inR, int32_t &outL, int32_t &outR) noexcept
    {
        // Algoritmo de reverb da SPU (ver iop_spu2.cpp V49b). rvEnd: 0 dAPF1, 1 dAPF2, 2 mLSAME, 3 mRSAME,
        // 4 mLCOMB1, 5 mRCOMB1, 6 mLCOMB2, 7 mRCOMB2, 8 dLSAME, 9 dRSAME, 10 mLDIFF, 11 mRDIFF, 12 mLCOMB3,
        // 13 mRCOMB3, 14 mLCOMB4, 15 mRCOMB4, 16 dLDIFF, 17 dRDIFF, 18 mLAPF1, 19 mRAPF1, 20 mLAPF2, 21 mRAPF2.
        const auto &a = c.rvEnd;
        const auto k = [&](unsigned i) { return int32_t(c.rvCoef[i]); };
        const auto mul = [](int32_t x, int32_t m) { return int32_t((int64_t(x) * m) >> 15); };
        const int32_t vIIR = k(0), vC1 = k(1), vC2 = k(2), vC3 = k(3), vC4 = k(4);
        const int32_t vWALL = k(5), vAPF1 = k(6), vAPF2 = k(7), vLIN = k(8), vRIN = k(9);
        const int32_t lin = mul(limitar16(inL), vLIN), rin = mul(limitar16(inR), vRIN);
        const int32_t lsAnt = rvLer(c, a[2], -1), rsAnt = rvLer(c, a[3], -1);
        const int32_t ldAnt = rvLer(c, a[10], -1), rdAnt = rvLer(c, a[11], -1);
        rvGravar(c, a[2], mul(lin + mul(rvLer(c, a[8]), vWALL) - lsAnt, vIIR) + lsAnt);
        rvGravar(c, a[3], mul(rin + mul(rvLer(c, a[9]), vWALL) - rsAnt, vIIR) + rsAnt);
        rvGravar(c, a[10], mul(lin + mul(rvLer(c, a[17]), vWALL) - ldAnt, vIIR) + ldAnt);
        rvGravar(c, a[11], mul(rin + mul(rvLer(c, a[16]), vWALL) - rdAnt, vIIR) + rdAnt);
        int32_t l = limitar16(mul(rvLer(c, a[4]), vC1) + mul(rvLer(c, a[6]), vC2) + mul(rvLer(c, a[12]), vC3) + mul(rvLer(c, a[14]), vC4));
        int32_t r = limitar16(mul(rvLer(c, a[5]), vC1) + mul(rvLer(c, a[7]), vC2) + mul(rvLer(c, a[13]), vC3) + mul(rvLer(c, a[15]), vC4));
        const auto passaTudo = [&](int32_t x, uint32_t m, uint32_t d, int32_t kk) {
            const int32_t atrasado = rvLer(c, m, -int32_t(d % (kMascara + 1u)));
            x = limitar16(x - mul(kk, atrasado));
            rvGravar(c, m, x);
            return limitar16(mul(x, kk) + atrasado);
        };
        l = passaTudo(l, a[18], a[0], vAPF1);
        r = passaTudo(r, a[19], a[0], vAPF1);
        l = passaTudo(l, a[20], a[1], vAPF2);
        r = passaTudo(r, a[21], a[1], vAPF2);
        outL = l;
        outR = r;
        const uint32_t tamanho = ((c.eea - c.esa) & kMascara) + 1u;
        c.cursorReverb = (c.cursorReverb + 1u) % tamanho;
    }

    void Motor::misturarUm(int32_t &esq, int32_t &dir) noexcept
    {
        for (unsigned nc = 0; nc < 2u; ++nc)
        {
            Core &c = m_cores[nc];
            passoRuido(c);
            int32_t secoL = 0, secoR = 0, molhadoL = 0, molhadoR = 0, saidaAnterior = 0;
            for (unsigned i = 0; i < 24u; ++i)
            {
                Voz &v = c.vozes[i];
                if (v.fase == Fase::Desligada)
                {
                    saidaAnterior = 0;
                    continue;
                }
                uint32_t degrau = v.pitch;
                if (i > 0u && (c.pmon & (1u << i)))
                {
                    const int32_t fator = saidaAnterior + 0x8000;
                    degrau = uint32_t((int32_t(int16_t(uint16_t(degrau))) * fator) >> 15) & 0xFFFFu;
                }
                if (degrau > 0x3FFFu)
                    degrau = 0x4000u;
                v.contadorPitch += degrau;
                while (v.contadorPitch >= 0x1000u)
                {
                    v.contadorPitch -= 0x1000u;
                    std::move(v.historico.begin() + 1, v.historico.end(), v.historico.begin());
                    v.historico[7] = proximaAmostra(c, i, v);
                }
                const int32_t amostra = (c.non & (1u << i)) ? c.ruido : interpolar(v);
                passoEnvelope(v);
                const int32_t saida = (amostra * v.envelope.nivel) >> 15;
                saidaAnterior = saida;
                passoVarredura(v.volume[0], v.vol[0]);
                passoVarredura(v.volume[1], v.vol[1]);
                const int32_t sL = (saida * volumeDe(v.volume[0], v.vol[0])) >> 15;
                const int32_t sR = (saida * volumeDe(v.volume[1], v.vol[1])) >> 15;
                const uint32_t bit = 1u << i;
                if (c.vmixL & bit) secoL += sL;
                if (c.vmixR & bit) secoR += sR;
                if (c.vmixEL & bit) molhadoL += sL;
                if (c.vmixER & bit) molhadoR += sR;
            }
            passoVarredura(c.mestre[0], c.mvol[0]);
            passoVarredura(c.mestre[1], c.mvol[1]);
            // MMIX (bits como no PCSX2): 0/1 Ext molhado R/L, 2/3 Ext seco R/L, 8/9 vozes molhado R/L,
            // 10/11 vozes seco R/L. Ext do core 1 = saída do core 0 com AVOL do core 1. A entrada PCM
            // (bits 4-7, CGs) não passa por aqui: as CGs vão direto para a saída (etapa 11, parte das CGs).
            int32_t extL = 0, extR = 0;
            if (nc == 1u)
            {
                if (!c.avolEscrito)
                {
                    extL = m_cores[0].saidaL;
                    extR = m_cores[0].saidaR;
                }
                else
                {
                    extL = (m_cores[0].saidaL * volumeSimples(c.avol[0])) >> 15;
                    extR = (m_cores[0].saidaR * volumeSimples(c.avol[1])) >> 15;
                }
            }
            const uint16_t mm = c.mmix;
            int32_t totalL = ((mm & 0x800u) ? limitar16(secoL) : 0) + ((mm & 0x8u) ? extL : 0);
            int32_t totalR = ((mm & 0x400u) ? limitar16(secoR) : 0) + ((mm & 0x4u) ? extR : 0);
            const int32_t envioL = ((mm & 0x200u) ? limitar16(molhadoL) : 0) + ((mm & 0x2u) ? extL : 0);
            const int32_t envioR = ((mm & 0x100u) ? limitar16(molhadoR) : 0) + ((mm & 0x1u) ? extR : 0);
            if (c.attr & 0x80u)
            {
                // Reverb a 24 kHz: média de duas entradas, saída interpolada.
                if (!c.faseReverb)
                {
                    c.rvInL = envioL;
                    c.rvInR = envioR;
                }
                else
                {
                    c.rvAntL = c.rvOutL;
                    c.rvAntR = c.rvOutR;
                    reverb(c, (c.rvInL + envioL) / 2, (c.rvInR + envioR) / 2, c.rvOutL, c.rvOutR);
                }
                const int32_t fxL = c.faseReverb ? c.rvOutL : (c.rvAntL + c.rvOutL) / 2;
                const int32_t fxR = c.faseReverb ? c.rvOutR : (c.rvAntR + c.rvOutR) / 2;
                c.faseReverb = !c.faseReverb;
                totalL += (fxL * volumeSimples(c.evol[0])) >> 15;
                totalR += (fxR * volumeSimples(c.evol[1])) >> 15;
            }
            c.saidaL = limitar16(int32_t((int64_t(totalL) * volumeDe(c.mestre[0], c.mvol[0])) >> 15));
            c.saidaR = limitar16(int32_t((int64_t(totalR) * volumeDe(c.mestre[1], c.mvol[1])) >> 15));
        }
        // Saída final: a do core 1 (o core 0 chega por Ext).
        esq = m_cores[1].saidaL;
        dir = m_cores[1].saidaR;
    }

    void Motor::misturar(int16_t *saida, size_t quadros) noexcept
    {
        for (size_t q = 0; q < quadros; ++q)
        {
            int32_t l = 0, r = 0;
            misturarUm(l, r);
            l = limitar16(l);
            r = limitar16(r);
            m_contas.pico = std::max<uint64_t>(m_contas.pico, uint64_t(std::max(std::abs(l), std::abs(r))));
            saida[q * 2u] = int16_t(l);
            saida[q * 2u + 1u] = int16_t(r);
        }
        m_contas.quadros += quadros;
    }
}
