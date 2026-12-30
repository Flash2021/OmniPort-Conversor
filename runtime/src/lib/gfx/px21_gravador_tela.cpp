// PX21 V81y: gravador de desenhos, parte de tela: apresentar, suavizar, contornar e ampliar.
#include "gfx/px21_gravador_interno.h"

namespace px21gfx {
void Gravador::presentJa(const PresentSource &source0) {
    PresentSource source = source0;
    m->antesDeOutra();
    prepararSuaviza(); // V80xn
    contornarJa(source.texture); // V80xw
    ampliarJa(source.texture); // V80zj: quadro sem HUD
    if (px21menu::antialiasing() && !m->temporal) suavizarJa(source.texture); // V80xl: quadro sem HUD (cenas com os modelos do jogo)
    { // PX21 V80zj: liga/desliga e o tremor do proximo quadro
        const int esc = px21menu::escalaImagem(); static int escAntes = -1; if (esc != escAntes) { escAntes = esc; m->temporalFalhou = false; m->recomecarMov = true; } // V80zk: outra escolha, outra chance
        const bool tem = esc >= 2 && m_d->escolherTemporal(rhi::Escala(esc)); // V80zk: 2 FSR 3.1, 3 FSR 4, 4 DLSS, 5 XeSS
        { uint32_t b = m_d->escalasExtras(); const auto &c = m_d->capacidades(); for (uint8_t i = 0; i < c.nEscalas; ++i) if (c.escalas[i] == rhi::Escala::FSR31) b |= 1u << int(rhi::Escala::FSR31); px21menu::informarEscalas(b); } // V80zn: o FSR 3.1 tambem depende da API
        static uint64_t nA = 0; ++nA; // teste: liga e desliga a cada N apresentacoes
        px21menu::informarGeradores(m_d->geradores()); // V80zl
        const bool quer = tem && !m->temporalFalhou ;
        if (!quer && m->temporal) m->soltarTemporal();
        m->temporal = quer; px21menu::ligarGeracao(quer); // V80zl: so com a ampliacao temporal (o movimento e a profundidade vem dela)
        if (quer && m->cena3d) {
            m->ampliouAntes = m->ampliou; m->ampliou = false; std::swap(m->movAntes, m->movAgora); m->movAgora.clear(); ++m->quadroMov;
            const auto a = m->tex.find(m->alta), b = m->tex.find(m->cena3d); if (!m->semTremor && a != m->tex.end() && b != m->tex.end()) m_d->tremorTemporal(m->quadroMov, b->second.w, a->second.w, m->tremX, m->tremY);
        }
        if (m->desviado) { m->desvApres = true; if (m->desv(source.texture)) source.texture = m->alta; }
        if (m->naTela(source.texture)) source.texture = m->telaAlta; // V80zl
    }
    m->suavizou = false; m->cena3d = 0; m->cena3dProf = 0; m->hud = false; m->contornou = false; m->antesFeito = false; m->antesDosModelos = true; m->lotesNoQuadro = 0; // V80xw
    m->fecharPasse();
    { // V80ql: LIMITE DE QUADROS do jogador (px21.ini limite_quadros / PX21_LIMITE_QUADROS): pula apresentacoes para nao passar da taxa
      // escolhida (um PC que nao aguenta a taxa do monitor fica num ritmo estavel). 0 = sem limite (o FIFO segue o monitor).
        const double limite = px21menu::limiteQuadros() >= 10 ? double(px21menu::limiteQuadros()) : 0.0; // V80qw: vivo (menu); o px21.ini/variavel e lido pelo menu
        (void)true;
        // V80zzd: na luta com a logica a 30 o jogo ja faz no maximo 30 por segundo; o limitador (outro relogio) so podia pular quadro bom
        const bool ja30 = limite >= 30.0 && px21passo::batidasPedidas().load(std::memory_order_relaxed) >= 2 && px21passo::batidasUsadas().load(std::memory_order_relaxed) >= 2;
        if (limite > 0.0 && !ja30) {
            const auto agora = std::chrono::steady_clock::now();
            // PX21 V80xh (teste do usuario 19/12/2026: "engasga quando o Chama gira e encosta no inimigo"): a conta era pela ULTIMA imagem:
            // um quadro 2 ms atrasado fazia o seguinte (no horario) ser pulado, e os desenhos do pulado iam JUNTO com os do proximo: a
            // placa recebia 2 ou 3 quadros de uma vez (41 ms), atrasava e outro era pulado. Agora vale um HORARIO fixo (proxima = anterior +
            // periodo; mais de um periodo atrasado recomeca do agora), e o quadro pulado e mandado a placa na hora (so nao e mostrado).
            const auto per = std::chrono::duration_cast<std::chrono::steady_clock::duration>(std::chrono::duration<double>(1.0 / limite));
            if (m->apres && agora < m->proximaApres - std::chrono::milliseconds(2)) { // (2 ms de folga para o compasso do monitor)
                ++m->pulos; m_d->enviarSemMostrar(); return;
            }
            m->proximaApres = agora - m->proximaApres > per ? agora + per : m->proximaApres + per;
        }
    }
    { // V80qg: PX21_FOTO_BRILHO=<pasta>: foto dos quadros com o clarao (passe nativo do brilho), ate 16, espacadas
        // V80sb: PX21_FOTO_BRILHO_PASSO (padrao 20 apresentacoes) e PX21_FOTO_BRILHO_MAX (padrao 16): 1/300 = todo quadro do clarao
        
        m->brilhoNoQuadro = false;
    }
    bool novaV80zl = true;
    novaV80zl = m->desenhosDesdeApres != 0; ++m->apres; m->desenhosDesdeApres = 0; // V80qd: chegou imagem nova desde a ultima?
    if (px21menu::geracaoAtiva() && !novaV80zl && m->temporal && m->alta && (source.texture == m->alta || source.texture == m->telaAlta)) { m_d->enviarSemMostrar(); return; } // V80zl: a mesma imagem de novo tomaria o lugar do quadro do meio
    if (m->tex.count(source.texture)) m->escritas.erase(source.texture);
    m->L().marcaTempo(rhi::Trecho::Apresentacao); // V80rs (FSR 1 marca o proprio trecho)
    rhi::Retangulo area; { // V80xj: area mostrada em pixels da placa
        Impl::Tex t; if (auto it = m->tex.find(source.texture); it != m->tex.end()) t = it->second;
        const float w = float(std::min(source.width, 640u)) * t.ex, h = float(std::min(source.height, 512u)) * t.ey;
        area = rhi::Retangulo{int32_t(std::lround(float(source.x) * t.ex)), int32_t(std::lround(float(source.y) * t.ey)), uint32_t(std::lround(w)), uint32_t(std::lround(h))};
        uint32_t ow = 0, oh = 0; int jw = 0, jh = 0; px21janela::tamanhoPixels(jw, jh);
        if (jw > 0 && jh > 0) px21menu::tamanhoImagem(float(jw), float(jh), w, h, ow, oh);
        if (ow && oh && std::abs(int(ow) - int(area.w)) <= 2 && std::abs(int(oh) - int(area.h)) <= 2) { // a imagem do jogo ja tem o tamanho da tela: vai ponto a ponto, sem filtro nenhum
            area.w = ow; area.h = oh;
            area.x = std::max(0, std::min(area.x, int32_t(t.w) - int32_t(ow))); area.y = std::max(0, std::min(area.y, int32_t(t.h) - int32_t(oh)));
            if (area.w <= t.w && area.h <= t.h) {
                static uint32_t aw = 0, ah = 0; if (aw != ow || ah != oh) { aw = ow; ah = oh; }
                m->soltarFsr(); m_d->apresentar(source.texture, area, rhi::Escala::FSR1); return; // (FSR1 = "pronta, 1:1")
            }
        }
    }
     bool fsrLigado = px21menu::escalaImagem() == 1 || (px21menu::escalaImagem() >= 2 && (!m->alta || (source.texture != m->alta && source.texture != m->telaAlta))); /* V80zj: sem FSR 3.1 na placa/API, ou ainda preparando, ou tela so com 2D: FSR 1 */
    if (fsrLigado && !m->fsrFalhou) { // V80ro: FSR 1
        const rhi::ImagemId saida = fsr1(source.texture, area);
        if (saida) { m_d->apresentar(saida, rhi::Retangulo{0, 0, m->fsrW, m->fsrH}, rhi::Escala::FSR1); return; }
    } else m->soltarFsr(); // desligado: solta as imagens (custo zero)
    m_d->apresentar(source.texture, area, rhi::Escala::Desligada);
}

// PX21 V80xl: antialiasing da cena 3D (px21_suaviza.h). Le a copia do alvo (espelho, a mesma dos efeitos que leem a cena) e escreve por cima.
// So quando o quadro teve modelos 3D nesse alvo, e uma vez por quadro: o que o HUD desenhar depois nao e tocado. Desligado: custo zero.
void Gravador::suavizar(TextureId cor) { // V80xw: tambem o contorno do cel shading, e daqui em diante e HUD
    if (!cor) return;
    const bool aa = px21menu::antialiasing(), ct = px21menu::celContorno() > 0;
    const bool tp = px21menu::escalaImagem() >= 2; // V80zj, V80zk
    if (aa || ct || tp) alfaPerdida(cor);
    postar([this, cor, aa] { contornarJa(cor); ampliarJa(cor); if (aa && !m->temporal) suavizarJa(cor); m->hud = true; }, 0, "fim da cena 3D");
}
// PX21 V80xw (pedido do usuario 20/12/2026): CONTORNO do cel shading. Traco escuro onde a profundidade pula (borda de objeto contra o que
// esta atras: pedras, predios, caixas, postes, personagens), so do lado de tras, com a espessura na escala da tela. A conta usa a curva da
// profundidade (segunda diferenca), entao chao e parede inclinados nao viram risco; longe o traco afina e some.
uint64_t chaveMalhaF5(const Familia5Draw &l) { return chaveMalha(l); } // V80yo
namespace { const char *kContorno =
    "#version 430 core\n"
    "layout(std140, binding = 0) uniform Contorno { vec4 c0; vec4 c1; };\n"
    "layout(binding = 0) uniform sampler2D uCena;\n"
    "layout(binding = 1) uniform sampler2D uProf;\n"
    "layout(binding = 2) uniform sampler2D uAntes;\n"
    "in vec2 vTex;\n"
    "out vec4 oCor;\n"
    "float zBruto(ivec2 p) { return texelFetch(uProf, clamp(p, ivec2(0), ivec2(c1.xy)), 0).r; }\n"
    "uint codigo(ivec2 p) { return floatBitsToUint(zBruto(p)) & 3u; }\n"
    "float zCentro;\n"
    "float z(ivec2 p) { float v = zBruto(p); return (floatBitsToUint(v) & 3u) == 2u ? zCentro : v; }\n" // V80xw: ceu, recortes e poeira nao contam como vizinho
    "float borda(ivec2 p, ivec2 d, float zc) { float a = z(p - d), b = z(p + d); return max(0.0, 0.5 * (a + b) - zc) / max(max(a, b), 1.0e-7); }\n"
    "float luz(ivec2 p) { return dot(texelFetch(uCena, clamp(p, ivec2(0), ivec2(c1.xy)), 0).rgb, vec3(0.299, 0.587, 0.114)); }\n"
    "float quina(ivec2 p, ivec2 d, float zc) { float a = z(p - d), b = z(p + d), s1 = zc - a, s2 = b - zc;\n"
    "    if (max(abs(s1), abs(s2)) > zc * c0.z) return 0.0;\n"
    "    return abs(s2 - s1) / (abs(s1) + abs(s2) + zc * 2.0e-4); }\n"
    "float fresta(ivec2 p, ivec2 d, float zc) { float a = z(p - d), b = z(p + d); return (min(a, b) - zc) / max(max(a, b), 1.0e-7); }\n" // V80xw: fresta = perto dos DOIS lados
    "bool personagem(ivec2 p) { return (floatBitsToUint(z(p)) & 1u) != 0u; }\n" // V80xw: marca no ultimo bit
    "void main() {\n"
    "    ivec2 p = ivec2(floor(vTex * c1.zw)); vec4 m = texelFetch(uCena, p, 0); float zc = zBruto(p); zCentro = zc; uint cc = codigo(p);\n"
    "    if (zc <= 1.0e-7 || max(max(fresta(p, ivec2(1, 0), zc), fresta(p, ivec2(0, 1), zc)), max(fresta(p, ivec2(1, 1), zc), fresta(p, ivec2(1, -1), zc))) > c0.z) { oCor = m; return; }\n" // V80xw: vazio (frestas da skybox) e frestas de 1 ponto entre pecas: sem traco
    "    int r = int(c0.y); float e = 0.0, q = 0.0;\n"
    "    for (int k = 1; k <= 4; ++k) { if (k > r) break;\n"
    "        e = max(e, max(max(borda(p, ivec2(k, 0), zc), borda(p, ivec2(0, k), zc)), max(borda(p, ivec2(k, k), zc), borda(p, ivec2(k, -k), zc)) * 0.8));\n"
    "        if (cc == 0u) q = max(q, max(quina(p, ivec2(k, 0), zc), quina(p, ivec2(0, k), zc)));\n"
    "        }\n"
    "    float longe = mix(0.75, 1.0, smoothstep(c0.w * 0.1, c0.w, zc));\n"
    "    float tinta = max(smoothstep(c0.z, c0.z * 2.5, e), smoothstep(0.72, 0.92, q));\n"
    "    tinta = smoothstep(0.15, 0.6, tinta) * longe;\n"
    "    vec3 dAntes = abs(m.rgb - texelFetch(uAntes, p, 0).rgb); tinta *= 1.0 - smoothstep(0.03, 0.10, max(dAntes.r, max(dAntes.g, dAntes.b)));\n" // V80xw: coberto por agua/vidro: sem traco
    "    if (c0.x < 0.0) { vec3 v = m.rgb * 0.3; if (cc == 1u) v.r += 0.55; if (cc == 2u) v.b += 0.6; if (cc == 3u) v += vec3(0.5, 0.5, 0.0); if (cc == 0u && tinta < 0.05) v = vec3(0.0, 0.0, clamp(-log2(max(zc, 1.0e-12)) / 40.0, 0.0, 1.0)); v.g += tinta * 0.9; oCor = vec4(v, m.a); return; }\n" // V80xw: PX21_CONTORNO_VER=1 (diagnostico: vermelho personagem, azul marcado, verde traco)
    "    oCor = vec4(mix(m.rgb, vec3(0.0), tinta), m.a);\n" // V80xw: tinta PRETA como os tracos do proprio jogo (usuario 20/12: estava cinza)
    "}\n"; }
void Gravador::contornarJa(TextureId cor) {
    m->antesDeOutra();
    const int forca = px21menu::celContorno();
    if (!forca || m->contornou || m->contFalhou || m->cena3d != cor || !m->cena3dProf) return;
    const auto it = m->tex.find(cor), ip = m->tex.find(m->cena3dProf); if (it == m->tex.end() || ip == m->tex.end()) return;
    const Impl::Tex t = it->second; if (ip->second.w != t.w || ip->second.h != t.h) return;
    if (!m->contPipe) {
        std::string e; const std::string vs = paraRhiNativo(px21fsr1::kVertice, 0, e), ps = paraRhiNativo(kContorno, 1, e);
        if (!vs.empty() && !ps.empty()) { rhi::PipelineGraficoDesc g; g.nome = "contorno"; g.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "contorno_v"});
            g.shaders.push_back({rhi::Estagio::Pixel, ps, {}, "contorno"}); g.formatosCor.push_back(rhi::Formato::RGBA8); m->contPipe = m_d->criarPipeline(g); }
        if (!m->contPipe) { m->contFalhou = true; return; }
    }
    m->contornou = true;
    const rhi::ImagemId copia = m->espelho(cor), prof = m->cena3dProf, antes = m->antesFeito ? m->antesMist : copia; // V80xw
    rhi::Lista &l = m->L(); l.marcaTempo(rhi::Trecho::Fsr);
    m->abrirPasse(cor, 0, t.w, t.h, antes != copia ? std::vector<rhi::ImagemId>{copia, prof, antes} : std::vector<rhi::ImagemId>{copia, prof}); l.pipeline(m->contPipe);
    const float esc = std::max(1.0f, float(t.h) / 448.0f);
    const float c[8] = {(1.0f) * float(forca) / 100.0f, std::max(1.0f, std::min(4.0f, std::round(esc * (0.5f + 1.5f * float(forca) / 100.0f)))) /* forca = grossura */, 0.004f, 0.02f, /* V80xw: quinas e cor tambem; traco de 1,5 pixel do jogo */ float(t.w - 1), float(t.h - 1), float(t.w), float(t.h)};
    rhi::Ligacao lg; auto k = m_d->transiente(sizeof c, 256); std::memcpy(k.ptr, c, sizeof c);
    lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = sizeof c; lg.ligaTexturas = true;
    lg.texturas[0] = m_d->indiceTextura(copia, rhi::Amostragem{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende});
    lg.texturas[1] = m_d->indiceTextura(prof, rhi::Amostragem{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende});
    lg.texturas[2] = m_d->indiceTextura(antes, rhi::Amostragem{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende});
    l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, t.w, t.h}); l.desenhar(3); m->fecharPasse(); m->sujou(cor);
}
// V80xn: feito na abertura (1o quadro apresentado), para ligar a opcao no menu ou entrar na 1a cena 3D sem travar
void Gravador::prepararSuaviza() {
    if (m->suavPipe || m->suavFalhou) return;
        std::string e; const std::string vs = paraRhiNativo(px21fsr1::kVertice, 0, e), ps = paraRhiNativo(px21suaviza::kPixel, 1, e);
        if (!vs.empty() && !ps.empty()) {
            rhi::PipelineGraficoDesc g; g.nome = "suaviza"; g.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "suaviza_v"}); g.shaders.push_back({rhi::Estagio::Pixel, ps, {}, "suaviza"});
            g.formatosCor.push_back(rhi::Formato::RGBA8); m->suavPipe = m_d->criarPipeline(g);
        }
        if (!m->suavPipe) { m->suavFalhou = true; return; }
}
void Gravador::suavizarJa(TextureId cor) {
    m->antesDeOutra();
    if (m->suavizou || m->suavFalhou || m->cena3d != cor) return;
    const auto it = m->tex.find(cor); if (it == m->tex.end()) return;
    const Impl::Tex t = it->second;
    prepararSuaviza(); if (!m->suavPipe) return; // V80xn
    m->suavizou = true;
    const rhi::ImagemId copia = m->espelho(cor);
    rhi::Lista &l = m->L(); l.marcaTempo(rhi::Trecho::Fsr); // (entra na conta de tempo do FSR 1)
    m->abrirPasse(cor, 0, t.w, t.h, std::vector<rhi::ImagemId>{copia}); l.pipeline(m->suavPipe);
    const float c[8] = {px21suaviza::kLimite, px21suaviza::kMinimo, px21suaviza::kFina, 0.0f, float(t.w - 1), float(t.h - 1), float(t.w), float(t.h)};
    rhi::Ligacao lg; auto k = m_d->transiente(sizeof c, 256); std::memcpy(k.ptr, c, sizeof c);
    lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = sizeof c; lg.ligaTexturas = true;
    lg.texturas[0] = m_d->indiceTextura(copia, rhi::Amostragem{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende});
    l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, t.w, t.h}); l.desenhar(3); m->fecharPasse(); m->sujou(cor);
}
// PX21 V80zj: FSR 3.1. 1) movimento da camera em todos os pontos (pela distancia); 2) movimento de cada modelo por cima; 3) ampliacao;
// 4) desvio do alvo para a imagem grande (ver Impl). Tudo na lista ordenada.
namespace {
using M4 = std::array<double, 16>; // colunas
M4 vezes(const M4 &a, const M4 &b) { M4 r{}; for (int c = 0; c < 4; ++c) for (int l = 0; l < 4; ++l) for (int k = 0; k < 4; ++k) r[size_t(c * 4 + l)] += a[size_t(k * 4 + l)] * b[size_t(c * 4 + k)]; return r; }
bool inversa(const M4 &m, M4 &r) { // Gauss-Jordan
    double a[4][8]; for (int l = 0; l < 4; ++l) for (int c = 0; c < 4; ++c) { a[l][c] = m[size_t(c * 4 + l)]; a[l][c + 4] = l == c ? 1.0 : 0.0; }
    for (int c = 0; c < 4; ++c) {
        int p = c; for (int l = c + 1; l < 4; ++l) if (std::abs(a[l][c]) > std::abs(a[p][c])) p = l;
        if (std::abs(a[p][c]) < 1e-9) return false;
        if (p != c) for (int k = 0; k < 8; ++k) std::swap(a[p][k], a[c][k]);
        const double v = a[c][c]; for (int k = 0; k < 8; ++k) a[c][k] /= v;
        for (int l = 0; l < 4; ++l) if (l != c) { const double f = a[l][c]; if (f != 0.0) for (int k = 0; k < 8; ++k) a[l][k] -= f * a[c][k]; }
    }
    for (int l = 0; l < 4; ++l) for (int c = 0; c < 4; ++c) r[size_t(c * 4 + l)] = a[l][c + 4]; return true;
}
M4 deF(const float *f) { M4 m; for (size_t i = 0; i < 16; ++i) m[i] = double(f[i]); return m; }
const char *kMovFundo =
    "#version 430 core\n"
    "layout(std140, binding = 0) uniform Mov { mat4 dif; vec4 c0; vec4 c1; };\n" // c0 = px por pixel do jogo, tremor; c1 = ofx, ofy, zFaixa, z do infinito
    "layout(binding = 0) uniform sampler2D uProf;\nin vec2 vTex;\nout vec4 oCor;\n"
    "void main() { float z = texelFetch(uProf, ivec2(gl_FragCoord.xy), 0).r * c1.z; if (z <= 0.0) z = c1.w;\n"
    "  vec2 p = (gl_FragCoord.xy - c0.zw) / c0.xy + c1.xy; vec4 a = dif * vec4(p, z, 1.0);\n"
    "  oCor = vec4(abs(a.w) > 1.0e-6 ? (a.xy / a.w - p) * c0.xy : vec2(0.0), 0.0, 1.0); }\n";
}
void fontesMovimentoV80zj(std::string &vs, std::string &fs, bool semRecorte); // px21_shaders_gs.cpp
// V80zo: fundo, modelos sem e com descarte de costas. Pode rodar em outra thread; zero = falhou
std::array<rhi::PipelineId, 3> pipelinesMovimento(rhi::Dispositivo &d) {
        std::array<rhi::PipelineId, 3> r{};
        std::string e, vs, fs; fontesMovimentoV80zj(vs, fs, faltaNaPlaca().recorte); vs = paraRhiGs(vs, 0, e); fs = paraRhiGs(fs, 1, e);
        const std::string v2 = paraRhiNativo(px21fsr1::kVertice, 0, e), f2 = paraRhiNativo(kMovFundo, 1, e);
        if (vs.empty() || fs.empty() || v2.empty() || f2.empty()) { std::fprintf(stderr, "[PX21-FSR31-V80zj] %s\n", e.c_str()); return r; }
        rhi::PipelineGraficoDesc g; g.nome = "mov_fundo"; g.shaders.push_back({rhi::Estagio::Vertice, v2, {}, "mov_fundo_v"}); g.shaders.push_back({rhi::Estagio::Pixel, f2, {}, "mov_fundo_p"});
        g.formatosCor.push_back(rhi::Formato::RG16F); r[0] = d.criarPipeline(g);
        for (int k = 0; k < 2; ++k) {
            rhi::PipelineGraficoDesc q; q.nome = "mov_modelo"; q.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "mov_v"}); q.shaders.push_back({rhi::Estagio::Pixel, fs, {}, "mov_p"});
            q.fluxos.push_back({48, false}); for (uint8_t i = 0; i < 3; ++i) q.atributos.push_back({i, 0, rhi::FormatoAtributo::I32x4, uint16_t(16u * i)});
            q.limitaProfundidade = true; q.descartaCostas = k == 1; q.testeProf = q.escreveProf = true; q.comparaProf = rhi::Comparacao::MaiorIgual; q.temProfundidade = true;
            q.formatosCor.push_back(rhi::Formato::RG16F); r[size_t(k) + 1u] = d.criarPipeline(q);
        }
        return r;
}
void Gravador::ampliarJa(TextureId cor) {
    m->antesDeOutra();
    if (!m->temporal || m->temporalFalhou || m->ampliou || m->desviado || !m->cena3d || m->cena3d != cor || !m->cena3dProf) return;
    const auto it = m->tex.find(cor), ip = m->tex.find(m->cena3dProf); if (it == m->tex.end() || ip == m->tex.end() || m->movAgora.empty()) return;
    const Impl::Tex t = it->second; if (ip->second.w != t.w || ip->second.h != t.h) return;
    auto relT = std::chrono::steady_clock::now(); // V80zq (diagnostico): onde a primeira vez demora
    const auto marcaT = [&](const char *o) { return; };
    int jw = 0, jh = 0; px21janela::tamanhoPixels(jw, jh); if (jw <= 0 || jh <= 0) return;
    uint32_t ow = 0, oh = 0; px21menu::tamanhoImagem(float(jw), float(jh), 640.0f, 447.0f, ow, oh);
    const uint32_t gw = uint32_t(std::lround(float(t.w) / t.ex)), gh = uint32_t(std::lround(float(t.h) / t.ey));
    Real R = real(gw, gh, std::max(t.ex, float(ow) / 640.0f), std::max(t.ey, float(oh) / 447.0f));
    { // janela sendo arrastada: continua no tamanho de antes (a apresentacao ajusta) ate ela ficar parada
        static uint32_t pw = 0, ph = 0, parada = 0; if (R.w != pw || R.h != ph) { pw = R.w; ph = R.h; parada = 0; } else ++parada;
        if (const auto a = m->tex.find(m->alta); a != m->tex.end() && parada < 10u && a->second.w >= t.w && a->second.h >= t.h) { R.w = a->second.w; R.h = a->second.h; R.ex = a->second.ex; R.ey = a->second.ey; }
        const int pr = m_d->temporalPronto(t.w, t.h, R.w, R.h);
        if (pr < 0) { m->temporalFalhou = true; std::fprintf(stderr, "[PX21-FSR31-V80zj] nao disponivel: segue com o FSR 1\n"); return; }
        if (pr == 0) { m->tremX = m->tremY = 0.0f; m->recomecarMov = true; m->semTremor = true; return; }
        m->semTremor = false;
    }
    marcaT("pronto");
    auto falhou = [&](const char *por) { m->temporalFalhou = true; std::fprintf(stderr, "[PX21-FSR31-V80zj] desligado (%s): segue com o FSR 1\n", por); };
    // pipelines (uma vez)
    if (!m->movFundo) { const auto p = pipelinesMovimento(*m_d); m->movFundo = p[0]; m->movModelo[0] = p[1]; m->movModelo[1] = p[2]; // V80zo: normalmente ja vieram prontos da abertura
        if (!p[0] || !p[1] || !p[2]) return falhou("pipeline do movimento"); }
    marcaT("pipelines");
    // imagens (refeitas quando o tamanho muda)
    if (m->movW != t.w || m->movH != t.h) {
        if (m->movImg) { m->fecharPasse(); m->escritas.erase(m->movImg); m->escritas.erase(m->movProf); m_d->destruirImagem(m->movImg); m_d->destruirImagem(m->movProf); }
        rhi::ImagemDesc q; q.largura = t.w; q.altura = t.h; q.formato = rhi::Formato::RG16F; q.uso = rhi::Leitura | rhi::AlvoCor; q.nome = "movimento"; m->movImg = m_d->criarImagem(q);
        q.formato = rhi::Formato::D32F; q.uso = rhi::AlvoProfundidade; q.nome = "movimento_prof"; m->movProf = m_d->criarImagem(q); m->movW = t.w; m->movH = t.h; m->recomecarMov = true;
    }
    if (const auto a = m->tex.find(m->alta); a == m->tex.end() || a->second.w != R.w || a->second.h != R.h) {
        if (m->alta) { m->fecharPasse(); m->tex.erase(m->alta); m->escritas.erase(m->alta); m_d->destruirImagem(m->alta); }
        rhi::ImagemDesc q; q.largura = R.w; q.altura = R.h; q.formato = rhi::Formato::RGBA8; q.uso = rhi::Leitura | rhi::AlvoCor | rhi::Copia | rhi::ArmazenamentoImg; q.nome = "cena ampliada";
        m->alta = m_d->criarImagem(q); m->tex[m->alta] = {R.w, R.h, Format::RGBA8, R.ex, R.ey}; m->recomecarMov = true;
    }
    marcaT("imagens");
    // quadro anterior: mesma malha, a de matriz mais parecida
    std::unordered_map<uint64_t, std::vector<uint32_t>> mapa; mapa.reserve(m->movAntes.size() * 2u);
    for (uint32_t i = 0; i < m->movAntes.size(); ++i) mapa[m->movAntes[i].chave].push_back(i);
    std::vector<int32_t> par(m->movAgora.size(), -1); size_t achados = 0;
    for (size_t i = 0; i < m->movAgora.size(); ++i) {
        const auto k = mapa.find(m->movAgora[i].chave); if (k == mapa.end()) continue; double melhor = 1e300;
        for (uint32_t j : k->second) { double s = 0; for (size_t q = 0; q < 16; ++q) { const double x = double(m->movAgora[i].c[q]) - double(m->movAntes[j].c[q]); s += (q & 3u) == 2u ? 0.0 : x * x; } if (s < melhor) { melhor = s; par[i] = int32_t(j); } }
        ++achados;
    }
    // camera: transformacao que leva a tela deste quadro para a do anterior, a mais votada entre os modelos sem ossos
    struct Cand { M4 d; int votos; }; std::vector<Cand> cs; const size_t passoC = std::max<size_t>(1, m->movAgora.size() / 24u);
    const float *cv = m->movAgora.front().conv.data(); const double meioX = double(cv[0]) + 320.0, meioY = double(cv[1]) + 224.0;
    const auto leva = [&](const M4 &D, double x, double y, double z, double &px, double &py) { const double w = D[3] * x + D[7] * y + D[11] * z + D[15]; if (std::abs(w) < 1e-9) return false;
        px = (D[0] * x + D[4] * y + D[8] * z + D[12]) / w; py = (D[1] * x + D[5] * y + D[9] * z + D[13]) / w; return true; };
    for (int comOssos = 0; comOssos < 2 && cs.empty(); ++comOssos) for (size_t i = 0; i < m->movAgora.size() && cs.size() < 32u; i += comOssos ? 1u : passoC) {
        if (par[i] < 0 || (!comOssos && m->movAgora[i].skin)) continue; M4 inv; if (!inversa(deF(m->movAgora[i].c.data()), inv)) continue;
        cs.push_back({vezes(deF(m->movAntes[size_t(par[i])].c.data()), inv), 0});
    }
    // distancia: z da tela = A + B / w (dos proprios modelos)
    const float *k0 = m->movAgora.front().c.data(); const double w2 = double(k0[3]) * k0[3] + double(k0[7]) * k0[7] + double(k0[11]) * k0[11], zF = double(cv[3]);
    const double A = w2 > 0.0 ? (double(k0[2]) * k0[3] + double(k0[6]) * k0[7] + double(k0[10]) * k0[11]) / w2 : 0.0, B = double(k0[14]) - A * double(k0[15]);
    double melhorV = -1; M4 dif{}; for (size_t i = 0; i < 4; ++i) dif[i * 5u] = 1.0;
    for (Cand &a : cs) {
        for (const Cand &b : cs) { double e = 0; bool ok = true; for (int q = 0; q < 4 && ok; ++q) { double x0, y0, x1, y1; const double x = meioX + (q & 1 ? 200 : -200), y = meioY + (q & 2 ? 120 : -120), z = A + B / (q < 2 ? 15.0 : 60.0);
                ok = leva(a.d, x, y, z, x0, y0) && leva(b.d, x, y, z, x1, y1); if (ok) e = std::max(e, std::hypot(x0 - x1, y0 - y1)); } if (ok && e < 0.75) ++a.votos; }
        if (a.votos > melhorV) { melhorV = a.votos; dif = a.d; }
    }
    double salto = 0; { double x, y; for (const double w : {10.0, 40.0}) if (leva(dif, meioX, meioY, A + B / w, x, y)) salto = std::max(salto, std::hypot(x - meioX, y - meioY)); else salto = 1e9; }
    const bool recomecar = m->recomecarMov || !m->ampliouAntes || cs.empty() || achados * 4u < m->movAgora.size() || salto > 200.0; // troca de camera/cena: sem historico
    if (recomecar) ++m->nRecom;
    m->recomecarMov = false;
    marcaT("pares e camera");
    rhi::Lista &l0 = m->L(); l0.marcaTempo(rhi::Trecho::Fsr); (void)l0;
    { // 1) camera
        float c[24]; for (size_t i = 0; i < 16; ++i) c[i] = float(dif[i]);
        c[16] = t.ex; c[17] = t.ey; c[18] = m->tremX; c[19] = m->tremY; c[20] = cv[0]; c[21] = cv[1]; c[22] = float(zF); c[23] = float(A);
        m->abrirPasse(m->movImg, 0, t.w, t.h, std::vector<rhi::ImagemId>{m->cena3dProf}); rhi::Lista &l = m->L(); l.pipeline(m->movFundo);
        rhi::Ligacao lg; auto k = m_d->transiente(sizeof c, 256); std::memcpy(k.ptr, c, sizeof c); lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = sizeof c; lg.ligaTexturas = true;
        lg.texturas[0] = m_d->indiceTextura(m->cena3dProf, rhi::Amostragem{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende});
        l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, t.w, t.h}); l.desenhar(3); m->fecharPasse();
    }
    marcaT("passe da camera");
    if (!recomecar) { // 2) modelos: lote 2i = agora, 2i + 1 = antes; ossos no fim do buffer, como no desenho deles
        const size_t n = m->movAgora.size(); std::vector<const std::vector<uint8_t> *> pals; std::unordered_map<const void *, uint32_t> ip2;
        const auto junta = [&](const std::shared_ptr<const px21skinplaca::Info> &s) { if (s) for (uint32_t q = 0; q < s->nPaletas; ++q) { const auto *p = s->paletas[q].get(); if (ip2.emplace(p, uint32_t(pals.size())).second) pals.push_back(p); } };
        for (size_t i = 0; i < n; ++i) { junta(m->movAgora[i].skin); if (par[i] >= 0) junta(m->movAntes[size_t(par[i])].skin); }
        const size_t bl = n * 2u * 192u, bp = pals.size() * size_t(px21skinplaca::kLinhasPaleta) * 16u; auto tc = m_d->transiente(bl + bp, 256);
        const auto poe = [&](size_t onde, const float *c, const std::shared_ptr<const px21skinplaca::Info> &s) { float x[48]; std::memcpy(x, c, 192);
            if (s) for (uint32_t q = 0; q < s->nPaletas; ++q) { const int32_t base = int32_t(n * 2u * 12u + ip2[s->paletas[q].get()] * px21skinplaca::kLinhasPaleta); std::memcpy(&x[px21skinplaca::kSlotW[q]], &base, 4); }
            std::memcpy(static_cast<uint8_t *>(tc.ptr) + onde * 192u, x, 192); };
        for (size_t i = 0; i < n; ++i) {
            const Impl::LoteMov &a = m->movAgora[i]; poe(i * 2u, a.c.data(), a.skin);
            if (par[i] >= 0) { const Impl::LoteMov &b = m->movAntes[size_t(par[i])]; poe(i * 2u + 1u, b.c.data(), b.skin); }
            else { float c[48]; std::memcpy(c, a.c.data(), 192); const M4 x = vezes(dif, deF(c)); for (size_t q = 0; q < 16; ++q) c[q] = float(x[q]); poe(i * 2u + 1u, c, a.skin); } // malha nova: so a camera
        }
        for (size_t k = 0; k < pals.size(); ++k) { uint8_t *dst = static_cast<uint8_t *>(tc.ptr) + bl + k * size_t(px21skinplaca::kLinhasPaleta) * 16u; const size_t tot = size_t(px21skinplaca::kLinhasPaleta) * 16u, q = pals[k] ? std::min(pals[k]->size(), tot) : 0u;
            if (q) std::memcpy(dst, pals[k]->data(), q); std::memset(dst + q, 0, tot - q); }
        auto tv = m_d->transiente(32, 256); std::memcpy(tv.ptr, cv, 32); auto tr = m_d->transiente(sizeof(DesenhoGs), 16); DesenhoGs g; std::memset(&g, 0, sizeof g);
        g.posScale[0] = 2.0f * t.ex / float(t.w); g.posScale[1] = 2.0f * t.ey / float(t.h); g.posOffset = (0.5f + m->tremX) / t.ex; g.escY[1] = (0.5f + m->tremY) / t.ey; g.texDim[0] = t.ex; g.texDim[1] = t.ey; g.zeroToOne = 1; std::memcpy(tr.ptr, &g, sizeof g);
        m->abrirPasse(m->movImg, m->movProf, t.w, t.h, {}, false, nullptr, true, 0.0f); rhi::Lista &l = m->L(); int atual = -1; const PcGs pc{0u};
        for (int costas = 0; costas < 2; ++costas) for (size_t i = 0; i < n; ++i) {
            const Impl::LoteMov &a = m->movAgora[i]; if (int(a.costas) != costas || std::memcmp(a.conv.data(), cv, 16) != 0) continue;
            if (atual != costas) { atual = costas; l.pipeline(m->movModelo[costas]); rhi::Ligacao lg; lg.vertices[0] = m->arenaV; lg.indices = m->arenaI; lg.indices32 = true;
                lg.constantes = tv.buffer; lg.deslocConstantes = tv.desloc; lg.bytesConstantes = 32; lg.armazenamento[0] = tr.buffer; lg.deslocArmazenamento[0] = tr.desloc; lg.bytesArmazenamento[0] = sizeof(DesenhoGs);
                lg.armazenamento[1] = tc.buffer; lg.deslocArmazenamento[1] = tc.desloc; lg.bytesArmazenamento[1] = bl + bp; std::memcpy(lg.empurradas, &pc, sizeof pc); lg.nEmpurradas = sizeof pc; l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, t.w, t.h}); }
            l.desenharIndexado(a.e.nIndices, 1, a.e.primeiroIndice, int32_t(a.e.baseVertice), uint32_t(i * 2u));
        }
        m->fecharPasse();
    }
    marcaT("passe dos modelos");
    // 3) ampliacao
    const auto agora = std::chrono::steady_clock::now(); rhi::AmpliacaoTemporal a; a.cor = cor; a.profundidade = m->cena3dProf; a.movimento = m->movImg; a.saida = m->alta; a.w = t.w; a.h = t.h; a.sw = R.w; a.sh = R.h;
    a.tremor[0] = m->tremX; a.tremor[1] = m->tremY; a.recomecar = recomecar; a.ms = std::clamp(float(std::chrono::duration<double, std::milli>(agora - m->ultAmpl).count()), 1.0f, 100.0f); m->ultAmpl = agora;
    const double aa = -A / zF, fy = std::sqrt(std::pow(double(k0[1]) - 2048.0 * k0[3], 2) + std::pow(double(k0[5]) - 2048.0 * k0[7], 2) + std::pow(double(k0[9]) - 2048.0 * k0[11], 2)) / std::sqrt(std::max(w2, 1e-12));
    a.longe = A < 0.0 && B > 0.0 ? float(-B / A) : 10000.0f; a.perto = aa > 0.0 ? float(aa * double(a.longe) / (1.0 + aa)) : 0.1f; a.campoV = float(2.0 * std::atan2(224.0, std::max(fy, 1.0)));
    if (!m_d->ampliarTemporal(a)) return falhou("ampliacao");
    marcaT("ampliacao");
    m->escritas.erase(cor); m->escritas.erase(m->cena3dProf); m->escritas.erase(m->movImg); m->escritas.insert(m->alta); m->sujou(m->alta);
    if (const int gq = px21menu::geracaoQuadros(); gq > 0 && px21menu::geracaoAtiva()) { // V80zl: tela -> tela do quadro anterior, em coordenadas de recorte (-1..1)
        M4 n{}, ni; n[0] = 1.0 / 320.0; n[5] = -1.0 / 224.0; n[10] = 1.0 / zF; n[12] = -meioX / 320.0; n[13] = meioY / 224.0; n[15] = 1.0; float antes[16] = {1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1, 0, 0, 0, 0, 1};
        if (inversa(n, ni)) { const M4 x = vezes(n, vezes(dif, ni)); for (size_t i = 0; i < 16; ++i) antes[i] = float(x[i]); }
        m_d->pedirIntermediario(uint32_t(gq), a, antes);
    }
    // 4) desvio
    m->ampliou = true; m->desvDe = cor; m->desviado = true; m->desvApres = false; m->baixaEmDia = true; ++m->nAmpl; // (o alvo pequeno ainda e a propria cena)
    if (m->nAmpl <= 2u ) std::fprintf(stderr, "[PX21-FSR31-V80zj] quadro %llu: %ux%u -> %ux%u | lotes %zu com par %zu | camera: %zu candidatas, votos %.0f, salto %.1f | perto %.3f longe %.0f campo %.2f | recomecos %llu voltas %llu copias %llu\n",
        (unsigned long long)m->nAmpl, t.w, t.h, R.w, R.h, m->movAgora.size(), achados, cs.size(), melhorV, salto, a.perto, a.longe, a.campoV, (unsigned long long)m->nRecom, (unsigned long long)m->nVoltas, (unsigned long long)m->nBaixas);
}
// V80ro: FSR 1 (px21_fsr1.h). Amplia 'area' de 'origem' para o tamanho que ela tera na tela (o mesmo calculo da apresentacao de cada
// backend: proporcao do menu, Hor+) e aplica a nitidez; devolve a imagem pronta (apresentada 1:1) ou 0 quando nao ha ampliacao.
rhi::ImagemId Gravador::fsr1(TextureId origem, const rhi::Retangulo &area) {
    const auto t = m->tex.find(origem);
    if (t == m->tex.end() || !area.w || !area.h) return 0;
    int jw = 0, jh = 0; px21janela::tamanhoPixels(jw, jh);
    if (jw <= 0 || jh <= 0) return 0;
    uint32_t ow = 0, oh = 0; px21menu::tamanhoImagem(float(jw), float(jh), float(area.w), float(area.h), ow, oh); // V80xj
    if (ow <= area.w && oh <= area.h) return 0; // sem ampliacao: a apresentacao normal ja e a melhor
    if (!m->fsrEasu) { // pipelines (uma vez)
        std::string e;
        const std::string vs = paraRhiNativo(px21fsr1::kVertice, 0, e), easu = paraRhiNativo(px21fsr1::kEasu, 1, e), rcas = paraRhiNativo(px21fsr1::kRcas, 1, e);
        auto criar = [&](const std::string &ps, const char *nome) -> rhi::PipelineId {
            if (vs.empty() || ps.empty()) return 0;
            rhi::PipelineGraficoDesc g; g.nome = nome;
            g.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "fsr1_v"}); g.shaders.push_back({rhi::Estagio::Pixel, ps, {}, nome});
            g.formatosCor.push_back(rhi::Formato::RGBA8);
            return m_d->criarPipeline(g);
        };
        m->fsrEasu = criar(easu, "fsr1_easu"); m->fsrRcas = criar(rcas, "fsr1_rcas");
        if (!m->fsrEasu || !m->fsrRcas) {
            m->fsrFalhou = true;
            std::fprintf(stderr, "[PX21-FSR1-V80ro] FSR 1 indisponivel (pipeline falhou%s%s); segue sem escala\n", e.empty() ? "" : ": ", e.c_str());
            return 0;
        }
        std::fprintf(stderr, "[PX21-FSR1-V80ro] FSR 1 pronto (EASU + RCAS)\n");
    }
    if (ow != m->fsrW || oh != m->fsrH) { // imagens no tamanho da saida (refeitas quando a janela/proporcao muda)
        if (m->fsrAmpliada) { m_d->destruirImagem(m->fsrAmpliada); m_d->destruirImagem(m->fsrNitida); }
        rhi::ImagemDesc d; d.largura = ow; d.altura = oh; d.formato = rhi::Formato::RGBA8; d.uso = rhi::Leitura | rhi::AlvoCor | rhi::Copia;
        d.nome = "fsr1_ampliada"; m->fsrAmpliada = m_d->criarImagem(d);
        d.nome = "fsr1_nitida"; m->fsrNitida = m_d->criarImagem(d);
        m->fsrW = ow; m->fsrH = oh;
        std::fprintf(stderr, "[PX21-FSR1-V80ro] %ux%u -> %ux%u\n", area.w, area.h, ow, oh);
    }
    rhi::Lista &l = m->L();
    l.marcaTempo(rhi::Trecho::Fsr); // V80rs
    const rhi::Amostragem ponto{rhi::Filtro::Proximo, rhi::Borda::Prende, rhi::Borda::Prende};
    auto passada = [&](rhi::ImagemId entrada, rhi::ImagemId alvo, rhi::PipelineId p, const float *c, uint32_t bytes) {
        // PX21 V80sf: a entrada SEMPRE vira leitura antes da passada. A apresentacao apaga o quadro do jogo de 'escritas' (linha do
        // erase(source.texture), pensada para o caminho sem FSR, que faz a propria transicao) ANTES de chamar o fsr1(): a EASU lia o
        // quadro ainda como alvo de cor, sem barreira. Na AMD (RADV) o alvo fica comprimido (DCC) e a leitura sem descompressao dava
        // blocos de pixels coloridos ("MissingNo") nas bordas contra o ceu, mais com FPS ilimitado (a GPU sobrepoe mais o trabalho).
        std::vector<rhi::ImagemId> le{entrada};
        m->abrirPasse(alvo, 0, ow, oh, std::move(le));
        l.pipeline(p);
        rhi::Ligacao lg;
        auto k = m_d->transiente(bytes, 256); std::memcpy(k.ptr, c, bytes);
        lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = bytes;
        lg.ligaTexturas = true; lg.texturas[0] = m_d->indiceTextura(entrada, ponto);
        l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, ow, oh}); l.desenhar(3);
        m->fecharPasse();
    };
    const float ex = float(area.w) / float(ow), ey = float(area.h) / float(oh);
    const float cE[12] = {ex, ey, 0.5f * ex - 0.5f + float(area.x), 0.5f * ey - 0.5f + float(area.y),
                          float(area.x), float(area.y), float(area.x + int32_t(area.w) - 1), float(area.y + int32_t(area.h) - 1),
                          float(ow), float(oh), 0.0f, 0.0f};
    passada(origem, m->fsrAmpliada, m->fsrEasu, cE, sizeof cE);
    const float cR[8] = {std::exp2(-px21fsr1::kNitidezParadas), 0.0f, 0.0f, 0.0f, float(ow - 1), float(oh - 1), float(ow), float(oh)};
    passada(m->fsrAmpliada, m->fsrNitida, m->fsrRcas, cR, sizeof cR);
    m->escritas.erase(m->fsrNitida); // a apresentacao le (o backend poe a barreira)
    return m->fsrNitida;
}
} // namespace px21gfx
