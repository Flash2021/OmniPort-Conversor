#pragma once
#include <cstdint>
#include <memory>
#include <vector>
#include "runtime/reescrita/px21_skin_placa.h" // V80ti
#include "runtime/gfx/px21_gfx.h" // V81n: Vertices48

// PX21 V81r: lista imutavel das texturas em uso (uma por lugar), dividida em blocos. Quando uma textura muda, so o bloco dela e refeito;
// os outros sao os mesmos da lista anterior. Antes a lista inteira (~4.000 ponteiros contados) era copiada a cada mudanca.
namespace px21dois {
struct Textura;
struct Candidatas {
    static constexpr size_t kBloco = 64;
    using Tx = std::shared_ptr<const Textura>; struct Bloco { Tx t[kBloco]; };
    std::vector<std::shared_ptr<const Bloco>> blocos; size_t n = 0;
    size_t size() const { return n; }
    const Tx &operator[](size_t i) const { return blocos[i / kBloco]->t[i % kBloco]; }
    // antes = lista publicada antes (nula: tudo novo); sujo[b] = o bloco b mudou desde ela
    static std::shared_ptr<const Candidatas> publicar(const std::vector<Tx> &v, const Candidatas *antes, const std::vector<uint8_t> &sujo) {
        auto r = std::make_shared<Candidatas>(); r->n = v.size(); const size_t nb = (v.size() + kBloco - 1u) / kBloco; r->blocos.reserve(nb);
        for (size_t b = 0; b < nb; ++b) {
            if (antes && b < antes->blocos.size() && !(b < sujo.size() && sujo[b])) { r->blocos.push_back(antes->blocos[b]); continue; }
            auto x = std::make_shared<Bloco>(); for (size_t i = b * kBloco; i < v.size() && i < (b + 1u) * kBloco; ++i) x->t[i % kBloco] = v[i];
            r->blocos.push_back(std::move(x));
        }
        return r;
    }
};
} // namespace px21dois

// PX21 V80bh — Reescrita para PC, etapa 3 (passo 5): modelos da familia 5 da VU1 desenhados pela GPU.
//
// Caminho (chave PX21_MODELOS_GPU=1; desligado por padrao):
//  1. VU1 (GeometryProcessor): no inicio de um trabalho da familia 5 cuja rotina tem formato conhecido,
//     guarda o lote cru (GIFtag + 3 quadwords por vertice a partir de TOP) e as constantes (vf11..vf17,
//     vf19, vf22). O trabalho roda normalmente (o estado da VU1 continua exato).
//  2. Saida da VU1 (XGKICK): se o pacote e o esperado (1 GIFtag TRISTRIP, ST/RGBAQ/XYZF2, mesmo NLOOP),
//     no lugar dele vai para a fila do GIF um MARCADOR (mesma ordem e prioridade do PATH1) com o numero
//     do lote. O pacote original fica guardado no lote.
//  3. GS (gs_frontend): o marcador aplica o PRIM do pacote e entrega o lote + o estado atual dos
//     registradores ao backend. O GS nativo monta alvo/textura/mistura como sempre e manda o desenho
//     DIRETO ao px21gfx::Gravador: vertices crus num buffer, constantes num bloco, indices montados aqui,
//     vertex shader da familia 5 (px21_shader_familia5.h). Se algo nao for suportado, o pacote original
//     e processado como antes (nada se perde).
// Regras de descarte do original (REESCRITA_PC/ETAPA3_FAMILIA5.md): marca 0x8000 = nao fecha triangulo;
// triangulo que toca vertice atras da camera = descartado (no shader); face de costas com 0x4000
// invertendo o sentido = descarte de faces da placa, so nas rotinas confirmadas.

namespace px21dois { struct Textura; } // V80gw: objeto de textura lido no EE (px21_2d_direto.h)

namespace px21render {

struct Familia5Lote {
    uint32_t rotina = 0;            // entrada da VU1 (ex.: 0x0bf8)
    bool posInteira = false;        // posicao 12.4 (ITOF4)
    bool iluminado = false;         // formato A (normal + luz); senao cor do vertice
    bool descartaCostas = false;    // rotina com descarte de faces confirmado
    bool costasInvertidas = false;  // V80dk: sentido de frente invertido (11a8 com destino 00b0)
    bool guarda = false;            // V80dn: faixa de guarda do CLIP (+-1000 px em volta de 2048; w 0.1..2000.1)
    bool cruzaGuarda = false;       // V80dr: algum vertice fora da guarda (a VU1 recortou num envio separado)
    uint32_t destino = 0;           // V80dv: laco de destino real (despacho, vi15 nos fins JR ou a entrada)
    uint32_t marca1018 = 0;         // V80dz: mem[1018].x (bit 0x8000 = o laco marca as costas no buffer de entrada)
    std::vector<uint32_t> trisGuarda; // V80eg: triangulos (1o vertice) que cruzam a guarda e a placa recorta (4g)
    uint32_t alfaModo = 0;          // V80bq: 0 = 128; 1 = entrada; 2 = entrada x vf2.w; 3 = entrada x vf22.x
    float alfaFatores[2] = {};
    bool trianguloExtra = false;    // V80dg: a regra propria desenharia triangulo que a VU1 nao desenha
    bool trianguloGrave = false;    // V80bx: a regra propria perderia triangulo que a VU1 desenha
    uint32_t luzModo = 0;           // V80bv: 0 = luz em vf15..17.x / vf19 / vf22; 1 = (11a8) vf1..3.x / memoria 1008 / 1011; 2 (V80cw, 16f0) = vf1..3.x / vf6 / memoria 1011      // V80br: vf2.w e vf22.x no inicio do trabalho (candidatos do fator do alfa)
    uint32_t vertices = 0;
    uint64_t tagLo = 0, tagHi = 0;  // GIFtag que a VU1 vai emitir (PRIM, NLOOP)
    bool dentro = false;               // V81n: a caixa da peca cabe com folga na tela: nada a recortar
    mutable px21gfx::Vertices48 crus; // 48 bytes por vertice (os 3 quadwords da memoria da VU1). V80pf: mutable = o renderizador MOVE para o desenho (lote ja entregue, sem copia)
    mutable float constantes[48] = {}; // (mutable: V80xi, moeda do chefe, como os crus) uM[4], uLuzDir, uLuzCor, uAmbiente, uModo (ivec4 em bits), como o bloco std140
                                    // V80gp: + uLuz1Dir, uLuz1Cor, uLuz2Dir, uLuz2Cor (2a e 3a luz dos lacos 07c8/11a8; zero nos outros)
    std::vector<uint8_t> original;  // pacote que a VU1 mandou (para o caso sem suporte)
    uint32_t preparo = 0;           // V80bp: entrada do trabalho de preparo que veio antes (ex.: 0x0100)
    uint32_t despacho = 0;          // V80ce: na 2df8 (despachante ILW+JR), o laco de destino = memoria[1018].z x 8
    std::vector<uint8_t> estado;    // V80bp: vf0..31 (512 B), vi0..15 (64 B), memoria qw 990..1023 (544 B), so para amostras
                                    // V80bs: + a memoria de dados inteira da VU1 (16 KB) no fim
    // V80gw (item 3 da 5f): textura da parte lida pelo EE direto do objeto de textura na RAM (o que o envio 0x199a68
    // deixou em uso naquele ponto da lista). O renderizador usa ela (guardada na placa pela chave do conteudo) em vez
    // da VRAM imitada, quando bate com o TEX0 do desenho. Vazio = caminho de antes.
    std::shared_ptr<const px21dois::Textura> texEe;
    uint8_t *rdramEe = nullptr;     // V80gw: RAM do EE (para reler os bytes quando a copia nao veio)
    // V80gy: todas as texturas que a chamada mandou ate esta parte (na ordem; [0] = a que ja estava em uso na entrada).
    // Quando o TEX0 do desenho nao e o da ultima (ex.: segunda passada com outra textura), o renderizador escolhe nelas
    // a mais recente com o mesmo TEX0. Vetor imutavel, dividido por todas as partes da chamada.
    std::shared_ptr<const px21dois::Candidatas> texCands; // V81r: em blocos
    uint32_t texCandFim = 0;        // V80gy: candidatas validas nesta parte = [0, texCandFim)
    // V80hb: a textura desta parte e uma imagem feita na placa (envio 0x19DA50): o renderizador le direto o alvo na placa
    // (sem descer a VRAM imitada), mesmo com PX21_MODELOS_GPU_ALVO desligado (la a leitura vale para tudo e piscava).
    bool alvoEe = false;
    // PX21 V80lg (b1 dos modelos): estado do GS que o EE conhecia na chamada da VU1 deste lote (px21_estado_mscal.h)
    bool eeOk = false;
    uint64_t eeV[18] = {};
    uint32_t eeMask = 0;
    uint64_t eeTexa = 0; bool eeTexaOk = false; // V80lv (b2): TEXA do EE
    // V80ti (skinning na placa): nao nulo = crus na POSE FIXA (px21_skin_placa.h) e uModo.x & 4; a CPU nao conhece as posicoes
    // deformadas (quem precisar delas chama px21skingpu::desfazerPlaca antes).
    std::shared_ptr<const px21skinplaca::Info> skin;
};

// V80bp: amostras dos lotes que nao conferem (PX21_VU1_AMOSTRAS_DIR e, desde a V80br, PX21_F5_AMOSTRAS=1):
// precisa guardar o estado inteiro?
bool familia5QuerEstado();

// Chave geral (PX21_MODELOS_GPU=1).
bool modelosGpuLigado();

// V80bq: a entrada e uma continuacao (laco de vertices) conhecida? As outras entradas sao "preparos".
bool familia5EhContinuacao(uint32_t entrada);
// V80bq: variante conhecida do par (preparo, continuacao)? Preenche formato, cor e alfa do lote.
bool familia5Variante(uint32_t preparo, uint32_t rotina, Familia5Lote &lote);

// V80bk: confere o lote contra o pacote que a VU1 gerou (as mesmas contas do shader, na CPU). So vai para a
// placa o lote que bate; o que nao bate segue pelo pacote original e e registrado (rotina e o que divergiu).
// V80br: antes de conferir, escolhe a regra do alfa (128, entrada, entrada x vf2.w, entrada x vf22.x) que bate em
// todos os vertices desenhados e grava no lote (o preparo decide em tempo de execucao se ha esmaecimento).
// V80bt: idem para o piscar branco (iluminado com saida 255 em todos os desenhados -> uModo.w).
bool familia5Confere(Familia5Lote &lote, const uint8_t *pacote, uint32_t bytes);

// V80bx: PX21_MODELOS_GPU_TRIANGULOS=1 -> triangulos pela regra propria (marca 0x8000, atras/fora no shader,
// costas pela placa) em vez do ADC da VU1; os lotes com triangulo "grave" seguem pelo caminho antigo.
bool familia5TriangulosProprios();

// V80ca (3d.3): coletor do que o laco da VU1 muda no estado alem da saida (PX21_F5_ESTADO=1, desligado por padrao).
// antes/depois: vf0..31 (512 B), vi0..15 (64 B), memoria (16 KB). top/n: area de entrada do lote.
bool familia5EstadoLigado();
void familia5EstadoDelta(uint32_t preparo, uint32_t rotina, const uint8_t *antes, const uint8_t *depois, uint32_t top, uint32_t n);

// V80cb (3d.3): pular o laco da VU1 (PX21_MODELOS_GPU_SEM_VU1=1 pula todos os aptos; =2 valida: pula um lote e
// roda o seguinte do mesmo par, que e conferido). Desligado por padrao. Um par so e pulado depois de aprender, com a
// VU1 rodando, onde o laco termina (o endereco do proximo MSCNT) e so se esse fim nunca variou.
int familia5ModoSemVu1();
// V80cg: com PX21_F5_FIM=1, 'sinais' (kFimSinais valores do inicio do laco) alimenta o coletor que procura qual valor
// decide o fim nos pares instaveis (o relatorio mostra os sinais que o preveem sem erro).
constexpr unsigned kFimSinais = 41;
bool familia5FimColetorLigado();
void familia5AprenderFim(uint32_t chave, uint32_t entrada, uint32_t fim, const int32_t *sinais = nullptr); // chave = familia5Chave (V80ce)
// true: pode pular este lote; fim recebe o endereco onde a VU1 terminaria.
bool familia5Pular(const Familia5Lote &lote, uint32_t &fim);
int familia5MotivoNaoPulo();
bool familia5UltimoLivre();                                   // V80lk
void familia5FimLivre(uint32_t chave, uint32_t entrada);      // V80lk
void familia5LivreViolado(uint32_t chave, uint32_t entrada);  // V80lk                                             // V80ld (diagnostico)
void familia5ContarVu1(uint32_t preparo, uint32_t entrada, int motivo); // V80ld (diagnostico)
// V80ce: lote da familia 5 que ficou fora da tabela de variantes (para achar os pares que faltam).
void familia5ForaDaTabela(uint32_t preparo, uint32_t rotina);
// Chave de estatistica/aprendizado: (preparo << 16) | (laco de destino da 2df8, ou a propria rotina).
inline uint32_t familia5Chave(const Familia5Lote &l) { return (l.preparo << 16) | (l.despacho ? l.despacho : l.rotina); }
// Contadores para o relatorio.
struct Familia5Stats { uint64_t capturados = 0, trocados = 0, desenhados = 0, recusados = 0, foraDoFormato = 0, naoConfere = 0; };
void familia5Relatorio(); // V80bk: por rotina, lotes conferidos e nao conferidos
Familia5Stats &familia5Stats();

// Indices (lista de triangulos) a partir das marcas: pula o triangulo fechado por vertice com 0x8000 e,
// com 0x4000, inverte a ordem para o descarte de faces da placa usar um sentido so.
void familia5Indices(const Familia5Lote &lote, std::vector<uint32_t> &indices);

bool familia5RecortePlaca(); // V80dr
// V80du (4f): recorte da faixa de guarda na CPU com as mesmas contas da VU1 (rotina 0x2028; px21_recorte_f5.h).
// PX21_F5_RECORTE_CPU_V80DU=0 desliga (volta a V80dq: o lote que cruza a guarda roda a VU1).
bool familia5RecorteCpu();
// V80dv/V80dz: 0 = destino sem regra (o lote que cruza a guarda roda a VU1); 1 = nunca marca (0030, 0070, 1ad8);
// 2 = marca as costas sse mem[1018].x & 0x8000 (00b0, 00f0, 0130, 01b0, 11a8, 3828, 1a10, 1d78); 3 = sempre marca as
// costas (0170, 0d90, 1038); 4 = sempre marca a frente (reservado: 01f0/0cc8 ainda na VU1, como 0230/2018).
int familia5RecorteDestino(uint32_t destino);
// V80eb: o ultimo familia5Pular liberou um lote que a V80da mandaria para a VU1 (vertice atras da camera ou fora do
// alcance, coberto pelo recorte na CPU)? So e calculado com PX21_F5_PULO_AMOSTRAS=1 (amostras desses lotes).
bool familia5UltimoLiberado();
bool familia5PuloAmostrasLigado();
// V80eg (4g): recorte NATIVO. A CPU so escolhe os triangulos que cruzam a guarda e a rotina 0x2028 aceitaria (regras
// exatas); a placa desenha esses triangulos inteiros com posicao homogenea e planos de recorte (w >= 0,1 e a caixa de
// +-350 px). PX21_F5_RECORTE_NATIVO_V80EG=0 volta aos pedacos calculados na CPU (V80du).
bool familia5RecorteNativo();
void familia5RecorteAceitos(Familia5Lote &lote);

// ---------------------------------------------------------------- V80fr (5f.3): lotes montados pelo EE
// Grupo de lotes (as partes de uma chamada de cadeia), entregue pelo numero (V80uo: sem marca em formato de pacote).
uint32_t familia5GuardarGrupo(std::vector<Familia5Lote> &&grupo); // numero (nunca 0)
bool familia5RetirarGrupo(uint32_t numero, std::vector<Familia5Lote> &out);
// PX21 V80md: PRIM que o grupo deixa no GS (o do ultimo lote; cada lote escreve o PRIM do GIFtag dele), sem retirar o grupo
bool familia5PrimFinalDoGrupo(uint32_t numero, uint64_t &prim);
void familia5GruposInfo(uint64_t &reenviados, uint64_t &perdidos, uint64_t &guardados); // V80fx
// O par (chave = familia5Chave) ja foi conferido contra a VU1 (>= 1000 lotes, 99,9%)? Mesma regra do pulo do laco (V80ce).
bool familia5ParApto(uint32_t chave);
// As mesmas checagens geometricas do pulo do laco (V80da/V80dq/V80dy) para um lote que nao vai passar pela VU1: vertice
// atras da camera ou fora do alcance do GS, e guarda sem recorte conferido -> false (fica no caminho antigo).
bool familia5AptoSemVu1(const Familia5Lote &l);
// PX21 V80nv: lote nao apto sem a VU1: os triangulos que tocam um vertice ruim (atras da camera, fora do alcance ou da guarda) ficam
// marcados (ADC) e o resto vai a placa. Devolve quantos vertices ruins (0 = nada mudou).
uint32_t familia5MarcarForaSemVu1(Familia5Lote &l);
// Conferencia (PX21_5F_CENARIO=2): o EE guarda o lote que montou (pela malha); a VU1, ao montar o mesmo lote, compara.
void familia5GuardarEe(const Familia5Lote &l);
void familia5ConfereEe(const Familia5Lote &vu);
} // namespace px21render
