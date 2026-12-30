#pragma once
// PX21 V80ya (etapa 16, parte 3): disco do jogo no PC (o que sobrou do leitor de CD do IOP). Ver px21_disco_pc.cpp.
#include <cstdint>
#include <memory>
#include <string>
namespace ps2x::iop { class IopHost; }
namespace ps2x::iop::detail
{
    class DiscoPc
    {
    public:
        explicit DiscoPc(IopHost &host);
        ~DiscoPc();
        void reset();
        bool lerSetores(uint32_t lsn, uint32_t setores, uint8_t *saida); // setores de 2048 bytes num buffer do PC
        bool buscarArquivo(const std::string &nome, uint8_t *saida32);    // sceCdlFILE de 32 bytes
    private:
        class Impl;
        std::unique_ptr<Impl> m_impl;
    };
}
