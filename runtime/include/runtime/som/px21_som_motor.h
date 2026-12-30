#pragma once
// PX21 V80tj (etapa 11, parte 3): motor de vozes nativo do som.
//
// O jogo guarda os sons no formato da SPU2 (amostras ADPCM de 16 bytes/28 amostras, envelopes ADSR de
// 2x16 bits, pitch 4.12, volumes com varredura) e o driver do jogo (ALASD) fala em vozes, máscaras e
// endereços na memória de som. Este motor toca esse formato direto no PC: não há registradores
// mapeados, IOP, LIBSD nem relógio do console. Quem chama (o ALASD nativo, px21_som_alasd.h) usa
// funções com nome (pitch, adsr, ligar...). A mistura roda na thread de áudio, em blocos de 10 ms
// (480 quadros a 48 kHz), com o tique do driver entre os blocos (mesmo ritmo do relógio de 10 ms do
// ALASD original).
//
// As regras de som (decodificação ADPCM, ADSR, varredura, ruído, PMON, reverb, MMIX/Ext/AVOL) são as
// mesmas da SPU2 que já tocava o jogo (iop_spu2.cpp, V49..V80aw), portadas sem os registradores.
// Portável (sem SIMD/SO): serve para Windows/Linux/mac/ARM.
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <memory>
#include <vector>

namespace px21som
{
    // Parâmetros de voz (mesma numeração do libsd: reg << 8).
    enum class ParamVoz : uint8_t { VolL = 0, VolR = 1, Pitch = 2, Adsr1 = 3, Adsr2 = 4 };
    // Parâmetros do core.
    enum class ParamCore : uint8_t
    {
        Mmix, Attr, MvolL, MvolR, EvolL, EvolR, AvolL, AvolR, BvolL, BvolR,
        Pmon, Non, VmixL, VmixR, VmixEL, VmixER, // máscaras de 24 bits
    };

    class Motor
    {
    public:
        // PX21 V80zzg (usuario 25/12/2026: "nem musica toda e nem os inimigos fazem som", falha que ja vem do original): a RAM de som do PS2 tem
        // 2 MiB e a fase seguinte carrega os sons dela com os da atual ainda na memoria; na 33_02 pedia 407552 bytes com 311280 livres
        // (alMemAlloc falhava em toda partida) e o pacote inteiro ficava mudo. No PC: 64 MiB de ENDERECOS; o sistema so entrega memoria de verdade
        // as paginas em que o jogo grava (calloc), entao ocupa o que os sons usam. Tem de ser potencia de 2 (kMascara).
        static constexpr uint32_t kPalavras = 1u << 25; // 64 MiB em palavras de 16 bits
        static constexpr uint32_t kBytes = kPalavras * 2u;
        static constexpr uint32_t kMascara = kPalavras - 1u;
        static constexpr unsigned kTaxa = 48000u;

        Motor();
        void reiniciar();

        // Memória de som (endereços em palavras de 16 bits, como o hardware e o driver).
        void escreverRam(uint32_t endereco, const uint8_t *dados, uint32_t bytes);
        void lerRam(uint32_t endereco, uint8_t *dados, uint32_t bytes) const;

        // Voz.
        void vozParam(unsigned core, unsigned voz, ParamVoz p, uint16_t valor) noexcept;
        [[nodiscard]] uint16_t vozParamLido(unsigned core, unsigned voz, ParamVoz p) const noexcept;
        void vozInicio(unsigned core, unsigned voz, uint32_t ssa) noexcept;   // SSA
        void vozLoop(unsigned core, unsigned voz, uint32_t lsa) noexcept;     // LSAX (fixa o loop da próxima nota)
        void ligar(unsigned core, uint32_t mascara) noexcept;                 // KON
        void desligar(unsigned core, uint32_t mascara) noexcept;              // KOFF
        [[nodiscard]] uint16_t envx(unsigned core, unsigned voz) const noexcept;
        [[nodiscard]] uint16_t volx(unsigned core, unsigned voz, unsigned lado) const noexcept;
        [[nodiscard]] uint32_t nax(unsigned core, unsigned voz) const noexcept;
        [[nodiscard]] uint32_t endx(unsigned core) const noexcept { return m_cores[core & 1u].endx; }

        // Core.
        void coreParam(unsigned core, ParamCore p, uint32_t valor) noexcept;
        [[nodiscard]] uint32_t coreParamLido(unsigned core, ParamCore p) const noexcept;
        // Reverb: ESA/EEA e os 22 endereços (dAPF1..mRAPF2, na ordem do hardware), 10 coeficientes
        // (vIIR, vCOMB1..4, vWALL, vAPF1, vAPF2, vLIN, vRIN).
        void reverbInicio(unsigned core, uint32_t esa) noexcept;
        void reverbFim(unsigned core, uint32_t eea) noexcept;
        void reverbEndereco(unsigned core, unsigned indice, uint32_t valor) noexcept;
        void reverbCoef(unsigned core, unsigned indice, int16_t valor) noexcept;

        // Mistura n quadros estéreo intercalados (int16).
        void misturar(int16_t *saida, size_t quadros) noexcept;

        // Contadores (para conferência automática).
        struct Contas { uint64_t quadros = 0, pico = 0; };
        [[nodiscard]] const Contas &contas() const noexcept { return m_contas; }

    private:
        enum class Fase : uint8_t { Desligada, Ataque, Decaimento, Sustentacao, Liberacao };
        struct Rampa { int32_t nivel = 0; uint32_t contador = 0; };
        struct Voz
        {
            uint16_t vol[2]{}, pitch = 0, adsr1 = 0, adsr2 = 0;
            uint32_t ssa = 0, lsa = 0, nax = 0;
            bool lsaEscrito = false, lsaFixo = false;
            uint8_t flags = 0;
            std::array<int16_t, 28> bloco{};
            unsigned posicao = 28;
            int32_t ant1 = 0, ant2 = 0;
            std::array<int32_t, 8> historico{};
            uint32_t contadorPitch = 0;
            Fase fase = Fase::Desligada;
            Rampa envelope, volume[2];
        };
        struct Core
        {
            std::array<Voz, 24> vozes{};
            uint32_t endx = 0;
            uint16_t mmix = 0, attr = 0, mvol[2]{}, evol[2]{}, avol[2]{}, bvol[2]{};
            bool avolEscrito = false;
            uint32_t pmon = 0, non = 0, vmixL = 0, vmixR = 0, vmixEL = 0, vmixER = 0;
            Rampa mestre[2];
            int32_t ruido = 1, tempoRuido = 0;
            uint32_t esa = 0, eea = 0;
            std::array<uint32_t, 22> rvEnd{};
            std::array<int16_t, 10> rvCoef{};
            uint32_t cursorReverb = 0;
            bool faseReverb = false;
            int32_t rvInL = 0, rvInR = 0, rvOutL = 0, rvOutR = 0, rvAntL = 0, rvAntR = 0;
            int32_t saidaL = 0, saidaR = 0;
        };

        void decodificar(Voz &v) noexcept;
        int32_t proximaAmostra(Core &c, unsigned indice, Voz &v) noexcept;
        static void passoEnvelope(Voz &v) noexcept;
        static void passoVarredura(Rampa &r, uint16_t valor) noexcept;
        [[nodiscard]] static int32_t volumeDe(const Rampa &r, uint16_t valor) noexcept;
        [[nodiscard]] static int32_t interpolar(const Voz &v) noexcept;
        void passoRuido(Core &c) noexcept;
        void reverb(Core &c, int32_t inL, int32_t inR, int32_t &outL, int32_t &outR) noexcept;
        [[nodiscard]] uint32_t rvIndice(const Core &c, uint32_t desloc, int32_t delta) const noexcept;
        [[nodiscard]] int32_t rvLer(const Core &c, uint32_t desloc, int32_t delta = 0) const noexcept;
        void rvGravar(const Core &c, uint32_t desloc, int32_t valor) noexcept;
        void misturarUm(int32_t &esq, int32_t &dir) noexcept;

        struct Solta { void operator()(uint16_t *p) const noexcept { std::free(p); } };
        static uint16_t *reservar(); // V80zzg: zerada; as paginas so existem depois de gravadas
        std::unique_ptr<uint16_t[], Solta> m_ram;
        std::array<Core, 2> m_cores{};
        Contas m_contas;
    };
}
