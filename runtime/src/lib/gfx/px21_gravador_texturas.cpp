// PX21 V81y: gravador de desenhos, parte de texturas: criar, escrever, copiar, limpar, ler e o alfa de cada uma.
#include "gfx/px21_gravador_interno.h"

namespace px21gfx {
static bool faixaBc7(const std::vector<uint8_t> &v, uint8_t &lo, uint8_t &hi) { // pontas de cada bloco (todos os niveis); modos 6 e 7
    uint32_t a = 255u, b = 0u;
    for (size_t i = 0; i + 16u <= v.size(); i += 16u) {
        uint64_t l = 0, h = 0; for (int k = 7; k >= 0; --k) { l = l << 8 | v[i + size_t(k)]; h = h << 8 | v[i + 8u + size_t(k)]; }
        if ((l & 0x7Fu) == 0x40u) {
            const uint32_t x = uint32_t((l >> 49) & 127u) << 1 | uint32_t(l >> 63), y = uint32_t((l >> 56) & 127u) << 1 | uint32_t(h & 1u);
            a = std::min({a, x, y}); b = std::max({b, x, y});
        } else if ((l & 0xFFu) == 0x80u) {
            for (uint32_t k = 0; k < 4u; ++k) { uint32_t x = uint32_t((h >> (10u + 5u * k)) & 31u) << 1 | uint32_t((h >> (30u + k)) & 1u); x = x << 2 | x >> 4; a = std::min(a, x); b = std::max(b, x); }
        } else return false;
    }
    lo = uint8_t(a); hi = uint8_t(b); return a <= b;
}
TextureId Gravador::createTexture(uint32_t width, uint32_t height, Format format) {
    const TextureId id = criarTextura(width, height, format, 1.0f, 1.0f);
    if (format == Format::RGBA8) { std::lock_guard<std::mutex> lk(m_alfaMx); m_alfa[id] = FaixaAlfa{std::max(1u, width), std::max(1u, height), 0, 0, false, true}; } // V80xk: nasce zerada
    return id;
}
TextureId Gravador::createTarget(uint32_t width, uint32_t height, Format format) {
    const Real r = real(width, height); const TextureId id = criarTextura(r.w, r.h, format, r.ex, r.ey); // V80xj
    // V80zzf: alvos pequenos sao texturas que o jogo monta a cada quadro (camadas do chao/cortina da 33_04, 128x128): tamanho em pixels do jogo
    if (format == Format::RGBA8 && width && height && width <= 256u && height <= 256u) { std::lock_guard<std::mutex> lk(m_alfaMx); FaixaAlfa f; f.w = width; f.h = height; f.lo = f.hi = 0; f.alvo = true; m_alfa[id] = f; }
    return id;
}
TextureId Gravador::criarTextura(uint32_t width, uint32_t height, Format format, float ex, float ey) {
    rhi::ImagemDesc d; d.largura = std::max(1u, width); d.altura = std::max(1u, height);
    d.formato = format == Format::RGBA8 ? rhi::Formato::RGBA8 : rhi::Formato::D32F;
    d.uso = rhi::Leitura | rhi::Copia | (format == Format::RGBA8 ? rhi::AlvoCor : rhi::AlvoProfundidade);
    const TextureId id = m_d->criarImagem(d); // o id vale na hora; o resto segue a ordem da fila
    postar([this, id, d, format, ex, ey] {
        m->antesDeOutra();
        m->tex[id] = {d.largura, d.altura, format, ex, ey};
        const float zero[4] = {0, 0, 0, 0}; // nasce zerada (como no GS): um passe que so limpa
        if (format == Format::RGBA8) m->abrirPasse(id, 0, d.largura, d.altura, {}, true, zero);
        else m->abrirPasse(0, id, d.largura, d.altura, {}, false, nullptr, true, 0.0f);
        m->fecharPasse();
    }, 0, "criar textura"); // V80zp
    return id;
}
Gravador::FaixaBc7 Gravador::medirAlfaBc7(const std::vector<uint8_t> &dados) { FaixaBc7 f; f.sabe = faixaBc7(dados, f.lo, f.hi); return f; } // V80zi
TextureId Gravador::criarBc7Vazia(uint32_t width, uint32_t height, uint32_t niveis, const FaixaBc7 &f) { // V80zi
    rhi::ImagemDesc d; d.largura = std::max(1u, width); d.altura = std::max(1u, height); d.niveis = std::max(1u, niveis);
    d.formato = rhi::Formato::BC7; d.uso = rhi::Leitura | rhi::Copia; d.nome = "textura HD grande";
    const TextureId id = m_d->criarImagem(d); { std::lock_guard<std::mutex> lk(m_alfaMx); m_alfa[id] = FaixaAlfa{d.largura, d.altura, f.lo, f.hi, true, f.sabe}; }
    postar([this, id, d] { m->tex[id] = {d.largura, d.altura, Format::BC7}; }, 0, "criar textura BC7");
    return id;
}
void Gravador::enviarFaixaBc7(TextureId id, uint32_t nivel, uint32_t linha, uint32_t linhas, std::shared_ptr<const std::vector<uint8_t>> dados, size_t pos, size_t bytes) { // V80zi
    postar([this, id, nivel, linha, linhas, dados, pos, bytes] {
        if (!m->tex.count(id)) return;
        m->antesDeOutra(); m->fecharPasse(); m->L().marcaTempo(rhi::Trecho::Envio);
        m->L().enviarFaixaBc7(id, nivel, linha, linhas, dados->data() + pos); m->escritas.insert(id);
    }, bytes, "faixa de textura BC7");
}
TextureId Gravador::createTextureBC7(uint32_t width, uint32_t height, uint32_t niveis, std::vector<uint8_t> &&dados, const FaixaBc7 *medida) { // V80ws
    rhi::ImagemDesc d; d.largura = std::max(1u, width); d.altura = std::max(1u, height); d.niveis = std::max(1u, niveis);
    d.formato = rhi::Formato::BC7; d.uso = rhi::Leitura | rhi::Copia; d.nome = "textura HD";
    const TextureId id = m_d->criarImagem(d); const size_t bytes = dados.size();
    { const FaixaBc7 fb = medida ? *medida : medirAlfaBc7(dados); const uint8_t lo = fb.lo, hi = fb.hi; const bool sabe = fb.sabe; std::lock_guard<std::mutex> lk(m_alfaMx); m_alfa[id] = FaixaAlfa{d.largura, d.altura, lo, hi, true, sabe}; } // V80xk
    auto v = std::make_shared<std::vector<uint8_t>>(std::move(dados));
    postar([this, id, d, v] {
        m->antesDeOutra(); m->tex[id] = {d.largura, d.altura, Format::BC7}; m->fecharPasse();
        m->L().marcaTempo(rhi::Trecho::Envio);
        m->L().enviarNiveis(id, v->data(), v->size()); m->escritas.insert(id);
    }, bytes, "envio de textura BC7");
    return id;
}
void Gravador::destroyTextureJa(TextureId id) {
    if (m->naTela(id)) m->telaViva = false; // V80zl
    if (!id) return;
    m->antesDeOutra();
    if (m->desv(id)) m->soltarDesvio(); // V80zj
    if (m->pCor == id || m->pProf == id) m->fecharPasse();
    m->tex.erase(id); m->escritas.erase(id);
    m_d->destruirImagem(id);
    auto e = m->espelhos.find(id); // V80qf: o espelho vai junto
    if (e != m->espelhos.end()) { if (e->second.img) { m->tex.erase(e->second.img); m->escritas.erase(e->second.img); m_d->destruirImagem(e->second.img); } m->espelhos.erase(e); }
}
void Gravador::writeTextureJa(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, std::vector<uint32_t> &&rgba, uint32_t scale) {
    if (!id || !w || !h || rgba.size() < size_t(w) * h) return;
    m->antesDeOutra();
    if (!m->tex.count(id)) return;
    if (m->desv(id)) m->voltar(); // V80zj
    if (m->naTela(id)) m->voltarTela("escrita"); // V80zl
    m->fecharPasse();
    (void)scale; const Impl::Tex tw = m->tex[id]; // V80xj
    m->sujou(id); // V80qf
    m->L().marcaTempo(rhi::Trecho::Envio); // V80rs
    if (tw.ex == 1.0f && tw.ey == 1.0f) { m->L().enviarImagem(id, rhi::Retangulo{x, y, w, h}, rgba.data(), 1); m->escritas.insert(id); return; }
    // V80xj: alvo: amplia na CPU so a linha (vizinho mais proximo) e envia o retangulo em pixels da placa
    const uint32_t x0 = pixel(float(x), tw.ex), y0 = pixel(float(y), tw.ey), x1 = std::min(pixel(float(x + int32_t(w)), tw.ex), tw.w), y1 = std::min(pixel(float(y + int32_t(h)), tw.ey), tw.h);
    if (x1 <= x0 || y1 <= y0) return;
    std::vector<uint32_t> amp(size_t(x1 - x0) * (y1 - y0));
    const auto de = [](uint32_t p, float e, int32_t ini, uint32_t n) { return uint32_t(std::clamp(int32_t(std::floor((float(p) + 0.5f) / e)) - ini, 0, int32_t(n) - 1)); };
    for (uint32_t r = y0; r < y1; ++r) {
        const uint32_t *o = rgba.data() + size_t(de(r, tw.ey, y, h)) * w; uint32_t *dst = amp.data() + size_t(r - y0) * (x1 - x0);
        for (uint32_t c = x0; c < x1; ++c) *dst++ = o[de(c, tw.ex, x, w)];
    }
    m->L().enviarImagem(id, rhi::Retangulo{int32_t(x0), int32_t(y0), x1 - x0, y1 - y0}, amp.data(), 1);
    m->escritas.insert(id);
}
void Gravador::copyTextureJa(TextureId src, TextureId dst, int32_t sx, int32_t sy, int32_t dx, int32_t dy, uint32_t w, uint32_t h) {
    m->antesDeOutra();
    if (m->desv(dst)) m->voltar(); else if (m->desv(src)) m->baixar(); // V80zj
    if (m->naTela(dst)) m->voltarTela("copia"); else if (m->naTela(src)) m->baixarTela(); // V80zl
    auto a = m->tex.find(src), b = m->tex.find(dst);
    if (a == m->tex.end() || b == m->tex.end() || src == dst || a->second.f != b->second.f) return;
    { // V80xj: pixels do jogo -> da placa (cada textura na escala dela)
        const Impl::Tex &A = a->second, &D = b->second;
        const int32_t x1 = int32_t(pixel(float(sx + int32_t(w)), A.ex)), y1 = int32_t(pixel(float(sy + int32_t(h)), A.ey));
        sx = int32_t(pixel(float(sx), A.ex)); sy = int32_t(pixel(float(sy), A.ey)); dx = int32_t(pixel(float(dx), D.ex)); dy = int32_t(pixel(float(dy), D.ey));
        w = uint32_t(std::max(0, x1 - sx)); h = uint32_t(std::max(0, y1 - sy));
    }
    const uint32_t cw = std::min<uint32_t>(w, std::min(a->second.w - std::min<uint32_t>(uint32_t(std::max(0, sx)), a->second.w), b->second.w - std::min<uint32_t>(uint32_t(std::max(0, dx)), b->second.w)));
    const uint32_t ch = std::min<uint32_t>(h, std::min(a->second.h - std::min<uint32_t>(uint32_t(std::max(0, sy)), a->second.h), b->second.h - std::min<uint32_t>(uint32_t(std::max(0, dy)), b->second.h)));
    if (!cw || !ch) return;
    m->fecharPasse();
    m->L().marcaTempo(rhi::Trecho::Copia); // V80rs
    m->L().copiarImagem(src, dst, rhi::Retangulo{sx, sy, cw, ch}, dx, dy);
    m->escritas.insert(dst); m->sujou(dst); // V80qf
}
void Gravador::clearColorJa(TextureId id, const float rgba[4]) {
    m->antesDeOutra();
    if (m->desv(id)) m->soltarDesvio(); // V80zj
    if (m->naTela(id)) m->telaViva = false; // V80zl
    auto t = m->tex.find(id); if (t == m->tex.end() || t->second.f != Format::RGBA8) return;
    m->abrirPasse(id, 0, t->second.w, t->second.h, {}, true, rgba);
    m->fecharPasse();
}
void Gravador::clearDepthJa(TextureId id, float depth) {
    m->antesDeOutra();
    auto t = m->tex.find(id); if (t == m->tex.end() || t->second.f != Format::Depth32F) return;
    m->abrirPasse(0, id, t->second.w, t->second.h, {}, false, nullptr, true, depth);
    m->fecharPasse();
}
void Gravador::readTextureJa(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t scale, std::vector<uint32_t> &out) {
    out.assign(size_t(w) * h, 0u);
    if (!id || !w || !h) return;
    m->antesDeOutra();
    if (m->desv(id)) m->baixar(); // V80zj
    if (m->naTela(id)) m->baixarTela(); // V80zl
    auto t = m->tex.find(id); if (t == m->tex.end() || t->second.f != Format::RGBA8) return;
    m->fecharPasse();
    (void)scale; const float ex = t->second.ex, ey = t->second.ey; // V80xj: le a area em pixels da placa e devolve 1 ponto (centro) por pixel do jogo
    const uint32_t rx = pixel(float(std::max(0, x)), ex), ry = pixel(float(std::max(0, y)), ey);
    const uint32_t fx = std::min(pixel(float(x + int32_t(w)), ex), t->second.w), fy = std::min(pixel(float(y + int32_t(h)), ey), t->second.h);
    if (fx <= rx || fy <= ry) return;
    const uint32_t rw = fx - rx, rh = fy - ry;
    std::vector<uint32_t> raw;
    m_d->lerImagem(id, rhi::Retangulo{int32_t(rx), int32_t(ry), rw, rh}, raw); // envia o quadro e espera
    m->escritas.erase(id);
    for (uint32_t r = 0; r < h; ++r) {
        const int64_t py = int64_t((float(y + int32_t(r)) + 0.5f) * ey) - ry; if (py < 0 || py >= int64_t(rh)) continue;
        for (uint32_t c = 0; c < w; ++c) { const int64_t px = int64_t((float(x + int32_t(c)) + 0.5f) * ex) - rx; if (px >= 0 && px < int64_t(rw)) out[size_t(r) * w + c] = raw[size_t(py) * rw + size_t(px)]; }
    }
}


// ---------------------------------------------------------------- V80xk: passadas do teste de alfa (ver px21_gravador.h)
void Gravador::alfaEscrita(TextureId id, uint32_t w, uint32_t h, bool inteira, uint8_t lo, uint8_t hi) {
    std::lock_guard<std::mutex> lk(m_alfaMx); auto it = m_alfa.find(id); if (it == m_alfa.end()) return; // (so as de createTexture)
    FaixaAlfa &f = it->second; (void)w; (void)h;
    if (inteira && !f.cheia) { f.cheia = true; f.lo = lo; f.hi = hi; return; } // antes: zerada
    f.lo = std::min(f.lo, lo); f.hi = std::max(f.hi, hi); // os desenhos ja pedidos usaram a faixa de antes; daqui em diante vale a uniao
}
// PX21 V80zzf (usuario 25/12/2026: quedas na arena da 33_04 e com 4 mumias): o chao le uma textura MONTADA pelo jogo num alvo de 128x128, cujo
// alfa era desconhecido: as duas passadas do teste de alfa ficavam (5 de 18 ms na Radeon 610M) mesmo sem nenhum ponto falhar. Aqui o alvo pequeno
// ganha a faixa de alfa de quem desenhou nele (o alfa do GS nao mistura: vale o do desenho). Retangulo que cobre tudo, sem teste = faixa nova;
// outro desenho = uniao; fonte sem faixa = nao sei, ate o proximo que cobrir tudo. PX21_ALFA_ALVOS=0 desliga.
void Gravador::alfaDesenhada(const Pass &pass, const std::vector<Vertex> &verts, const std::vector<DrawCommand> &cmds) {
    std::lock_guard<std::mutex> lk(m_alfaMx);
    const auto al = m_alfa.find(pass.color); if (al == m_alfa.end()) return;
    FaixaAlfa &f = al->second; if (!f.alvo ) { f.vale = false; return; }
    for (const DrawCommand &c : cmds) {
        const uint64_t b = c.pipeline.shaderBits;
        if (!(c.pipeline.colorMask & 8u) || !c.vertexCount) continue; // nao grava o alfa
        const size_t fim = size_t(c.firstVertex) + c.vertexCount; if (fim > verts.size()) { f.vale = false; continue; }
        uint32_t lo = 255u, hi = 0u; for (size_t k = c.firstVertex; k < fim; ++k) { lo = std::min<uint32_t>(lo, verts[k].a); hi = std::max<uint32_t>(hi, verts[k].a); }
        const uint32_t vmin = lo, vmax = hi; bool sabe = !c.palette && !((b >> shader::RTTEXA_SHIFT) & 3u) && !((b >> shader::PALRT_SHIFT) & 7u) && !(b & (shader::PALGPU | shader::BLOOM));
        if (sabe && (b & shader::TME) && (b & shader::TCC)) {
            const auto it = m_alfa.find(c.texture);
            if (it == m_alfa.end() || !it->second.vale) sabe = false;
            else {
                const uint32_t tl = it->second.lo, th = it->second.hi, tfx = uint32_t(b >> shader::TFX_SHIFT) & 3u;
                if (tfx == 0u) { lo = std::min(tl * lo / 128u, 255u); hi = std::min(th * hi / 128u, 255u); }
                else if (tfx == 2u) { lo = std::min(tl + lo, 255u); hi = std::min(th + hi, 255u); }
                else { lo = tl; hi = th; }
                // vertices com alfas diferentes: a interpolacao pode arredondar 1 para baixo/cima
                if (vmin != vmax) { lo -= lo > 1u ? 2u : lo; hi = std::min(hi + 2u, 255u); }
            }
        }
        if (b & shader::FBA) { hi = 255u; } // (a + 128: o menor nao desce)
        bool tudo = !(b & shader::ATE) && !c.pipeline.depthTest && c.vertexCount == 6u && c.scissor[0] <= 0 && c.scissor[1] <= 0 &&
                    int64_t(c.scissor[0]) + c.scissor[2] >= int64_t(f.w) && int64_t(c.scissor[1]) + c.scissor[3] >= int64_t(f.h);
        if (tudo) { // dois triangulos que formam um retangulo do tamanho do alvo ou maior
            const Vertex *v = verts.data() + c.firstVertex; float x0 = v[0].x, x1 = x0, y0 = v[0].y, y1 = y0;
            for (int k = 1; k < 6; ++k) { x0 = std::min(x0, v[k].x); x1 = std::max(x1, v[k].x); y0 = std::min(y0, v[k].y); y1 = std::max(y1, v[k].y); }
            uint32_t canto[2] = {0u, 0u};
            for (int k = 0; k < 6; ++k) { if ((v[k].x != x0 && v[k].x != x1) || (v[k].y != y0 && v[k].y != y1)) tudo = false; canto[k / 3] |= 1u << ((v[k].x == x1 ? 1 : 0) + (v[k].y == y1 ? 2 : 0)); }
            const uint32_t falta0 = 15u & ~canto[0], falta1 = 15u & ~canto[1]; // cada triangulo com 3 cantos, faltando cantos opostos
            tudo = tudo && x0 <= 0.0f && y0 <= 0.0f && x1 >= float(f.w) && y1 >= float(f.h) && ((falta0 | falta1) == 9u || (falta0 | falta1) == 6u) && falta0 != falta1 && falta0 && falta1;
        }
        if (!sabe) { f.vale = false; }
        else if (tudo) { f.lo = uint8_t(lo); f.hi = uint8_t(hi); f.vale = f.cheia = true; }
        else { f.lo = std::min(f.lo, uint8_t(lo)); f.hi = std::max(f.hi, uint8_t(hi)); }
        static std::atomic<uint32_t> n{0};
    }
}
} // namespace px21gfx
