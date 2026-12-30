// PX21 V80uo (etapa 19, parte 6): ESTADO E ENVIOS DE TEXTURA DOS PEDIDOS DO JOGO. Substitui o leitor do GIF (px21_leitor_gif.h): nao ha
// mais pacotes; cada pedido traz o numero do estado e o valor, e os bytes da imagem por referencia.
//  - registro(): so muda o estado do quadro (px21estadoquadro);
//  - comEfeito(): idem e, no 0x53, comeca um envio de textura (loja de envios, mapa de alvos e, se cair em alvo desenhado, a placa);
//  - imagem(): os bytes do envio que comecou.
// Portavel: so C++17.
#pragma once
#include <atomic>
#include <cstdint>
#include <cstdio>
#include <memory>
#include <mutex>
#include <vector>
#include "runtime/reescrita/px21_marcas_pc.h"
#include "runtime/reescrita/px21_loja_envios.h"
#include "runtime/reescrita/px21_alvos_ee.h"
#include "runtime/reescrita/px21_sem_gs.h" // V80nx

namespace px21aplicar {

inline void registro(uint8_t r, uint64_t v) {
    px21estadoquadro::registro(r, v);
    if (r == 0x3Bu) { // V80ly: o TEXA e pedido uma vez so, no inicio; os modelos usam o ultimo valor
        auto &tx = px21estadomscal::texaV80lw();
        tx.escritas[0].fetch_add(1, std::memory_order_relaxed);
        tx.foraDasListas.store(v, std::memory_order_relaxed); tx.foraDasListasOk.store(true, std::memory_order_relaxed);
    }
}
inline void comEfeito(uint8_t r, uint64_t v) {
    registro(r, v);
    if (r != 0x53u) return;
    px21estadoquadro::Tabela &T = px21estadoquadro::t();
    GSTransferCommand c;
    { std::lock_guard<std::recursive_mutex> lk(T.mx); c.bitbltbuf = T.s.bitbltbuf; c.trxpos = T.s.trxpos; c.trxreg = T.s.trxreg; c.direction = T.s.trxdir; }
    if (c.direction != 0u && c.direction != 2u) { px21semgs::contas().copias.fetch_add(1, std::memory_order_relaxed); return; } // leitura: 0 no jogo (contado)
    px21alvosee::enviou(c.bitbltbuf.dbp, c.bitbltbuf.dbw, c.bitbltbuf.dpsm, int(c.trxpos.dsax), int(c.trxpos.dsay), c.trxreg.rrw, c.trxreg.rrh);
    const uint64_t bb = uint64_t(c.bitbltbuf.sbp) | (uint64_t(c.bitbltbuf.sbw) << 16) | (uint64_t(c.bitbltbuf.spsm) << 24) |
                        (uint64_t(c.bitbltbuf.dbp) << 32) | (uint64_t(c.bitbltbuf.dbw) << 48) | (uint64_t(c.bitbltbuf.dpsm) << 56);
    const uint64_t tp = uint64_t(c.trxpos.ssax) | (uint64_t(c.trxpos.ssay) << 16) | (uint64_t(c.trxpos.dsax) << 32) | (uint64_t(c.trxpos.dsay) << 48);
    const uint64_t tr = uint64_t(c.trxreg.rrw) | (uint64_t(c.trxreg.rrh) << 32);
    if (c.direction == 0u) {
        px21lojaenvios::comecar(bb, tp, tr);
        px21semgs::comecarEnvio(c.bitbltbuf.dbp, c.bitbltbuf.dbw, c.bitbltbuf.dpsm, c.trxpos.dsax, c.trxpos.dsay, c.trxreg.rrw, c.trxreg.rrh);
        
    } else { px21lojaenvios::copiaLocal(bb, tp, tr); px21semgs::contas().copias.fetch_add(1, std::memory_order_relaxed); }
}
// registros das poucas funcoes de biblioteca que o jogo ainda chama na abertura (sceGsPutDrawEnv e parecidas)
inline void registros(const uint8_t *r, const uint64_t *v, size_t n) {
    px21marcaspc::Uso uso;
    if (px21marcaspc::encerrando().load(std::memory_order_acquire)) return;
    for (size_t i = 0; i < n; ++i) comEfeito(r[i], v[i]);
}
inline void imagem(const std::shared_ptr<const std::vector<uint8_t>> &img, uint64_t fnv) {
    px21marcaspc::Uso uso; // V80nk: o renderizador nao some enquanto isto roda
    if (!img || px21marcaspc::encerrando().load(std::memory_order_acquire)) return;
    const uint32_t b = uint32_t(img->size());
    px21lojaenvios::dadosRef(img, fnv); px21semgs::dadosEnvio(img->data(), b);
}

} // namespace px21aplicar
