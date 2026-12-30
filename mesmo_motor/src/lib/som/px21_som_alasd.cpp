// PX21 V80tj (etapa 11, parte 4): ALASD nativo. Ver px21_som_alasd.h e REESCRITA_PC/som/MAPA_ALASD.md.
// Cada função cita a rotina do driver original (endereço com o módulo em 0x58d00) que ela reescreve.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include "runtime/som/px21_som_alasd.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>

namespace px21som
{
    namespace
    {
        constexpr uint32_t kVVCS = 0x56564353u, kVVCE = 0x56564345u, kVVCA = 0x56564341u;
        constexpr uint32_t kMudo = 0x5000u;     // bloco mudo em loop do driver (bytes)
        constexpr uint32_t kQuadrosTique = 480u; // 10 ms a 48 kHz
        inline uint16_t u16(const uint8_t *p) { return uint16_t(p[0] | (p[1] << 8)); }
        inline int16_t s16(const uint8_t *p) { return int16_t(u16(p)); }
        inline uint32_t u32(const uint8_t *p) { return uint32_t(p[0]) | (uint32_t(p[1]) << 8) | (uint32_t(p[2]) << 16) | (uint32_t(p[3]) << 24); }
        bool diag()
        {
            return false;
        }
    }

    Alasd::Alasd(Ponte ponte) : m_ponte(std::move(ponte)) {}

    // ------------------------------------------------------------------ bloco de estado
    uint32_t Alasd::b32(uint32_t off) const { return off + 4u <= kBloco ? u32(m_bloco + off) : 0u; }
    void Alasd::b32(uint32_t off, uint32_t v)
    {
        if (off + 4u <= kBloco)
            for (int i = 0; i < 4; ++i) m_bloco[off + i] = uint8_t(v >> (8 * i));
    }
    void Alasd::b16(uint32_t off, uint16_t v)
    {
        if (off + 2u <= kBloco) { m_bloco[off] = uint8_t(v); m_bloco[off + 1] = uint8_t(v >> 8); }
    }

    // ------------------------------------------------------------------ memória (`5c598`, `5c5e4`, `5c714`)
    void Alasd::memEstatistica(const Regiao &r)
    {
        b32(16u + 4u * r.indice, r.fim - r.inicio);
        b32(24u + 4u * r.indice, r.alto - r.baixo);
    }

    uint32_t Alasd::memAlocar(unsigned regiao, uint32_t tamanho, uint32_t direcao)
    {
        Regiao &r = m_reg[regiao & 1u];
        const uint32_t t = (tamanho + 63u) & ~63u;
        if (tamanho == 0u)
            return 0u;
        if (direcao == 2u)
            direcao = r.direcao;
        if (r.alto - r.baixo < t)
        {
            std::fprintf(stderr, "[PX21-SOM-V80tj] alMemAlloc[%s] falhou [%u/%u]\n", r.indice == 1u ? "IOP" : "SPU", t, r.alto - r.baixo);
            return 0u;
        }
        uint32_t ret;
        if (direcao == 1u) { ret = r.baixo; r.baixo += t; }
        else { r.alto -= t; ret = r.alto; }
        memEstatistica(r);
        return ret;
    }

    // ------------------------------------------------------------------ listas de vozes lógicas
    void Alasd::listaPor(int lista, unsigned lv)
    {
        VozLog &v = m_log[lv];
        v.lista = lista;
        v.ant = -1;
        v.prox = m_listas[lista];
        if (v.prox >= 0) m_log[v.prox].ant = int(lv);
        m_listas[lista] = int(lv);
    }

    void Alasd::listaTira(unsigned lv)
    {
        VozLog &v = m_log[lv];
        if (v.lista < 0) return;
        if (v.prox >= 0) m_log[v.prox].ant = v.ant;
        if (v.ant >= 0) m_log[v.ant].prox = v.prox;
        else m_listas[v.lista] = v.prox;
        v.ant = v.prox = v.lista = -1;
    }

    int Alasd::voz(uint32_t endereco) const
    {
        for (size_t i = 0; i < m_log.size(); ++i)
            if (m_log[i].endereco == endereco) return int(i);
        return -1;
    }

    // ------------------------------------------------------------------ vozes físicas
    int Alasd::fisAlocar(unsigned core)
    {
        Core &c = m_core[core];
        const int i = c.livres;
        if (i < 0) return -1;
        VozFis &p = m_fis[size_t(i)];
        c.livres = p.prox;                 // tira da frente da lista livre
        if (c.livres >= 0) m_fis[size_t(c.livres)].ant = -1;
        p.prox = c.ocupadas;               // põe na frente da ocupada
        p.ant = -1;
        if (p.prox >= 0) m_fis[size_t(p.prox)].ant = i;
        c.ocupadas = i;
        return i;
    }

    // `5ac74`: aloca 1 ou 2 vozes físicas (core 1 preferido se o modo tem 0x10).
    bool Alasd::fisAlocarPara(unsigned lv, unsigned canais, bool core1)
    {
        VozLog &v = m_log[lv];
        unsigned preferido = core1 ? 1u : 0u;
        fisLiberarDe(lv);
        const auto pegar = [&]() -> int {
            int i = fisAlocar(preferido);
            if (i < 0) { preferido ^= 1u; i = fisAlocar(preferido); }
            return i;
        };
        const auto preparar = [&](int i) {
            VozFis &p = m_fis[size_t(i)];
            const uint32_t e = entradaBloco(p);
            p.sujo = 0; p.envx = -1; p.pitch = 0xFFFF; p.pausado = 0;
            b32(e + 4u, 0); b16(e + 4u, 0xFFFF); b32(e + 8u, 0); b32(e, v.endereco);
        };
        int l = pegar();
        if (l < 0) return false;
        preparar(l);
        v.fisL = l;
        if (canais != 2u) return true;
        int r = pegar();
        if (r < 0)
        {
            // sem a segunda: solta tudo e a voz lógica (como o original)
            b32(636u + 4u * v.indice, 0); v.estado = 0; v.sujo = 0;
            fisLiberarDe(lv);
            return false;
        }
        preparar(r);
        v.fisR = r;
        return true;
    }

    // `5af28`: devolve as vozes físicas (KOFF pendente, volta à lista livre do core).
    void Alasd::fisLiberarDe(unsigned lv)
    {
        VozLog &v = m_log[lv];
        for (int *lado : {&v.fisL, &v.fisR})
        {
            if (*lado < 0) continue;
            const int i = *lado;
            VozFis &p = m_fis[size_t(i)];
            Core &c = m_core[p.core];
            c.koff |= p.mascara;
            if (p.prox >= 0) m_fis[size_t(p.prox)].ant = p.ant;
            if (p.ant >= 0) m_fis[size_t(p.ant)].prox = p.prox;
            else if (c.ocupadas == i) c.ocupadas = p.prox;
            p.prox = c.livres; p.ant = -1;
            if (p.prox >= 0) m_fis[size_t(p.prox)].ant = i;
            c.livres = i;
            p.varre[0] = p.varre[1] = 0; p.pausado = 0;
            p.alvo[0] = p.volAtual[0]; p.alvo[1] = p.volAtual[1];
            const uint32_t e = entradaBloco(p);
            b32(e, 0); b32(e + 8u, 0);
            *lado = -1;
        }
    }

    // `5b90c`: lote da voz ({função, código, valor}, sem repetir o mesmo par).
    void Alasd::lote(VozFis &p, uint8_t funcao, uint16_t codigo, uint32_t valor)
    {
        for (Entrada &e : p.lote)
            if (e.funcao == funcao && e.codigo == codigo) { e.valor = valor; return; }
        p.lote.push_back({funcao, codigo, valor});
    }

    void Alasd::aplicarLote(VozFis &p)
    {
        // ProcBatchEx com a voz 31 (0x3e) aplicada à máscara da própria voz.
        for (const Entrada &e : p.lote)
        {
            const unsigned reg = (e.codigo >> 8) & 0xFFu;
            if (e.funcao == 1u && reg <= 4u)
                m_motor.vozParam(p.core, p.voz, ParamVoz(reg), uint16_t(e.valor));
            else if (e.funcao == 3u && reg == 0x20u)
                m_motor.vozInicio(p.core, p.voz, (e.valor >> 1) & Motor::kMascara);
            else if (e.funcao == 3u && reg == 0x21u)
                m_motor.vozLoop(p.core, p.voz, (e.valor >> 1) & Motor::kMascara);
        }
        p.lote.clear();
    }

    // `5ba28`: volume L/R (com varredura do hardware se a voz já toca).
    void Alasd::fisVolume(VozFis &p, int16_t l, int16_t r)
    {
        const int16_t t0 = int16_t(uint16_t(l) & 0x7FFFu), t1 = int16_t(uint16_t(r) & 0x7FFFu);
        if (m_core[p.core].tocando & p.mascara)
        {
            if (p.alvo[0] != t0)
            {
                p.alvo[0] = t0;
                p.varre[0] = uint16_t(uint16_t(t0) >> 14);
                const uint16_t atual = uint16_t(m_motor.volx(p.core, p.voz, 0) >> 1);
                if (l < int32_t(atual)) p.varre[0] |= 4u;
            }
            if (p.alvo[1] != t1)
            {
                p.alvo[1] = t1;
                p.varre[1] = uint16_t(uint16_t(t1) >> 14);
                const uint16_t atual = uint16_t(m_motor.volx(p.core, p.voz, 1) >> 1);
                if (r < int32_t(atual)) p.varre[1] |= 4u;
            }
            return;
        }
        p.varre[0] = p.varre[1] = 0;
        p.volAtual[0] = p.alvo[0] = t0;
        p.volAtual[1] = p.alvo[1] = t1;
        lote(p, 1, 0x003Eu | p.core, uint16_t(t0));
        lote(p, 1, 0x013Eu | p.core, uint16_t(t1));
        p.sujo |= 3u;
    }

    // `5b0b4`: velocidade da varredura pelo tamanho da diferença.
    static uint32_t taxaVarredura(uint32_t dif)
    {
        uint32_t a1 = 0;
        if (!((dif >> 1) & 0x2000u))
        {
            for (a1 = 1; a1 < 4u; ++a1)
                if ((dif >> 1) & (0x2000u >> a1)) break;
        }
        return ((a1 << 2) + 35u) & 0xFFFu;
    }

    // `5b0fc`: decide entre volume fixo (diferença pequena) e varredura; devolve 1 quando chegou ao alvo.
    bool Alasd::varredura(VozFis &p, unsigned lado, int16_t alvo, int16_t atual)
    {
        uint16_t &st = p.varre[lado];
        const uint16_t codigo = uint16_t((lado ? 0x013Eu : 0x003Eu) | p.core);
        const int32_t s2 = int16_t(uint16_t(alvo << 1));
        const int32_t s0 = atual;
        int32_t s1 = st & 3u;
        const uint32_t a0 = st & 4u;
        bool caminhoB = false;
        if (s1 == 1)
        {
            if (s0 == 0) caminhoB = false;
            else if (s0 & 0x8000) caminhoB = true;
            else { st = uint16_t(a0 | 3u); lote(p, 1, codigo, 0xA023u); return false; }
        }
        else if (s1 == 0)
        {
            if (s0 & 0x8000) { st = uint16_t(a0 | 2u); lote(p, 1, codigo, 0xB023u); return false; }
        }
        else
            caminhoB = true;
        if (caminhoB || (s1 & 2))
        {
            if (s1 & 2)
            {
                if (s0 != 0) return false;
                s1 &= ~2;
                st = uint16_t(int8_t(int8_t(s1) | int8_t(a0)));
            }
        }
        // diferença de 32 bits escolhida pelo sinal e só então reduzida a 16 bits (como o original)
        const int32_t d32 = s0 - s2;
        int32_t dif = int16_t(uint16_t(d32 >= 0 ? d32 : s2 - s0));
        if (a0 == 0) { if (s2 < s0) dif = 0; }
        else { if (s0 < s2) dif = 0; }
        if (dif < 513)
        {
            lote(p, 1, codigo, uint16_t(alvo));
            return true;
        }
        const uint32_t taxa = taxaVarredura(uint32_t(dif));
        uint32_t v;
        if (s1 == 0) v = (s0 < s2) ? (0x8000u | taxa) : (0xA000u | taxa);
        else v = (s2 < s0) ? (0x9000u | taxa) : (0xB000u | taxa);
        lote(p, 1, codigo, uint16_t(int16_t(uint16_t(v))));
        return false;
    }

    // `5bc18`
    void Alasd::fisPitch(VozFis &p, uint16_t pitch)
    {
        if (p.pausado) { p.pausado = pitch; return; }
        if (p.pitch == pitch) return;
        p.pitch = pitch;
        p.sujo |= 0x10u;
        lote(p, 1, 0x023Eu | p.core, pitch);
    }

    // `5b98c`: pausar = pitch 0 (guarda o pitch), retomar = devolve.
    void Alasd::fisPausar(VozFis &p, bool pausar)
    {
        if (pausar)
        {
            if (!p.pitch) return;
            p.pausado = p.pitch;
            p.pitch = 0;
            p.sujo |= 0x10u;
            lote(p, 1, 0x023Eu | p.core, 0);
        }
        else
        {
            if (!p.pausado) return;
            p.pitch = p.pausado;
            p.pausado = 0;
            p.sujo |= 0x10u;
            lote(p, 1, 0x023Eu | p.core, p.pitch);
        }
    }

    // `5bc84`
    void Alasd::fisSsa(VozFis &p, uint32_t ssa, uint32_t tamanho, uint32_t delta)
    {
        p.nax = ssa;
        p.tamanho = tamanho;
        if (p.ssa == ssa) return;
        p.ssa = ssa;
        p.sujo |= 0x2040u;
        lote(p, 3, 0x207Eu | p.core, ssa - delta);
    }

    // `5bcdc`
    void Alasd::fisLsax(VozFis &p, uint32_t lsa)
    {
        if (p.lsax == lsa) return;
        p.lsax = lsa;
        p.sujo |= 0x2140u;
        lote(p, 3, 0x217Eu | p.core, lsa);
    }

    // `5bd2c`
    void Alasd::fisAdsr(VozFis &p, uint16_t a1, uint16_t a2)
    {
        if (p.adsr[0] != a1) { p.adsr[0] = a1; p.sujo |= 0x20000u; lote(p, 1, 0x033Eu | p.core, a1); }
        if (p.adsr[1] != a2) { p.adsr[1] = a2; p.sujo |= 0x40000u; lote(p, 1, 0x043Eu | p.core, a2); }
    }

    // `5b6f0`: KON no próximo tique; com `esperarDados` a voz começa pausada (stream sem dados).
    void Alasd::fisLigar(VozFis &p, bool esperarDados)
    {
        Core &c = m_core[p.core];
        c.koff &= ~p.mascara;
        p.envx = -1;
        b16(entradaBloco(p) + 4u, 0xFFFF);
        c.kon |= p.mascara;
        if (esperarDados)
        {
            p.sujo |= 0x80000000u;
            fisPausar(p, true);
        }
    }

    // `5b7b0`: KOFF (e LSAX no bloco mudo para a voz não voltar ao loop).
    void Alasd::fisDesligar(VozFis &p)
    {
        Core &c = m_core[p.core];
        fisPausar(p, false);
        p.sujo &= 0x7FFFFFFFu;
        c.kon &= ~p.mascara;
        if (c.tocando & p.mascara)
        {
            c.koff |= p.mascara;
            fisLsax(p, kMudo);
            return;
        }
        p.envx = 0;
        b16(entradaBloco(p) + 4u, 0);
    }

    // `5b88c`: envio para o reverb (só o core 1 tem efeito).
    void Alasd::fisReverb(VozFis &p, bool ligado)
    {
        Core &c = m_core[p.core];
        if (c.indice == 0u) return;
        if (ligado) { if (!(c.bits & p.mascara)) c.bits |= 0x40000000u | p.mascara; }
        else if (c.bits & p.mascara) c.bits = (c.bits & ~p.mascara) | 0x40000000u;
    }

    // ------------------------------------------------------------------ vozes lógicas
    // `5d41c`
    void Alasd::zerarAneis(unsigned lv, uint32_t arquivo)
    {
        VozLog &v = m_log[lv];
        v.iop.cheio = 0; v.iop.livre = int32_t(v.iop.tamanho); v.iop.a8 = 0; v.iop.leitura = 0; v.iop.escrita = 0; v.iop.ptr = v.iop.base;
        v.spu.cheio = 0; v.spu.livre = int32_t(v.spu.tamanho); v.spu.a8 = v.spu.base; v.spu.leitura = 0; v.spu.escrita = 0; v.spu.ptr = v.spu.base;
        v.arquivo = arquivo;
        v.pos = v.inicio;
        v.seq = ++m_seq;
        v.estado = 1;
    }

    void Alasd::marcarEspera(unsigned lv, bool esperando)
    {
        VozLog &v = m_log[lv];
        for (int i : {v.fisL, v.fisR})
        {
            if (i < 0) continue;
            const uint32_t e = entradaBloco(m_fis[size_t(i)]) + 4u;
            b32(e, (b32(e) & 0xFFFBFFFFu) | (esperando ? 0x40000u : 0u));
        }
    }

    void Alasd::liberarLogica(unsigned lv)
    {
        VozLog &v = m_log[lv];
        b32(636u + 4u * v.indice, 0);
        v.estado = 0;
        v.sujo = 0;
        fisLiberarDe(lv);
    }

    // `5cc08`: aplica o que o SetVoice marcou.
    void Alasd::aplicarLogica(unsigned lv)
    {
        VozLog &v = m_log[lv];
        const uint16_t s3 = v.sujo, s1 = v.modo;
        v.sujo = 0;
        const auto L = [&]() -> VozFis * { return v.fisL >= 0 ? &m_fis[size_t(v.fisL)] : nullptr; };
        const auto R = [&]() -> VozFis * { return v.fisR >= 0 ? &m_fis[size_t(v.fisR)] : nullptr; };
        if (s3 & 8u)
        {
            v.flags = s1 & 1u;
            if (s1 & 2u) v.flags |= 4u;
            if (s1 & 4u) v.flags |= 2u;
            if (s1 & 0x10u) v.flags |= 0x100u;
            if (s1 & 0x20u) v.flags |= 0x200u;
            if ((v.flags & 1u) && !(v.flags & 4u)) return; // estéreo só com anel
            if (!fisAlocarPara(lv, (v.flags & 1u) + 1u, (v.flags & 0x100u) != 0u)) return;
            v.estado = 1;
            if (v.flags & 4u)
            {
                const bool estereo = v.flags & 1u;
                const uint32_t t = estereo ? (v.spu.tamanho >> 1) : v.spu.tamanho;
                fisLsax(*L(), v.spu.base);
                fisSsa(*L(), v.spu.base, t, 0);
                if (estereo && R())
                {
                    fisLsax(*R(), v.spu.base + t);
                    fisSsa(*R(), v.spu.base + t, t, 0);
                }
                zerarAneis(lv, v.a168);
                if (v.flags & 0x200u) eeParaAnel(lv, v.eeSrc, v.eeTam);
            }
            else
            {
                fisLsax(*L(), (v.flags & 2u) ? v.inicio : kMudo);
                fisSsa(*L(), v.inicio, v.tamanho, 0);
            }
        }
        if (s3 & 1u)
        {
            if ((v.flags & 1u) && L() && R())
            {
                fisVolume(*L(), v.vol[0], 0);
                fisVolume(*R(), 0, v.vol[1]);
            }
            else if (L())
                fisVolume(*L(), v.vol[0], v.vol[1]);
        }
        if ((s3 & 2u) && L()) { fisPitch(*L(), v.pitch); if ((v.flags & 1u) && R()) fisPitch(*R(), v.pitch); }
        if ((s3 & 4u) && L()) { fisAdsr(*L(), v.adsr[0], v.adsr[1]); if ((v.flags & 1u) && R()) fisAdsr(*R(), v.adsr[0], v.adsr[1]); }
        if (s3 & 0x10u)
        {
            if (v.modo & 4u) v.flags |= 2u; else v.flags &= ~2u;
            if (v.flags & 0x10u)
            {
                v.flags &= ~0x10u;
                if (L()) fisPausar(*L(), false);
                if ((v.flags & 1u) && R()) fisPausar(*R(), false);
            }
            if (!(v.flags & 0x20u))
            {
                if (L()) fisLigar(*L(), (v.flags & 4u) != 0u);
                if ((v.flags & 1u) && R()) fisLigar(*R(), (v.flags & 4u) != 0u);
                v.flags |= 0x20u;
            }
            v.estado = 2;
        }
        if ((s3 & 0x80u) && L()) { fisReverb(*L(), v.extra != 0); if ((v.flags & 1u) && R()) fisReverb(*R(), v.extra != 0); }
        if (s3 & 0x20u)
        {
            if (L()) fisDesligar(*L());
            if ((v.flags & 1u) && R()) fisDesligar(*R());
            v.estado = 3;
            return;
        }
        if (s3 & 0x40u)
        {
            v.flags |= 0x10u;
            if (L()) fisPausar(*L(), true);
            if ((v.flags & 1u) && R()) fisPausar(*R(), true);
        }
    }

    // `5c32c`: stream alimentado pelo EE (cópia da RAM do IOP para o anel).
    void Alasd::eeParaAnel(unsigned lv, uint32_t src, uint32_t tam)
    {
        VozLog &v = m_log[lv];
        uint32_t feito = 0;
        while (tam)
        {
            if (v.flags & 8u) return;
            uint32_t s0 = v.inicio + v.tamanho - v.pos;
            if (tam < s0) s0 = tam;
            bool fim = false;
            if (v.pos + s0 >= v.inicio + v.tamanho && !(v.flags & 2u)) fim = true;
            s0 = (s0 + 2047u) & ~2047u;
            std::vector<uint8_t> buf(s0);
            if (m_ponte.lerIop) m_ponte.lerIop(src + feito, buf.data(), s0);
            if (m_ponte.gravarIop) m_ponte.gravarIop(v.iop.base + v.iop.escrita, buf.data(), s0);
            tam = tam > s0 ? tam - s0 : 0;
            v.iop.livre -= int32_t(s0);
            v.iop.escrita += s0;
            if (v.iop.escrita >= v.iop.tamanho) v.iop.escrita = 0;
            feito += s0;
            v.pos += s0;
            if (v.pos >= v.inicio + v.tamanho)
            {
                if (!fim) v.pos = v.inicio;
                else v.flags |= 8u;
            }
            leituraPronta(lv, v.seq, s0, fim);
        }
    }

    // `59ec4` (loop) / `5a054` (fim): dados chegaram ao anel do IOP; marca os blocos ADPCM do anel.
    void Alasd::leituraPronta(unsigned lv, uint32_t seq, uint32_t bytes, bool fimDeArquivo)
    {
        VozLog &v = m_log[lv];
        if (seq != v.seq) return;
        uint32_t a2 = (bytes + 2047u) & ~2047u;
        if (v.flags & 0x40u) v.flags |= 0x80u;
        v.iop.cheio += int32_t(a2);
        const unsigned canais = (v.flags & 1u) + 1u;
        const auto marcar = [&](uint32_t off, uint8_t valor) {
            if (m_ponte.gravarIop) m_ponte.gravarIop(off, &valor, 1);
        };
        while (a2 > 0)
        {
            uint32_t a3 = std::min(a2, v.spu.tamanho);
            const uint32_t a0 = v.spu.ptr - v.spu.base;
            if (a0 + a3 > v.spu.tamanho) a3 = v.spu.tamanho - a0;
            a2 -= a3;
            uint32_t t1 = a3;
            for (unsigned t0 = 0; t0 < canais; ++t0)
            {
                if (a0 == 0) marcar(v.iop.ptr + (t0 << 10) + 1u, 6);
                if (fimDeArquivo && a2 == 0) marcar(v.iop.ptr + t1 - 15u, 1);
                else if (!(a0 + a3 < v.spu.tamanho)) marcar(v.iop.ptr + t1 - 15u, 3);
                t1 -= 1024u;
            }
            v.iop.ptr += a3;
            if (v.iop.ptr >= v.iop.base + v.iop.tamanho) v.iop.ptr = v.iop.base;
            v.spu.ptr += a3;
            if (v.spu.ptr >= v.spu.base + v.spu.tamanho) v.spu.ptr = v.spu.base;
            if (a3 == 0) break;
        }
    }

    // `5a23c`: pede ao disco os próximos pedaços (setor absoluto = posição / 2048, como o CDARB em modo CD).
    void Alasd::lerDisco(unsigned lv)
    {
        VozLog &v = m_log[lv];
        if (!v.estado || (v.flags & 8u)) return;
        uint32_t s4 = uint32_t(v.iop.livre) & ~2047u;
        if (s4 < (v.iop.tamanho >> 1)) return;
        while (s4)
        {
            uint32_t s1 = v.inicio + v.tamanho - v.pos;
            if (v.flags & 8u) return;
            if ((v.flags & 0x40u) && !(v.flags & 0x80u)) return;
            if (s4 < s1) s1 = s4;
            const bool laco = !(v.pos + s1 >= v.inicio + v.tamanho) || (v.flags & 2u);
            const uint32_t pos = v.pos;
            const uint32_t destino = v.iop.base + v.iop.escrita;
            const uint32_t pedido = s1;
            s1 = (s1 + 2047u) & ~2047u;
            s4 -= s1;
            v.iop.livre -= int32_t(s1);
            v.iop.escrita += s1;
            if (v.iop.escrita >= v.iop.tamanho) v.iop.escrita = 0;
            if (v.flags & 0x40u) { m_leituras.push_back({lv, v.seq, pedido, !laco}); continue; }
            v.pos += s1;
            if (v.pos >= v.inicio + v.tamanho)
            {
                if (laco) v.pos = v.inicio;
                else v.flags |= 8u;
            }
            marcarEspera(lv, true);
            // Leitura direta do disco (no original: CDArb#6 -> sceCdRead; o retorno chega num tique seguinte).
            std::vector<uint8_t> buf(s1, 0);
            if (m_ponte.lerSetores && !m_ponte.lerSetores(pos >> 11, s1 >> 11, buf.data()) && diag())
                std::fprintf(stderr, "[PX21-SOM-V80tj] leitura do disco falhou lsn=%u setores=%u\n", pos >> 11, s1 >> 11);
            if (m_ponte.gravarIop) m_ponte.gravarIop(destino, buf.data(), s1);
            m_leituras.push_back({lv, v.seq, pedido, !laco});
        }
    }

    // `5c098`: do anel do IOP para o anel da RAM de som (transferência; termina no próximo tique do core 0).
    void Alasd::iopParaSpu(unsigned lv)
    {
        VozLog &v = m_log[lv];
        const unsigned s7 = v.flags & 1u;
        const uint32_t porCanal = v.spu.tamanho >> s7;
        if (v.spu.livre < 2048 || v.iop.cheio < 2048) return;
        uint32_t s3 = v.iop.leitura, s1 = v.spu.escrita;
        uint32_t fp = uint32_t(v.spu.livre) & ~2047u;
        while (fp)
        {
            int64_t s2 = int64_t(v.spu.tamanho) - int64_t(s1 << s7);
            if (v.iop.cheio < s2) s2 = v.iop.cheio;
            if (s7 && s2 > 2048) s2 = 2048;
            if (int64_t(fp) < s2) s2 = fp;
            if (s2 <= 0) break;
            uint32_t acumulado = 0;
            for (unsigned s4 = 0; s4 <= s7; ++s4)
            {
                const uint32_t tam = ((uint32_t(s2) >> s7) + 63u) & ~63u;
                const uint32_t origem = v.iop.base + s3;
                const uint32_t destino = v.spu.base + s1 + acumulado;
                // A cópia em si (VoiceTrans) é imediata; o retorno (`5be4c`) fica para o tique do core 0.
                std::vector<uint8_t> buf(tam);
                if (m_ponte.lerIop) m_ponte.lerIop(origem, buf.data(), tam);
                m_motor.escreverRam(destino >> 1, buf.data(), tam);
                m_core[0].transfFeitas.push_back({lv, v.seq, tam});
                s3 += tam;
                if (s3 >= v.iop.tamanho) s3 = 0;
                if (!s7 || s4 == 1) { s1 += tam; if (s1 >= porCanal) s1 = 0; }
                acumulado += porCanal;
                ++v.pendentes;
            }
            v.iop.cheio -= int32_t(s2);
            fp -= uint32_t(s2);
            v.spu.livre -= int32_t(s2);
        }
        v.iop.leitura = s3;
        v.spu.escrita = s1;
    }

    // ------------------------------------------------------------------ efeito (LIBSD SetEffectAttr)
    bool Alasd::carregarTabelaEfeito()
    {
        // Presets de reverb do LIBSD.IRX do jogo do usuário (não vêm no código-fonte): 10 tamanhos (u32) em
        // 0x4e68 e 10 blocos de 68 B em 0x4e90 do arquivo. Conferidos por valores conhecidos.
        return m_tabelaEfeito.size() >= 0x4e90u + 680u &&
               u32(&m_tabelaEfeito[0x4e68]) == 2u && u32(&m_tabelaEfeito[0x4e68 + 28]) == 0x3008u;
    }

    void Alasd::clearEffectArea(unsigned core, uint32_t modo)
    {
        modo &= 0xFFu;
        if (modo == 0u || modo >= 10u || !carregarTabelaEfeito()) return;
        const uint32_t tam = u32(&m_tabelaEfeito[0x4e68 + 4 * modo]) * 8u;
        const uint32_t eea = m_core[core].eeaBytes;
        const uint32_t ini = (eea - (tam - 1u)) >> 1;
        std::vector<uint8_t> zero(tam, 0);
        m_motor.escreverRam(ini, zero.data(), tam);
    }

    void Alasd::setEffectAttr(unsigned core)
    {
        Core &c = m_core[core];
        if (!carregarTabelaEfeito()) return;
        const uint32_t modo = c.efModo & 0xFFu;
        if (modo >= 10u) return;
        const bool limpar = c.efModo & 0x100u;
        const uint32_t attr = m_motor.coreParamLido(core, ParamCore::Attr);
        const bool ligado = attr & 0x80u;
        static uint32_t modoAnterior[2] = {0, 0};
        if (ligado) m_motor.coreParam(core, ParamCore::Attr, attr & ~0x80u);
        if (limpar) clearEffectArea(core, modoAnterior[core]);
        uint16_t p[32];
        for (int i = 0; i < 32; ++i) p[i] = u16(&m_tabelaEfeito[0x4e90 + 68 * modo + 4 + 2 * i]);
        if (modo == 7u || modo == 8u)
        {
            const uint32_t a0 = c.efAtraso + 1u, a5 = a0 << 5;
            p[10] = uint16_t((a0 << 6) - p[0]);
            p[11] = uint16_t(a5 - p[1]);
            p[16] = uint16_t(p[17] + a5);
            p[12] = uint16_t(p[13] + a5);
            p[27] = uint16_t(p[29] + a5);
            p[26] = uint16_t(p[28] + a5);
            p[7] = uint16_t(c.efRealim * 258u);
        }
        m_motor.coreParam(core, ParamCore::EvolL, c.efProf[0]);
        m_motor.coreParam(core, ParamCore::EvolR, c.efProf[1]);
        m_motor.reverbEndereco(core, 0, uint32_t(p[0]) << 2);
        m_motor.reverbEndereco(core, 1, uint32_t(p[1]) << 2);
        for (unsigned k = 0; k < 20u; ++k) m_motor.reverbEndereco(core, 2u + k, uint32_t(p[10 + k]) << 2);
        for (unsigned k = 0; k < 8u; ++k) m_motor.reverbCoef(core, k, int16_t(p[2 + k]));
        m_motor.reverbCoef(core, 8, int16_t(p[30]));
        m_motor.reverbCoef(core, 9, int16_t(p[31]));
        const uint32_t tam = u32(&m_tabelaEfeito[0x4e68 + 4 * modo]);
        const uint32_t esa = c.eeaBytes - ((tam << 3) - 1u);
        m_motor.reverbInicio(core, esa >> 1);
        if (limpar) clearEffectArea(core, modo);
        modoAnterior[core] = modo;
        if (ligado) m_motor.coreParam(core, ParamCore::Attr, m_motor.coreParamLido(core, ParamCore::Attr) | 0x80u);
    }

    // ------------------------------------------------------------------ comandos
    void Alasd::init(const uint8_t *d)
    {
        if (m_ativo) return;
        const int16_t naoIniciarSd = s16(d), nStreamsBruto = s16(d + 2);
        const uint32_t pedido = u32(d + 4);
        m_flags = u32(d + 8);
        int64_t tam = int64_t((pedido + 255u) & ~255u);
        int64_t mx = m_ponte.maiorLivreIop ? int64_t(m_ponte.maiorLivreIop()) : 0;
        if (mx > 0x600000) mx -= 0x600000;
        const int64_t a2 = mx & ~int64_t(63);
        if (a2 < tam) tam = a2 - 0x8000;
        if (tam <= 0) return;
        m_iopBase = m_ponte.alocarIop ? m_ponte.alocarIop(uint32_t(tam)) : 0u;
        if (!m_iopBase) { std::fprintf(stderr, "[PX21-SOM-V80tj] IOP: AllocSysMemory FAILED\n"); return; }
        std::memset(m_bloco, 0, sizeof(m_bloco));
        m_reg[1] = {m_iopBase, m_iopBase, m_iopBase, m_iopBase + uint32_t(tam), m_iopBase + uint32_t(tam), 1u, 1u};
        m_reg[0] = {0x5010u, 0x5010u, 0x5010u, Motor::kBytes, Motor::kBytes, 0u, 1u}; // V80zzg: Motor::kBytes (antes 0x200000 = 2 MB do PS2)
        (void)memAlocar(1, 320, 2); // global
        b16(0, 0x406);
        // PX21 V80tj: o padrão do sceSdInit vale também quando o jogo pede para pular o init (no console o LIBSD já
        // estava iniciado por outro módulo); sem ele VMIXL/R ficam 0 e nenhuma voz chega à saída.
        static bool sdIniciado = false;
        if (naoIniciarSd == 0 || !sdIniciado)
        {
            sdIniciado = true;
            // sceSdInit: motor zerado e os padrões do LIBSD (VMIX todas as vozes, MMIX, EEA, AVOL do core 1).
            m_motor.reiniciar();
            for (unsigned c = 0; c < 2; ++c)
            {
                for (ParamCore p : {ParamCore::VmixL, ParamCore::VmixR, ParamCore::VmixEL, ParamCore::VmixER})
                    m_motor.coreParam(c, p, 0xFFFFFFu);
                m_motor.coreParam(c, ParamCore::Mmix, c ? 0xFFCu : 0xFF0u);
                m_motor.coreParam(c, ParamCore::Attr, c ? 0xC001u : 0xC000u);
            }
            m_motor.coreParam(1, ParamCore::AvolL, 0x7FFF);
            m_motor.coreParam(1, ParamCore::AvolR, 0x7FFF);
            m_motor.coreParam(0, ParamCore::AvolL, 0);
            m_motor.coreParam(0, ParamCore::AvolR, 0);
            m_core[0].eeaBytes = Motor::kBytes - 0x20001u; // V80zzg: as duas areas padrao do efeito continuam no fim da memoria
            m_core[1].eeaBytes = Motor::kBytes - 1u;
            m_motor.reverbFim(0, m_core[0].eeaBytes >> 1);
            m_motor.reverbFim(1, m_core[1].eeaBytes >> 1);
        }
        const unsigned nStreams = unsigned(std::min<int>(std::max<int>(nStreamsBruto, 0), 48));
        // Cores (`5a728`): 24 vozes físicas cada, volumes e efeito.
        m_fis.assign(48, VozFis{});
        for (unsigned c = 0; c < 2; ++c)
        {
            Core &k = m_core[c];
            const uint32_t eea = k.eeaBytes;
            k = Core{};
            k.eeaBytes = eea;
            k.indice = c;
            const uint32_t base = memAlocar(1, 3168, 2);
            for (unsigned i = 0; i < 24; ++i)
            {
                VozFis &p = m_fis[c * 24 + i];
                p.endereco = base + 132u * i;
                p.core = c; p.voz = i; p.mascara = 1u << i;
                p.volAtual[0] = int16_t(m_motor.vozParamLido(c, i, ParamVoz::VolL));
                p.volAtual[1] = int16_t(m_motor.vozParamLido(c, i, ParamVoz::VolR));
                p.pitch = m_motor.vozParamLido(c, i, ParamVoz::Pitch);
                p.adsr[0] = 0x1AFF; p.adsr[1] = 0x1FC7;
                m_motor.vozParam(c, i, ParamVoz::Adsr1, 0x1AFF);
                m_motor.vozParam(c, i, ParamVoz::Adsr2, 0x1FC7);
                p.ssa = p.lsax = 0; p.lote.clear(); p.sujo = 0; p.envx = -1; p.pausado = 0;
                p.varre[0] = p.varre[1] = 0;
                p.alvo[0] = p.volAtual[0]; p.alvo[1] = p.volAtual[1];
                const int idx = int(c * 24 + i);
                p.prox = k.livres; p.ant = -1;
                if (p.prox >= 0) m_fis[size_t(p.prox)].ant = idx;
                k.livres = idx;
            }
            m_motor.coreParam(c, ParamCore::MvolL, 0x3FFF);
            m_motor.coreParam(c, ParamCore::MvolR, 0x3FFF);
            m_motor.coreParam(c, ParamCore::BvolL, 0);
            m_motor.coreParam(c, ParamCore::BvolR, 0);
            m_motor.coreParam(c, ParamCore::EvolL, 0);
            m_motor.coreParam(c, ParamCore::EvolR, 0);
            k.efModo = 0; k.efProf[0] = k.efProf[1] = 0; k.efAtraso = k.efRealim = 0;
            if (c == 1)
            {
                m_motor.coreParam(1, ParamCore::AvolL, 0x7FFF);
                m_motor.coreParam(1, ParamCore::AvolR, 0x7FFF);
                m_motor.coreParam(1, ParamCore::VmixEL, 0);
                m_motor.coreParam(1, ParamCore::VmixER, 0);
                m_motor.coreParam(1, ParamCore::Mmix, 0xFCF);
                const uint32_t ef = memAlocar(0, 0x20000, 0); // `5c7c4`
                k.eeaBytes = ef + 0x20000u - 1u;
                m_motor.reverbFim(1, k.eeaBytes >> 1);
                clearEffectArea(1, 8);
                setEffectAttr(1);
                m_motor.coreParam(1, ParamCore::Attr, m_motor.coreParamLido(1, ParamCore::Attr) | 0x80u);
            }
            else
            {
                m_motor.coreParam(0, ParamCore::VmixEL, 0);
                m_motor.coreParam(0, ParamCore::VmixER, 0);
                m_motor.coreParam(0, ParamCore::Mmix, 0xFC0);
                clearEffectArea(0, 8);
                setEffectAttr(0);
                m_motor.coreParam(0, ParamCore::Attr, m_motor.coreParamLido(0, ParamCore::Attr) & ~0x80u);
                (void)memAlocar(1, nStreams * 128u * 32u, 1); // fila de transferências do core 0
            }
        }
        // Vozes lógicas (`5c93c`).
        m_log.assign(48, VozLog{});
        for (int &l : m_listas) l = -1;
        const uint32_t baseLog = memAlocar(1, 8640, 2);
        for (unsigned i = 0; i < 48; ++i)
        {
            VozLog &v = m_log[i];
            v.endereco = baseLog + 180u * i;
            v.indice = i;
            if (i < nStreams)
            {
                v.magia = kVVCS;
                listaPor(StreamLivre, i);
                v.iop.tamanho = 0x8000u;
                v.iop.base = memAlocar(1, 0x8000, 2);
                v.iopBuf = v.iop.base;
                v.spu.tamanho = 16384u;
                v.spu.base = memAlocar(0, 16384, 1);
            }
            else
            {
                v.magia = kVVCE;
                listaPor(Livre, i);
            }
        }
        (void)memAlocar(1, nStreams * 4u * 32u, 1); // nós dos retornos do disco (`59ca0`)
        m_leituras.clear();
        m_quadroTique = 0;
        m_ativo = true;
        if (!carregarTabelaEfeito()) std::fprintf(stderr, "[PX21-SOM-V81y] sem a tabela do eco: LIBSD.IRX nao achado\n"); // le ja na abertura, e nao no meio do jogo
    }

    void Alasd::quit()
    {
        if (!m_ativo) return;
        for (unsigned c = 0; c < 2; ++c)
        {
            m_motor.desligar(c, 0xFFFFFFu);
            m_motor.coreParam(c, ParamCore::VmixEL, 0);
            m_motor.coreParam(c, ParamCore::VmixER, 0);
            m_motor.coreParam(c, ParamCore::Attr, m_motor.coreParamLido(c, ParamCore::Attr) & ~0x80u);
            m_motor.coreParam(c, ParamCore::MvolL, 0);
            m_motor.coreParam(c, ParamCore::MvolR, 0);
        }
        m_ativo = false;
        if (m_ponte.liberarIop && m_iopBase) m_ponte.liberarIop(m_iopBase);
        m_iopBase = 0;
    }

    void Alasd::setReverb(const uint8_t *d) // `594e4`
    {
        const unsigned core = u32(d) ? 1u : 0u;
        Core &c = m_core[core];
        const uint32_t modo = u32(d + 4);
        if (c.efModo != modo)
        {
            c.efModo = modo;
            c.efProf[0] = u16(d + 8); c.efProf[1] = u16(d + 10);
            c.efAtraso = u32(d + 12); c.efRealim = u32(d + 16);
            c.bits |= 0xA0000000u;
            return;
        }
        if ((uint32_t(c.efProf[0]) | (uint32_t(c.efProf[1]) << 16)) != u32(d + 8))
        {
            c.efProf[0] = u16(d + 8); c.efProf[1] = u16(d + 10);
            c.bits |= 0x20000000u;
        }
    }

    void Alasd::transfer(uint32_t iop, uint32_t spu, uint32_t tam) // `595dc` (VoiceTrans canal 1)
    {
        if (!tam) return;
        std::vector<uint8_t> buf(tam);
        if (m_ponte.lerIop) m_ponte.lerIop(iop, buf.data(), tam);
        m_motor.escreverRam(spu >> 1, buf.data(), tam);
    }

    // PX21 V80tj: contagem de comandos para o diagnóstico (PX21_DIAG_SOM=1)


    void Alasd::transferirParaSom(uint32_t spuBytes, const uint8_t *dados, uint32_t tamanho)
    {
        std::lock_guard<std::mutex> trava(m_mutex);
        m_motor.escreverRam((spuBytes >> 1) & Motor::kMascara, dados, tamanho);
    }

    void Alasd::cmd(unsigned n, const uint8_t *d)
    {
        switch (n)
        {
        case 0: init(d); break;
        case 1: quit(); break;
        case 2: b32(52, memAlocar(u32(d), u32(d + 4), u32(d + 8))); break;           // MemAlloc
        case 3: b32(52, m_reg[u32(d) & 1u].baixo); b32(56, m_reg[u32(d) & 1u].alto); break; // MemGetState
        case 4: m_reg[u32(d) & 1u].direcao = u32(d + 4); break;                      // MemSetDirection
        case 5: b32(52, m_reg[u32(d) & 1u].direcao); break;                          // MemGetDirection
        case 6:                                                                      // MemRestore
        {
            Regiao &r = m_reg[u32(d) & 1u];
            const uint32_t dir = u32(d + 4), baixo = u32(d + 8), alto = u32(d + 12);
            if ((dir == 0u || dir == 2u) && int32_t(r.alto) < int32_t(alto)) r.alto = alto;
            if ((dir - 1u) < 2u && int32_t(baixo) < int32_t(r.baixo)) r.baixo = baixo;
            memEstatistica(r);
            break;
        }
        case 7:                                                                      // VoiceAlloc
        {
            uint32_t ret = 0;
            if (u32(d) == 0u && m_listas[Livre] >= 0)
            {
                const unsigned lv = unsigned(m_listas[Livre]);
                listaTira(lv);
                listaPor(Ocupada, lv);
                ret = m_log[lv].endereco;
            }
            b32(52, ret);
            break;
        }
        case 8:                                                                      // VoiceFree
        {
            const int lv = voz(u32(d));
            if (lv >= 0) { listaTira(unsigned(lv)); listaPor(Livre, unsigned(lv)); }
            break;
        }
        case 9:                                                                      // StreamAlloc
        {
            uint32_t ret = 0;
            const uint32_t tipo = u32(d);
            if (tipo == 0u && m_listas[StreamLivre] >= 0)
            {
                const unsigned lv = unsigned(m_listas[StreamLivre]);
                listaTira(lv); listaPor(StreamOcupada, lv);
                ret = m_log[lv].endereco;
            }
            else if (tipo == 1u && m_listas[Livre] >= 0)
            {
                const unsigned lv = unsigned(m_listas[Livre]);
                VozLog &v = m_log[lv];
                listaTira(lv);
                // `5ca90`: anel próprio (32 KiB no IOP, 16 KiB na RAM de som)
                v.iopTam = 0x8000u;
                v.iopBuf = m_ponte.alocarIop ? m_ponte.alocarIop(0x8000u) : 0u;
                bool ok = v.iopBuf != 0u;
                if (!ok) std::fprintf(stderr, "[PX21-SOM-V80zzg] musica: sem area de leitura (32 KB)\n"); // antes ficava muda sem aviso
                if (ok)
                {
                    v.iop.base = v.iopBuf; v.iop.tamanho = 0x8000u;
                    v.estadoMem[0] = m_reg[0].baixo; v.estadoMem[1] = m_reg[0].alto;
                    v.dirMem = 0;
                    v.spu.tamanho = 16384u;
                    v.spu.base = memAlocar(0, 16384, 0);
                    ok = v.spu.base != 0u;
                    if (!ok && m_ponte.liberarIop) { m_ponte.liberarIop(v.iopBuf); v.iopBuf = 0; }
                }
                if (ok) { v.magia = kVVCA; listaPor(StreamOcupada, lv); ret = v.endereco; }
                else listaPor(Livre, lv);
            }
            b32(52, ret);
            break;
        }
        case 10:                                                                     // StreamFree
        {
            const int lvi = voz(u32(d));
            if (lvi < 0) break;
            const unsigned lv = unsigned(lvi);
            VozLog &v = m_log[lv];
            listaTira(lv);
            if (v.magia == kVVCA)
            {
                v.magia = kVVCE;
                if (v.iopBuf && m_ponte.liberarIop) m_ponte.liberarIop(v.iopBuf);
                v.iopBuf = 0;
                Regiao &r = m_reg[0]; // MemRestore(região 0, estado guardado, direção 0)
                if (int32_t(r.alto) < int32_t(v.estadoMem[1])) r.alto = v.estadoMem[1];
                memEstatistica(r);
                v.spu.base = 0;
                listaPor(Livre, lv);
            }
            else
                listaPor(StreamLivre, lv);
            break;
        }
        case 11:                                                                     // SetVoice (`59390`)
        {
            const int lvi = voz(u32(d));
            if (lvi < 0) break;
            VozLog &v = m_log[size_t(lvi)];
            const uint16_t fl = u16(d + 4);
            if (fl & 8u)
            {
                if (u32(d + 24) == 0u || u32(d + 28) == 0xFFFFFFFFu) break;
                v.inicio = u32(d + 20);
                v.tamanho = u32(d + 24);
                v.a168 = u32(d + 28);
                v.eeSrc = u32(d + 32);
                v.eeTam = u32(d + 36);
                v.estado = 1;
                b32(636u + 4u * v.indice, v.endereco);
            }
            if (v.estado)
            {
                v.modo = u16(d + 6);
                v.sujo = uint16_t(v.sujo | fl);
            }
            if (fl & 2u) v.pitch = u16(d + 8);
            if (fl & 4u) { v.adsr[0] = u16(d + 14); v.adsr[0] = u16(d + 16); } // sic: o original grava os dois em +154
            if (fl & 1u) { v.vol[0] = s16(d + 10); v.vol[1] = s16(d + 12); }
            if (fl & 0x80u) v.extra = u16(d + 18);
            break;
        }
        case 12: setReverb(d); break;
        case 13: transfer(u32(d), u32(d + 4), u32(d + 8)); break;
        case 14:                                                                     // MasterVol
        {
            const uint16_t v = uint16_t(u32(d));
            for (unsigned c = 0; c < 2; ++c) { m_motor.coreParam(c, ParamCore::MvolL, v); m_motor.coreParam(c, ParamCore::MvolR, v); }
            break;
        }
        case 15:                                                                     // BlockTrans (CGs: parte das CGs)
        {
            
            b32(52, 0);
            break;
        }
        case 16:                                                                     // BlockVol
        {
            const uint16_t v = uint16_t(u32(d));
            m_motor.coreParam(1, ParamCore::BvolL, v);
            m_motor.coreParam(1, ParamCore::BvolR, v);
            break;
        }
        default: break;
        }
    }

    void Alasd::rpc(uint32_t funcao, const uint8_t *dados, uint32_t tamanho, uint8_t *resposta, uint32_t tamResposta)
    {
        std::lock_guard<std::mutex> trava(m_mutex);
        
        static unsigned porFuncao[32];
        if (diag() && porFuncao[std::min<uint32_t>(funcao, 31u)]++ < 4u)
        {
            char hex[200] = {0};
            for (uint32_t i = 0; i < std::min<uint32_t>(tamanho, 64u); ++i) std::snprintf(hex + 3 * i, 4, "%02x ", dados[i]);
        }
        if (m_tabelaEfeito.empty())
        {
            // LIBSD.IRX do jogo (mesma pasta MODULES que o IOP usa).
            const std::string caminho = m_ponte.caminhoLibsd;
            // PX21 V80ya: jogo instalado: so a tabela (dados/som/reverb.bin, 720 bytes a partir de 0x4E68 do LIBSD.IRX) e posta no lugar
            if (!m_ponte.caminhoReverb.empty())
                if (FILE *f = std::fopen(m_ponte.caminhoReverb.c_str(), "rb"))
                {
                    std::vector<uint8_t> t(720u);
                    if (std::fread(t.data(), 1, t.size(), f) == t.size()) { m_tabelaEfeito.assign(0x4E68u, 0u); m_tabelaEfeito.insert(m_tabelaEfeito.end(), t.begin(), t.end()); }
                    std::fclose(f);
                }
            if (m_tabelaEfeito.empty() && !caminho.empty())
                if (FILE *f = std::fopen(caminho.c_str(), "rb"))
                {
                    std::fseek(f, 0, SEEK_END);
                    const long n = std::ftell(f);
                    std::fseek(f, 0, SEEK_SET);
                    if (n > 0) { m_tabelaEfeito.resize(size_t(n)); if (std::fread(m_tabelaEfeito.data(), 1, size_t(n), f) != size_t(n)) m_tabelaEfeito.clear(); }
                    std::fclose(f);
                }
            if (m_tabelaEfeito.empty()) m_tabelaEfeito.resize(1);
        }
        std::vector<uint8_t> d(dados, dados + tamanho);
        d.resize(std::max<size_t>(d.size() + 64u, 1088u), 0);
        if (funcao < 17u)
            cmd(funcao, d.data());
        else
        {
            // `5a55c`: toda função >= 17 é lista {cmd, tamanho em meias palavras, dados} até um cmd >= 17; o servidor
            // lê até esse fim sem olhar o tamanho enviado (aqui limitado ao buffer copiado).
            size_t p = 0;
            while (p + 8u <= d.size())
            {
                const uint16_t c = u16(&d[p]), n = u16(&d[p + 2]);
                p += 4;
                if (c >= 17u)
                {
                    const uint32_t valor = u32(&d[p]);
                    if (valor) b32(8, valor);
                    break;
                }
                cmd(c, &d[p]);
                p += size_t(n) * 2u;
            }
        }
        if (resposta && tamResposta)
        {
            const uint32_t n = std::min(tamResposta, kBloco);
            std::memcpy(resposta, m_bloco, n);
            if (tamResposta > n) std::memset(resposta + n, 0, tamResposta - n);
        }
    }

    // ------------------------------------------------------------------ tique de 10 ms
    void Alasd::tiqueCore(unsigned nc) // `5b2c8`
    {
        Core &c = m_core[nc];
        if (nc == 0u)
        {
            // `5bee0`: retornos das transferências (`5be4c`)
            for (const Core::Transf &t : c.transfFeitas)
            {
                VozLog &v = m_log[t.lv];
                if (t.seq == v.seq)
                {
                    v.spu.cheio += int32_t(t.tamanho);
                    v.iop.livre += int32_t(t.tamanho);
                }
                if (v.pendentes) --v.pendentes;
                if (v.iop.livre > int32_t(v.iop.tamanho)) v.iop.livre = int32_t(v.iop.tamanho);
                if (v.spu.cheio > int32_t(v.spu.tamanho)) v.spu.cheio = int32_t(v.spu.tamanho);
            }
            c.transfFeitas.clear();
        }
        b32(32u + 4u * nc, 0); // BlockTransStatus (sem transferência em bloco nativa ainda)
        if (c.koff)
        {
            m_motor.desligar(nc, c.koff);
            c.tocando &= ~c.koff;
            c.koff = 0;
        }
        for (int i = c.ocupadas; i >= 0; i = m_fis[size_t(i)].prox)
        {
            VozFis &p = m_fis[size_t(i)];
            if (p.volAtual[0] != p.alvo[0])
            {
                const int16_t atual = int16_t(m_motor.volx(nc, p.voz, 0));
                if (varredura(p, 0, p.alvo[0], atual)) p.volAtual[0] = p.alvo[0];
                p.sujo |= 1u;
            }
            if (p.volAtual[1] != p.alvo[1])
            {
                const int16_t atual = int16_t(m_motor.volx(nc, p.voz, 1));
                if (varredura(p, 1, p.alvo[1], atual)) p.volAtual[1] = p.alvo[1];
                p.sujo |= 2u;
            }
            if (p.sujo & 0x7FFFFFFFu)
            {
                aplicarLote(p);
                p.sujo &= 0x80000000u;
            }
            if (p.pausado || (c.kon & p.mascara)) continue;
            if (p.sujo & 0x80000000u) { p.sujo &= 0x7FFFFFFFu; continue; }
            const uint32_t e = entradaBloco(p);
            p.envx = int16_t(m_motor.envx(nc, p.voz));
            b16(e + 4u, uint16_t(p.envx));
            if (!(c.tocando & p.mascara) || p.tamanho == 0u) continue;
            p.nax = m_motor.nax(nc, p.voz) << 1;
            if (p.nax < 0x5010u) { p.envx = 0; b16(e + 4u, 0); }
            if (p.ssa < p.nax) b32(e + 8u, ((p.nax - p.ssa) << 12) / p.tamanho);
            else b32(e + 8u, p.ssa);
        }
        if (c.bits & 0x20000000u)
        {
            c.bits &= ~0x20000000u;
            m_motor.coreParam(nc, ParamCore::EvolL, c.efProf[0]);
            m_motor.coreParam(nc, ParamCore::EvolR, c.efProf[1]);
        }
        if (c.bits & 0x80000000u)
        {
            c.bits &= 0x7FFFFFFFu;
            setEffectAttr(nc);
        }
        if (c.bits & 0x40000000u)
        {
            c.bits &= ~0x40000000u;
            m_motor.coreParam(nc, ParamCore::VmixEL, c.bits);
            m_motor.coreParam(nc, ParamCore::VmixER, c.bits);
        }
        if (c.kon)
        {
            m_motor.ligar(nc, c.kon);
            c.tocando |= c.kon;
            c.kon = 0;
        }
    }

    void Alasd::tiqueVozes() // `5d0a4`
    {
        const auto acabou = [&](const VozLog &v) {
            return v.fisL < 0 || m_fis[size_t(v.fisL)].envx == 0;
        };
        for (int i = m_listas[StreamOcupada]; i >= 0;)
        {
            const unsigned lv = unsigned(i);
            VozLog &v = m_log[lv];
            i = v.prox;
            if (!v.estado) continue;
            aplicarLogica(lv);
            if (v.estado == 1u) continue;
            if (acabou(v))
            {
                if (v.pendentes == 0u) liberarLogica(lv);
                continue;
            }
            VozFis &l = m_fis[size_t(v.fisL)];
            const uint32_t s4 = l.nax;
            const unsigned s5 = v.flags & 1u;
            iopParaSpu(lv);
            lerDisco(lv);
            if (l.sujo & 0x80000000u)
            {
                bool pronto;
                if (v.spu.cheio < int32_t(v.spu.tamanho))
                    pronto = v.spu.cheio >= 2048 && (v.flags & 8u);
                else
                    pronto = true;
                if (pronto && !(v.flags & 0x10u))
                {
                    fisPausar(l, false);
                    if (v.fisR >= 0 && (m_fis[size_t(v.fisR)].sujo & 0x80000000u))
                        fisPausar(m_fis[size_t(v.fisR)], false);
                }
                continue;
            }
            if (s4 < v.spu.base) continue;
            int64_t s2 = (s4 < v.spu.a8) ? int64_t(s4) + l.tamanho - v.spu.a8 : int64_t(s4) - v.spu.a8;
            if (s2 < 0) s2 = 0;
            v.spu.cheio -= int32_t(s2 << s5);
            v.spu.livre += int32_t(s2 << s5);
            v.spu.a8 = s4;
            if (s2 == 0) continue;
            if (v.spu.livre > int32_t(v.spu.tamanho) || v.spu.cheio < 0)
            {
                if (!(v.flags & 8u))
                {
                    fisPausar(l, true);
                    l.sujo |= 0x80000000u;
                    if (v.fisR >= 0)
                    {
                        VozFis &r = m_fis[size_t(v.fisR)];
                        fisPausar(r, true);
                        r.sujo |= 0x80000000u;
                    }
                }
                v.spu.livre = int32_t(v.spu.tamanho);
                v.spu.cheio = 0;
            }
        }
        for (int i = m_listas[Ocupada]; i >= 0;)
        {
            const unsigned lv = unsigned(i);
            VozLog &v = m_log[lv];
            i = v.prox;
            if (!v.estado) continue;
            aplicarLogica(lv);
            if (v.estado == 1u) continue;
            if (acabou(v)) liberarLogica(lv);
        }
    }

    void Alasd::tique() // `5d4f0`
    {
        // `59e10`: leituras do disco prontas
        std::vector<Leitura> prontas;
        prontas.swap(m_leituras);
        for (const Leitura &l : prontas)
        {
            marcarEspera(l.lv, false);
            leituraPronta(l.lv, l.seq, l.bytes, l.fim);
        }
        tiqueVozes();
        tiqueCore(0);
        tiqueCore(1);
    }

    static uint64_t g_mistMaxUs, g_mistChamadas;

    void Alasd::misturarSomando(int16_t *saida, size_t quadros)
    {
        const auto t0 = std::chrono::steady_clock::now();
        struct Medir { std::chrono::steady_clock::time_point t0; size_t q; ~Medir() {
            const uint64_t us = uint64_t(std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now() - t0).count());
            g_mistMaxUs = std::max(g_mistMaxUs, us);    } } medir{t0, quadros};
        std::lock_guard<std::mutex> trava(m_mutex);
        if (!m_ativo) return;
        if (m_mistura.size() < quadros * 2u) m_mistura.resize(quadros * 2u);
        size_t feito = 0;
        while (feito < quadros)
        {
            if (m_quadroTique == 0u) tique();
            const size_t n = std::min<size_t>(quadros - feito, kQuadrosTique - m_quadroTique);
            m_motor.misturar(m_mistura.data() + feito * 2u, n);
            feito += n;
            m_quadroTique = uint32_t((m_quadroTique + n) % kQuadrosTique);
        }
        if (diag())
        {
            // Diagnóstico da cadeia inteira a cada ~2 s: pedidos -> comandos -> vozes -> mistura.
            static uint64_t ultimo = 0;
            const Motor::Contas &k = m_motor.contas();
            if (k.quadros - ultimo >= 96000u)
            {
                ultimo = k.quadros;
                
                for (unsigned c = 0; c < 2; ++c)
                g_mistMaxUs = 0;
            }
        }
        for (size_t i = 0; i < quadros * 2u; ++i)
            saida[i] = int16_t(std::clamp<int32_t>(int32_t(saida[i]) + m_mistura[i], -32768, 32767));
    }

    // ------------------------------------------------------------------ instância
    namespace { std::unique_ptr<Alasd> g_alasd; std::atomic<Alasd *> g_alasdPtr{nullptr}; }
    Alasd *alasd() noexcept { return g_alasdPtr.load(std::memory_order_acquire); }
    void criarAlasd(Ponte ponte)
    {
        if (g_alasd) return;
        g_alasd = std::make_unique<Alasd>(std::move(ponte));
        g_alasdPtr.store(g_alasd.get(), std::memory_order_release);
    }
    bool somNativoLigado() noexcept
    {
        // PX21 V80tj: padrão LIGADO (conferido igual ao antigo em 3 repetições: início, combate, CG); PX21_SOM_NATIVO=0 volta ao IOP.
        // PX21 V80ya: o IOP saiu do jogo; o som e sempre o nativo (PX21_SOM_NATIVO=0 nao existe mais)
        static const bool ligado = [] { const bool on = true;
            return on; }();
        return ligado;
    }
}
