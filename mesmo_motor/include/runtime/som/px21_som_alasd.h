#pragma once
// PX21 V80tj (etapa 11, parte 4): driver de som do jogo (ALASD, "Argonaut_Audio_Driver", 26/09/2006) nativo.
//
// O EE fala com o driver pelo RPC sid 0x01212121 (17 comandos + listas) e lê de volta um bloco de estado de
// 832 bytes. Aqui o RPC é atendido direto no PC (sem IOP, LIBSD nem SPU2 imitada): as mesmas estruturas do
// driver (vozes lógicas, vozes físicas por core, regiões de memória, anéis de stream) reescritas em C++ a
// partir da desmontagem (mapa em REESCRITA_PC/som/MAPA_ALASD.md, com o endereço de cada rotina), e as
// chamadas ao LIBSD viram chamadas ao motor de vozes nativo (px21_som_motor.h).
//
// Ritmo: o driver original tem um relógio de 10 ms (timrman) que aplica as mudanças das vozes. Aqui o tique
// roda na thread de áudio a cada 480 quadros (10 ms a 48 kHz), entre os blocos de mistura. Um mutex separa o
// RPC (thread do jogo) do tique/mistura (thread de áudio).
//
// Memória do IOP: o EE manda os bancos de amostras por DMA para endereços que o próprio driver devolve
// (MemAlloc na região 1). Esses endereços continuam sendo da RAM do IOP (só memória, sem a CPU do IOP), lida
// pelas funções em Ponte. Os streams de música são lidos do disco (GAME.WAD) pela posição absoluta, como o
// CDARB em modo CD.
#include "runtime/som/px21_som_motor.h"

#include <cstdint>
#include <functional>
#include <mutex>
#include <string>
#include <vector>

namespace px21som
{
    struct Ponte
    {
        std::function<uint32_t(uint32_t)> alocarIop;                         // AllocSysMemory (0 = falhou)
        std::function<void(uint32_t)> liberarIop;                            // FreeSysMemory
        std::function<uint32_t()> maiorLivreIop;                             // QueryMaxFreeMemSize
        std::function<bool(uint32_t, void *, uint32_t)> lerIop;              // RAM do IOP -> PC
        std::function<bool(uint32_t, const void *, uint32_t)> gravarIop;     // PC -> RAM do IOP
        std::function<bool(uint32_t, uint32_t, void *)> lerSetores;          // disco: lsn, setores, destino
        std::string caminhoReverb; // PX21 V80ya: dados/som/reverb.bin (jogo instalado)
        std::string caminhoLibsd;                                            // MODULES/LIBSD.IRX do jogo (presets de reverb)
    };

    class Alasd
    {
    public:
        static constexpr uint32_t kSid = 0x01212121u;
        static constexpr uint32_t kBloco = 832u;

        explicit Alasd(Ponte ponte);

        // RPC: função 0..16 ou 17 (lista). `dados` é o que o EE mandou. Devolve o bloco de 832 B.
        void rpc(uint32_t funcao, const uint8_t *dados, uint32_t tamanho, uint8_t *resposta, uint32_t tamResposta);

        // Thread de áudio: soma a saída do som em `saida` (estéreo intercalado), rodando os tiques de 10 ms.
        void misturarSomando(int16_t *saida, size_t quadros);
        // PX21 V80tj: cópia para a RAM de som vinda de fora do driver (o CDARB lê amostras do disco direto para a
        // RAM de som com o VoiceTrans do LIBSD; aqui ela cai direto no motor nativo).
        void transferirParaSom(uint32_t spuBytes, const uint8_t *dados, uint32_t tamanho);

        [[nodiscard]] bool iniciado() const noexcept { return m_ativo; }

    private:
        // --- regiões de memória (`5c598`/`5c5e4`/`5c714`) ---
        struct Regiao { uint32_t base = 0, inicio = 0, baixo = 0, fim = 0, alto = 0, indice = 0, direcao = 1; };
        uint32_t memAlocar(unsigned regiao, uint32_t tamanho, uint32_t direcao);
        void memEstatistica(const Regiao &r);

        // --- vozes físicas (132 B no original; `5a728`) ---
        struct Entrada { uint8_t funcao; uint16_t codigo; uint32_t valor; };
        struct VozFis
        {
            uint32_t endereco = 0;                // endereço no IOP (só para ordem/identidade)
            int ant = -1, prox = -1;              // lista do core
            unsigned core = 0, voz = 0;
            uint32_t mascara = 0;
            uint16_t pausado = 0;                 // +12: pitch guardado enquanto pausada
            uint32_t tamanho = 0;                 // +20
            uint32_t sujo = 0;                    // +24
            uint32_t nax = 0;                     // +32
            std::vector<Entrada> lote;            // +36/+40 (ProcBatchEx)
            int16_t alvo[2]{}, volAtual[2]{};      // +104/+106, +120/+122
            uint16_t varre[2]{};                  // +108/+110
            uint16_t pitch = 0;                   // +112
            int16_t envx = 0;                     // +114
            uint16_t adsr[2]{};                   // +116/+118
            uint32_t ssa = 0, lsax = 0;           // +124, +128
        };
        struct Core
        {
            int livres = -1, ocupadas = -1;       // +4, +12 (índices em m_fis)
            unsigned indice = 0;                  // +24
            uint32_t tocando = 0, kon = 0, koff = 0, bits = 0; // +28, +32, +36, +40
            // efeito (0x60230/0x60270): modo, profundidade L/R, atraso, realimentação
            uint32_t efModo = 0; uint16_t efProf[2]{}; uint32_t efAtraso = 0, efRealim = 0;
            uint32_t eeaBytes = 0x1FFFFFu;
            struct Transf { uint32_t lv, seq, tamanho; };
            std::vector<Transf> transfFeitas;     // +44: transferências prontas (chamadas no próximo tique)
        };
        std::vector<VozFis> m_fis;                // 48 (24 por core)
        int fisAlocar(unsigned core);
        void fisLiberarDe(unsigned lv);           // `5af28`
        bool fisAlocarPara(unsigned lv, unsigned canais, bool core1); // `5ac74`
        void lote(VozFis &p, uint8_t funcao, uint16_t codigo, uint32_t valor); // `5b90c`
        void fisVolume(VozFis &p, int16_t l, int16_t r); // `5ba28`
        void fisPitch(VozFis &p, uint16_t pitch);         // `5bc18`
        void fisPausar(VozFis &p, bool pausar);           // `5b98c`
        void fisSsa(VozFis &p, uint32_t ssa, uint32_t tamanho, uint32_t delta); // `5bc84`
        void fisLsax(VozFis &p, uint32_t lsa);            // `5bcdc`
        void fisAdsr(VozFis &p, uint16_t a1, uint16_t a2); // `5bd2c`
        void fisLigar(VozFis &p, bool esperarDados);      // `5b6f0`
        void fisDesligar(VozFis &p);                      // `5b7b0`
        void fisReverb(VozFis &p, bool ligado);           // `5b88c`
        bool varredura(VozFis &p, unsigned lado, int16_t alvo, int16_t atual); // `5b0fc`
        void aplicarLote(VozFis &p);
        uint32_t entradaBloco(const VozFis &p) const { return 60u + 12u * (p.voz + 24u * p.core); }

        // --- vozes lógicas (180 B; `5c93c`) ---
        struct Anel { int32_t cheio = 0, livre = 0; uint32_t a8 = 0, leitura = 0, escrita = 0, base = 0, ptr = 0, tamanho = 0; };
        struct VozLog
        {
            uint32_t endereco = 0;                // ponteiro que o EE recebe (IOP)
            int ant = -1, prox = -1, lista = -1;
            uint32_t magia = 0;                   // +8: 'VVCS' stream, 'VVCE' efeito, 'VVCA' efeito com anel
            uint32_t seq = 0;                     // +12
            int fisL = -1, fisR = -1;             // +16, +20
            Anel iop, spu;                        // +24 (RAM do IOP), +56 (RAM de som)
            uint32_t iopBuf = 0, iopTam = 0;      // +44/+48 (alocação do sysmem p/ VVCA)
            uint32_t flags = 0, estado = 0;       // +88, +92
            uint32_t arquivo = 0;                 // +96
            uint32_t inicio = 0, tamanho = 0, eeSrc = 0, eeTam = 0, pos = 0; // +100,+104,+108,+112,+116
            uint32_t pendentes = 0;               // +120
            unsigned indice = 0;                  // +136
            uint16_t sujo = 0, modo = 0, pitch = 0; // +144, +146, +148
            int16_t vol[2]{};                     // +150/+152
            uint16_t adsr[2]{}, extra = 0;        // +154/+156, +158
            uint32_t a168 = 0;                    // +168
            uint32_t estadoMem[2]{};              // +128 (restauração da região do anel)
            uint32_t dirMem = 0;                  // +124
        };
        std::vector<VozLog> m_log;                // 48
        enum Lista { Livre = 0, Ocupada, StreamLivre, StreamOcupada, NListas };
        int m_listas[NListas] = {-1, -1, -1, -1};
        void listaPor(int lista, unsigned lv);    // `597d4` (entra na frente)
        void listaTira(unsigned lv);              // `59800`
        int voz(uint32_t endereco) const;
        void aplicarLogica(unsigned lv);          // `5cc08`
        void zerarAneis(unsigned lv, uint32_t arquivo); // `5d41c`
        void liberarLogica(unsigned lv);
        void lerDisco(unsigned lv);               // `5a23c`
        void iopParaSpu(unsigned lv);             // `5c098`
        void eeParaAnel(unsigned lv, uint32_t src, uint32_t tam); // `5c32c`
        void marcarEspera(unsigned lv, bool esperando); // `5c4e0`
        void leituraPronta(unsigned lv, uint32_t seq, uint32_t bytes, bool fimDeArquivo); // `59ec4`/`5a054`
        struct Leitura { unsigned lv; uint32_t seq, bytes; bool fim; };
        std::vector<Leitura> m_leituras;          // global+288 (prontas, tratadas no próximo tique)

        // --- comandos ---
        void cmd(unsigned n, const uint8_t *d);
        void init(const uint8_t *d);
        void quit();
        void setReverb(const uint8_t *d);
        void transfer(uint32_t iop, uint32_t spu, uint32_t tam);
        void setEffectAttr(unsigned core);
        void clearEffectArea(unsigned core, uint32_t modo);

        // --- tique de 10 ms (`5d4f0`) ---
        void tique();
        void tiqueVozes();                        // `5d0a4`
        void tiqueCore(unsigned core);            // `5b2c8`

        // bloco de estado (832 B)
        uint32_t b32(uint32_t off) const;
        void b32(uint32_t off, uint32_t v);
        void b16(uint32_t off, uint16_t v);

        Ponte m_ponte;
        Motor m_motor;
        std::mutex m_mutex;
        bool m_ativo = false;
        uint8_t m_bloco[kBloco]{};
        Regiao m_reg[2];
        Core m_core[2];
        uint32_t m_flags = 0, m_seq = 0, m_iopBase = 0;
        uint32_t m_quadroTique = 0;               // quadros misturados desde o último tique
        std::vector<int16_t> m_mistura;
        std::vector<uint8_t> m_tabelaEfeito;      // presets de reverb do LIBSD.IRX do usuário
        bool carregarTabelaEfeito();
    };

    // Instância global (criada pelo runtime quando PX21_SOM_NATIVO não é 0).
    Alasd *alasd() noexcept;
    void criarAlasd(Ponte ponte);
    bool somNativoLigado() noexcept;
}
