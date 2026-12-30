// PX21 V80ya (21/12/2026), etapa 16 parte 3: o IOP saiu do jogo. Esta e a peca do PC que ficou no lugar do subsistema do IOP (mesma
// interface, ps2x/iop/iop_subsystem.h), sem o imitador do processador, dos modulos (.IRX) nem da SPU2. Faz so o que o EE ainda usa:
//  - memoria de troca de 2 MB (a "RAM do IOP"): pacotes do SIF e a area de amostras do som nativo; mesmo reservador e mesmos
//    enderecos de antes (primeiro encaixe entre 0x120000 e 0x1F0000);
//  - disco do jogo (px21_disco_pc): busca de arquivo e leitura de setores;
//  - LOADFILE (sid 0x80000006): versao, carregar/parar/descarregar. Modulo nenhum roda: o runtime responde cada um com um id
//    ficticio (som, disco, Bink, cartao e controle sao atendidos no PC) e um nome desconhecido gera aviso no log.
// Portavel (C++17/20 padrao, sem dependencia de sistema). O codigo antigo esta em iop_subsystem.cpp.antes_V80ya e em emulator/.
#include "ps2x/iop/iop_subsystem.h"
#include "px21_disco_pc.h"
#include "ps2x/iop/ps2_path.h"
#include <algorithm>
#include <array>
#include <cstdio>
#include <cstring>
#include <unordered_set>
#include <vector>

namespace ps2x::iop
{
    namespace
    {
        constexpr uint32_t kRam = 2u * 1024u * 1024u, kHeapBase = 0x00120000u, kHeapLimite = 0x001F0000u;
        uint32_t alinhar(uint32_t v, uint32_t a) { return (v + a - 1u) & ~(a - 1u); }
        uint32_t fisico(uint32_t a) { return a & 0x001FFFFFu; }
    }

    class IopSubsystem::Impl
    {
    public:
        explicit Impl(IopHost &h) : host(h), disco(h), ram(kRam, 0u) {}
        struct Bloco { uint32_t endereco, tamanho; };
        IopHost &host;
        detail::DiscoPc disco;
        std::vector<uint8_t> ram;
        std::vector<Bloco> blocos;
        std::unordered_set<int32_t> parados; // LOADFILE: descarregar so depois de parar (como antes)
        int32_t proximoId = 0x7B00;

        bool faixa(uint32_t a, size_t n) const
        {
            const bool seg = a < kRam || (a >= 0x80000000u && a < 0x80200000u) || (a >= 0xA0000000u && a < 0xA0200000u);
            return seg && fisico(a) <= kRam && n <= kRam - fisico(a);
        }
        void aviso(const char *texto)
        {
            static unsigned n = 0;
            if (n++ < 16u) std::fprintf(stderr, "[PX21-IOP-V80ya] AVISO: %s (o IOP nao existe mais; respondido no PC)\n", texto);
        }
        RpcResult loadfile(const RpcRequest &q, IopSubsystem &dono)
        {
            std::array<uint32_t, 2> resp{0xFFFFFFFFu, 0xFFFFFFFFu};
            const uint32_t tamResp = (q.function == 7u || q.function == 0u || q.function == 6u) ? 8u : 4u;
            if (q.receive.size < tamResp || q.receive.address == 0u) return {};
            std::array<uint8_t, 512> pacote{};
            const auto ler = [&](uint32_t minimo) {
                return q.send.size >= minimo && q.send.address && host.readGuest(q.send.address, pacote.data(), std::min<size_t>(q.send.size, pacote.size()));
            };
            const auto palavra = [&](size_t o) { uint32_t v = 0; std::memcpy(&v, pacote.data() + o, 4); return v; };
            switch (q.function)
            {
            case 0xFFu: resp[0] = 0x30303033u; break; // versao "3000" (protocolo com parar/descarregar)
            case 0u: case 6u: // carregar (arquivo / buffer)
                if (ler(260u))
                {
                    ModuleLoadResult r{};
                    if (q.function == 6u) r = dono.loadModuleBuffer(palavra(0), nullptr, 0u);
                    else
                    {
                        const char *nome = reinterpret_cast<const char *>(pacote.data() + 8u);
                        const void *fim = std::memchr(nome, 0, 252u);
                        if (fim) r = dono.loadModule(std::string_view(nome, static_cast<const char *>(fim) - nome));
                    }
                    resp[0] = uint32_t(r.moduleId); resp[1] = uint32_t(r.startResult);
                }
                break;
            case 7u: // parar
                if (ler(8u) && palavra(4) == 0u) { const int32_t id = int32_t(palavra(0)); parados.insert(id); resp[0] = uint32_t(id); resp[1] = 1u; }
                break;
            case 8u: // descarregar
                if (ler(4u) && parados.erase(int32_t(palavra(0)))) resp[0] = 0u;
                break;
            default: aviso("funcao do LOADFILE desconhecida"); break;
            }
            if (!host.writeGuest(q.receive.address, resp.data(), tamResp)) return {};
            RpcResult r{};
            r.handled = true; r.resultAddress = q.receive.address; r.signalCompletion = true;
            r.signalNowaitCompletion = (q.mode & 1u) != 0u; r.serverDispatchPolicy = ServerDispatchPolicy::Suppress;
            return r;
        }
    };

    IopSubsystem::IopSubsystem(IopHost &host) : m_impl(std::make_unique<Impl>(host)) {}
    IopSubsystem::~IopSubsystem() = default;
    IopSubsystem::IopSubsystem(IopSubsystem &&) noexcept = default;
    IopSubsystem &IopSubsystem::operator=(IopSubsystem &&) noexcept = default;

    void IopSubsystem::reset()
    {
        m_impl->disco.reset(); m_impl->blocos.clear(); m_impl->parados.clear();
        std::fill(m_impl->ram.begin(), m_impl->ram.end(), uint8_t{0});
    }
    // o runtime ja responde todos os modulos do jogo com id ficticio; um nome que chegue aqui e desconhecido: id ficticio e aviso
    ModuleLoadResult IopSubsystem::loadModule(std::string_view path, const void *, uint32_t)
    {
        std::fprintf(stderr, "[PX21-IOP-V80ya] AVISO: modulo %.*s pedido ao IOP: nao existe mais, respondido com id ficticio\n", int(path.size()), path.data());
        return {true, m_impl->proximoId++, 0};
    }
    ModuleLoadResult IopSubsystem::loadModuleBuffer(uint32_t, const void *, uint32_t)
    {
        m_impl->aviso("modulo de buffer pedido ao IOP");
        return {true, m_impl->proximoId++, 2};
    }
    bool IopSubsystem::stopModule(int32_t, int32_t *result) { if (result) *result = 1; return true; }
    void IopSubsystem::runEeCycles(uint64_t) noexcept {}
    RpcAbi IopSubsystem::selectRpcAbi(const RpcAbiRequest &) const { return RpcAbi::RuntimeDefault; }
    bool IopSubsystem::canBindRpc(uint32_t sid) const noexcept { return sid == 0x80000006u; }
    RpcResult IopSubsystem::handleRpc(const RpcRequest &request)
    {
        if (request.sid == 0x80000006u) return m_impl->loadfile(request, *this);
        char t[80]; std::snprintf(t, sizeof t, "RPC sid=%08x f=%u sem atendimento", request.sid, request.function); m_impl->aviso(t);
        return {};
    }
    void IopSubsystem::onSifTransfer(const SifTransfer &) {} // a copia e feita pelo lado do EE (SIF.cpp)
    bool IopSubsystem::sendSifCommand(uint32_t, const void *, size_t) { m_impl->aviso("comando SIF para o IOP"); return true; }

    uint32_t IopSubsystem::allocateMemory(uint32_t size, uint32_t alignment)
    {
        size = alinhar(std::max(size, 1u), 16u); alignment = std::max<uint32_t>(alignment, 4u);
        auto &b = m_impl->blocos;
        uint32_t c = alinhar(kHeapBase, alignment);
        for (bool mudou = true; mudou;)
        {
            mudou = false;
            for (const auto &x : b)
                if (c < x.endereco + x.tamanho && x.endereco < c + size) { c = alinhar(x.endereco + x.tamanho, alignment); mudou = true; break; }
        }
        if (c > kHeapLimite || size > kHeapLimite - c) return 0u;
        b.push_back({c, size});
        return c;
    }
    bool IopSubsystem::freeMemory(uint32_t address)
    {
        auto &b = m_impl->blocos;
        const auto it = std::find_if(b.begin(), b.end(), [&](const Impl::Bloco &x) { return x.endereco == address; });
        if (it == b.end()) return false;
        b.erase(it); return true;
    }
    uint32_t IopSubsystem::maxFreeMemory() const
    {
        auto b = m_impl->blocos;
        std::sort(b.begin(), b.end(), [](const Impl::Bloco &x, const Impl::Bloco &y) { return x.endereco < y.endereco; });
        uint32_t cursor = kHeapBase, maior = 0u;
        for (const auto &x : b) { if (x.endereco > cursor) maior = std::max(maior, x.endereco - cursor); cursor = std::max(cursor, x.endereco + x.tamanho); }
        if (cursor < kHeapLimite) maior = std::max(maior, kHeapLimite - cursor);
        return maior;
    }
    bool IopSubsystem::readMemory(uint32_t a, void *d, size_t n) const
    {
        if (!m_impl->faixa(a, n)) return false;
        if (n) std::memcpy(d, m_impl->ram.data() + fisico(a), n);
        return true;
    }
    bool IopSubsystem::writeMemory(uint32_t a, const void *s, size_t n)
    {
        if (!m_impl->faixa(a, n)) return false;
        if (n) std::memcpy(m_impl->ram.data() + fisico(a), s, n);
        return true;
    }
    bool IopSubsystem::zeroMemory(uint32_t a, size_t n)
    {
        if (!m_impl->faixa(a, n)) return false;
        if (n) std::memset(m_impl->ram.data() + fisico(a), 0, n);
        return true;
    }
    bool IopSubsystem::isMemoryRange(uint32_t a, size_t n) const { return m_impl->faixa(a, n); }
    void IopSubsystem::setPcHook(uint32_t, std::function<uint32_t(const uint32_t *)>) {}
    void IopSubsystem::setSpu2Ativa(bool) {}
    bool IopSubsystem::buscarArquivoDisco(const std::string &nome, uint8_t *saida32) { return m_impl->disco.buscarArquivo(nome, saida32); }
    bool IopSubsystem::lerSetoresDisco(uint32_t lsn, uint32_t setores, uint8_t *saida) { return m_impl->disco.lerSetores(lsn, setores, saida); }
    DebugSnapshot IopSubsystem::debugSnapshot() const
    {
        DebugSnapshot s;
        s.diagnostics.push_back("IOP removido (V80ya): som, disco, videos, saves e controle direto no PC");
        return s;
    }
}
