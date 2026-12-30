// PX21 V80ez (etapa 5e): QUADRO NATIVO CHAMADO PELO EE (regra 0 do PLANO: tudo direto do EE, como um jogo de PC).
//
// As funcoes do jogo (codigo do EE) que forem reescritas chamam o renderizador nativo direto: entregam um COMANDO
// (o que desenhar, ja em termos de PC: lote 2D, modelo com malha na placa, copia de tela...) e NAO escrevem mais o seu
// trecho na lista de DMA. No lugar dele, deixam na lista so uma MARCA DE POSICAO (1 QW), porque a ordem final do
// desenho e a ordem da lista do jogo (o EE monta varias listas e as encadeia no fim do quadro; o 2D e montado antes de
// ser enviado, mas tem de sair depois do 3D).
//
// Marca = 4 palavras de NOP do VIF (inofensivas para qualquer leitor da lista): [kMagia][id][kMagia2][0].
// - Transicao (partes ainda nao migradas continuam na lista): a thread de desenho, que ja percorre a lista na ordem,
//   executa o comando ao encontrar a marca (ps2_vif1_interpreter.cpp, NOP). Nada do comando passa pelo VIF/GS: a
//   marca so diz QUANDO; o comando fala direto com a placa (px21gfx::Gravador) pelo Destino.
// - Final (nada mais na lista): um percurso so das etiquetas da lista, no EE, executa as marcas em ordem.
//
// Destino = quem da a placa e o alvo de desenho (textura do FRAME na placa). Na transicao, o GS nativo, que ja guarda os
// alvos: descarrega antes o que ele acumulou (ordem) e marca a area desenhada (para quem ainda le pela VRAM imitada).
//
// PX21_QUADRO_NATIVO=1 liga (padrao: desligado). Desligado: nenhuma funcao grava marca e o custo e zero.
#pragma once
#include "runtime/reescrita/px21_valores_jogo.h" // V80ut
#include "runtime/reescrita/px21_chaves.h"
#include <atomic>
#include "runtime/reescrita/px21_tempo_pc.h"
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <mutex>
#include <unordered_map>
#include "runtime/gfx/px21_gfx.h"

namespace px21quadro {

constexpr uint32_t kMagia = 0x00A57E21u;  // NOP do VIF (cmd 0), num 0xA5, imm 0x7E21
constexpr uint32_t kMagia2 = 0x007E21A5u; // NOP do VIF, conferencia
constexpr uint32_t kRamMask = (32u << 20) - 1u;

// Alvo como o jogo o identifica (FRAME_1/2): fbp em paginas de 8 KiB, fbw em unidades de 64 px, psm.
// fbw == 0: o alvo do ultimo desenho da thread de desenho (o FRAME que o jogo deixou ligado nesse ponto da lista).
struct Alvo {
    uint32_t fbp = 0, fbw = 0, psm = 0;
    // V80hq: profundidade do alvo (ZBUF do jogo). comZ = o desenho testa ou grava Z: o destino liga a profundidade do
    // alvo (mesma de cada ZBP do GS nativo). zbp = ZBP cru (9 bits), zpsm = PSM | 0x30 (como o GS nativo guarda).
    uint32_t zbp = 0, zpsm = 0x30;
    bool comZ = false;
};

class Destino {
public:
    virtual ~Destino() = default;
    // Placa, para criar recursos (texturas, buffers) fora de um passo.
    virtual px21gfx::Gravador *placa() = 0;
    // Abre o passo no alvo (descarregando antes o que estava acumulado), marca a area 1x [x0..x1]x[y0..y1] como
    // desenhada e chama f com a placa e o passo pronto. false = sem placa ou alvo invalido (nada desenhado).
    // V80jo: substitui = o desenho escreve TODO o retangulo sem ler o alvo (opaco): as paginas cobertas inteiras nao precisam
    // subir da memoria antes (o conteudo antigo seria jogado fora).
    virtual bool desenhar(const Alvo &alvo, int x0, int y0, int x1, int y1,
                          const std::function<void(px21gfx::Gravador &, const px21gfx::Pass &)> &f, bool substitui = false) = 0;
    // V80fb: coletor de texturas (paletas_registro.tsv, V80bi) para texturas que nao passam pelo GS. Chaves = FNV-1a dos
    // bytes enviados (as mesmas do caminho do GS); tex0 = TEX0 cru do jogo.
    // PX21 V80lb: registrarTextura (coletor) removido: coleta de texturas completa
    // V80fh: textura HD do preset (V76, PX21_TEXTURAS_PRESET/manifesto.tsv) pelas mesmas chaves do envio. A textura fica
    // com quem a carregou (nao destruir). larguraOriginal/alturaOriginal = tamanho do jogo; escala = nova / original.
    struct TexturaHd { px21gfx::TextureId id = 0; uint32_t larguraOriginal = 0, alturaOriginal = 0; float escala = 1.0f; };
    // V80fn: csa = bloco de 16 cores do desenho (-1 = sem paleta); o manifesto pode ter uma imagem por bloco.
    virtual bool texturaHd(uint64_t chaveTextura, uint64_t chavePaleta, TexturaHd &out, int csa) { (void)chaveTextura; (void)chavePaleta; (void)out; (void)csa; return false; }
    // V80xa: icone do texto da marca do controle em uso (px21_icones.h). false = desenhar a letra do jogo
    virtual bool iconeMarca(uint64_t chave, TexturaHd &out, bool controle2 = false) { (void)chave; (void)out; (void)controle2; return false; } // V80zzc: controle2
    virtual bool fundoLargo(uint64_t chave, TexturaHd &out) { (void)chave; (void)out; return false; } // V80xn
    // V80fq: copia o retangulo 1x (x, y, w, h) do alvo 'origem' para uma textura PROPRIA da placa (chave = qual copia;
    // criada na primeira vez, do tamanho pedido, na escala dos alvos). Nada passa pela VRAM imitada nem marca paginas.
    // false = sem placa ou sem esse alvo.
    virtual bool copiarAlvo(const Alvo &origem, int x, int y, uint32_t w, uint32_t h, uint32_t chave) { (void)origem; (void)x; (void)y; (void)w; (void)h; (void)chave; return false; }
    // V80fq: a textura propria da chave (0 = ainda nao existe). Fica com o destino (nao destruir).
    virtual px21gfx::TextureId texturaPropria(uint32_t chave) { (void)chave; return 0; }
    // V80hu: tamanho 1x do alvo na placa (para copiar so o que existe). false = esse alvo nao existe.
    virtual bool tamanhoAlvo(const Alvo &origem, uint32_t &w, uint32_t &h) { (void)origem; w = h = 0; return false; }
    // V80if: a PROPRIA textura do alvo na placa (sem copia), para ler um alvo enquanto se desenha em OUTRO. w/h = tamanho
    // 1x. O que estava acumulado vai a placa antes. 0 = sem placa ou sem esse alvo (o chamador copia como antes).
    virtual px21gfx::TextureId texturaDoAlvo(const Alvo &origem, uint32_t &w, uint32_t &h) { (void)origem; w = h = 0; return 0; }
    // V80kv: o alvo (textura de render de 32 bits) que tem o desenho mais novo da pagina 'pagina' (8 KiB). false = nenhum.
    virtual bool alvoDaPagina(uint32_t pagina, Alvo &out) { (void)pagina; (void)out; return false; }
    // V80ky: a pagina nunca recebeu dado (nem desenho, nem envio guardado): a memoria ali e zero. false = tem dado em algum lugar.
    virtual bool paginaZerada(uint32_t pagina) { (void)pagina; return false; }
};

using Comando = std::function<void(Destino &)>;


struct Estado {
    std::mutex mx;
    std::unordered_map<uint32_t, Comando> pendentes;
    uint32_t proximo = 1;
    std::atomic<Destino *> destino{nullptr};
    std::atomic<uint64_t> velhos{0}, falhas{0};
    // V80ip (diagnostico): de quem e cada comando (1 2D direto, 2 2D do cenario, 3 pacote fixo reusado, 4 pacote trocado,
    // 5 copia do brilho, 0 outro): registrados/executados/velhos por origem e a idade dos velhos (ids atras do mais novo)
    std::unordered_map<uint32_t, uint8_t> origemDe;
    std::atomic<uint64_t> regOrig[6] = {}, exeOrig[6] = {}, velOrig[6] = {};
    std::atomic<uint32_t> ultimoExecutado{0};
    // V80ir: a mesma marca lida mais de uma vez no mesmo envio (lista fixa referenciada 2x): o comando fica para cada uso
    std::unordered_map<uint32_t, uint32_t> usosExtras;
    std::atomic<uint64_t> usosRepetidos{0};
    // V80is (diagnostico): ids cuja marca o leitor de listas viu numa cadeia mandada a VIF1 (bit 0x80 em origemDe)
    std::atomic<uint64_t> velVisto[6] = {}, velNaoVisto[6] = {};
    std::chrono::steady_clock::time_point proximoRelatorio = std::chrono::steady_clock::now() + std::chrono::seconds(10);
};
inline Estado &estado() { static Estado e; return e; }
inline std::atomic<uint64_t> &marcasExecutadasVifV80iv() { static std::atomic<uint64_t> n{0}; return n; } // V80iv: marcas executadas pela VIF1

inline uint32_t &idComandoAtualQ() { thread_local uint32_t id = 0; return id; } // V80lh
inline void instalarDestino(Destino *d) { estado().destino.store(d, std::memory_order_release); }
inline void removerDestino(Destino *d) {
    Destino *esperado = d;
    estado().destino.compare_exchange_strong(esperado, nullptr);
}

// EE: guarda o comando e devolve o id (24 bits, nunca 0). Comandos cuja marca nunca foi lida (lista nao enviada)
// sao descartados quando ficam 4096 ids para tras.
inline uint8_t &origemAtualV80ip() { thread_local uint8_t o = 0; return o; }
struct OrigemV80ip { uint8_t antes; explicit OrigemV80ip(uint8_t o) : antes(origemAtualV80ip()) { origemAtualV80ip() = o; } ~OrigemV80ip() { origemAtualV80ip() = antes; } };
inline uint32_t registrar(Comando c) {
    Estado &e = estado();
    std::lock_guard<std::mutex> lk(e.mx);
    const uint32_t id = e.proximo;
    e.proximo = (e.proximo + 1u) & 0xFFFFFFu;
    if (!e.proximo) e.proximo = 1u;
    if (e.pendentes.size() >= 8192u) {
        for (auto it = e.pendentes.begin(); it != e.pendentes.end();) {
            if (((id - it->first) & 0xFFFFFFu) > 4096u) {
                const auto og = e.origemDe.find(it->first); // V80ip
                const uint8_t o0 = og != e.origemDe.end() ? og->second : 0u;
                const uint8_t o = uint8_t(o0 & 0x7Fu); // V80is: bit 0x80 = marca vista pelo leitor
                ((o0 & 0x80u) ? e.velVisto : e.velNaoVisto)[o < 6u ? o : 0u].fetch_add(1, std::memory_order_relaxed);
                if (og != e.origemDe.end()) e.origemDe.erase(og);
                e.velOrig[o < 6u ? o : 0u].fetch_add(1, std::memory_order_relaxed);
                
                it = e.pendentes.erase(it); e.velhos.fetch_add(1, std::memory_order_relaxed);
            }
            else ++it;
        }
    }
    { const uint8_t o = origemAtualV80ip(); e.origemDe[id] = o; e.regOrig[o < 6u ? o : 0u].fetch_add(1, std::memory_order_relaxed); } // V80ip
    e.pendentes[id] = std::move(c);
    
    return id;
}

// V80is (diagnostico): o leitor de listas viu a marca 'id' numa cadeia mandada a VIF1
inline void marcaVista(uint32_t id) {
    Estado &e = estado();
    std::lock_guard<std::mutex> lk(e.mx);
    auto it = e.origemDe.find(id & 0xFFFFFFu);
    if (it != e.origemDe.end()) it->second = uint8_t(it->second | 0x80u);
}
// EE: grava a marca (1 QW) na lista do jogo em 'cursor' (endereco na RAM do EE, alinhado a 4) e devolve cursor + 16.
inline uint32_t gravarMarca(uint8_t *rdram, uint32_t cursor, uint32_t id) {
    const uint32_t w[4] = {kMagia, id & 0xFFFFFFu, kMagia2, 0u};
    for (uint32_t i = 0; i < 4u; ++i) std::memcpy(rdram + ((cursor + i * 4u) & kRamMask), &w[i], 4u);
    return cursor + 16u;
}


// Thread de desenho: executa (e apaga) o comando da marca.
inline void executar(uint32_t id) {
    Estado &e = estado();
    Comando c;
    {
        std::lock_guard<std::mutex> lk(e.mx);
        auto it = e.pendentes.find(id & 0xFFFFFFu);
        if (it == e.pendentes.end()) {  return; }
        const auto uz = e.usosExtras.find(id & 0xFFFFFFu); // V80ir
        if (uz != e.usosExtras.end() && uz->second > 0u) {
            c = it->second; // copia: o comando fica para o proximo uso (executa fora do lock, abaixo)
            if (--uz->second == 0u) e.usosExtras.erase(uz);
            goto executarV80ir;
        }
        c = std::move(it->second);
        e.pendentes.erase(it);
        const auto og = e.origemDe.find(id & 0xFFFFFFu); // V80ip
        if (og != e.origemDe.end()) { const uint8_t ox = uint8_t(og->second & 0x7Fu); e.exeOrig[ox < 6u ? ox : 0u].fetch_add(1, std::memory_order_relaxed); e.origemDe.erase(og); }
        e.ultimoExecutado.store(id & 0xFFFFFFu, std::memory_order_relaxed);
    }
executarV80ir:
    Destino *d = e.destino.load(std::memory_order_acquire);
    if (!d) {  return; }
    idComandoAtualQ() = id & 0xFFFFFFu; // V80lh: o GS nativo acha o estado do EE deste comando (px21_estado_mscal.h)
    try { c(*d);  }
    catch (...) { e.falhas.fetch_add(1, std::memory_order_relaxed); }
}

inline void reservaPulada(const char *qual) {
    static std::atomic<uint64_t> n{0};
    n . fetch_add ( 1 , std :: memory_order_relaxed ); 
}

} // namespace px21quadro
