// PX21 V81y: gravador de desenhos, parte de abertura: escolher a API, criar, a fila e as chamadas de fora.
#include "gfx/px21_gravador_interno.h"

namespace px21gfx {
// ---- o laco da janela: foto pedida e ritmo pelo quadro apresentado ----
namespace {
Gravador *g_atual = nullptr;
}

std::unique_ptr<Gravador> criarGravador(Api api, uint32_t escala, std::string &motivo) {
    std::unique_ptr<rhi::Dispositivo> d;
    switch (api) {
    case Api::Vulkan: d = px21rhi::criarVulkan(motivo, true); break;
    case Api::OpenGL: d = px21rhi::criarOpenGL(motivo); break; // V80qc (passo c)
#if defined(_WIN32)
    case Api::D3D11: d = px21rhi::criarD3D11(motivo); break; // V80qm (passo d)
    case Api::D3D12: d = px21rhi::criarD3D12(motivo); break; // V80qo (passo d)
#endif
#if defined(__APPLE__)
    case Api::Metal: d = px21rhi::criarMetal(motivo); break; // V80qt
#endif
    default: motivo = std::string(apiName(api)) + " ainda sem backend na px21rhi (etapa 9b, passos c/d)"; break;
    }
    if (!d) return nullptr;
    // V80ti: skinning na placa so com os lotes num buffer de armazenamento inteiro (sem fatias: no OpenGL 3.3 sao blocos uniformes
    // de 80 lotes e as paletas nao cabem; la a formula fica na CPU)
    px21skinplaca::aceita().store(d->capacidades().maxLotes == 0u, std::memory_order_relaxed);
    auto g = std::make_unique<Gravador>(std::move(d), escala);
    g_atual = g.get();
    return g;
}

// PX21 V80zzw: PROVA DA PLACA (so na primeira abertura, ou PX21_MEDIR_PLACA=1 para so mostrar). Camadas de 1024x1024 com contas parecidas com as dos modelos e
// mistura, cronometradas ate a placa terminar. Roda igual em toda API, sem depender do nome da placa. Menos de um segundo, antes do primeiro quadro.
static float medirPlaca(rhi::Dispositivo &d) {
    using rel = std::chrono::steady_clock; constexpr uint32_t kLado = 1024u;
    std::string e; const std::string vs = paraRhiNativo(px21fsr1::kVertice, 0, e), ps = paraRhiNativo("#version 430 core\nlayout(std140, binding = 0) uniform Prova { vec4 c0; };\nin vec2 vTex;\nout vec4 oCor;\n"
        "void main() {\n    vec4 v = vec4(gl_FragCoord.xy * c0.xy, c0.z, 1.0);\n    for (int i = 0; i < 16; ++i) v = fract(v.yzwx * v + v.wxyz * c0.w + vec4(0.37));\n    oCor = v * 0.01;\n}\n", 1, e);
    if (vs.empty() || ps.empty()) return 0.0f;
    rhi::PipelineGraficoDesc g; g.nome = "prova_v80zzw"; g.shaders.push_back({rhi::Estagio::Vertice, vs, {}, "prova_v"}); g.shaders.push_back({rhi::Estagio::Pixel, ps, {}, "prova_p"});
    g.formatosCor.push_back(rhi::Formato::RGBA8); g.mistura.liga = true; g.mistura.src = rhi::Fator::Um; g.mistura.dst = rhi::Fator::Um; g.mistura.srcA = rhi::Fator::Um; g.mistura.dstA = rhi::Fator::Um;
    const rhi::PipelineId p = d.criarPipeline(g); if (!p) return 0.0f;
    rhi::ImagemDesc id; id.largura = id.altura = kLado; id.uso = rhi::AlvoCor | rhi::Leitura | rhi::Copia; id.nome = "prova"; const rhi::ImagemId alvo = d.criarImagem(id); if (!alvo) return 0.0f;
    std::vector<uint32_t> px;
    const auto roda = [&](uint32_t camadas) {
        const auto t0 = rel::now(); rhi::Lista &l = d.listaOrdenada();
        rhi::PasseDesc pd; pd.largura = pd.altura = kLado; pd.nCor = 1; pd.cor[0].imagem = alvo; pd.cor[0].carregar = rhi::Carregar::Limpar; l.abrirPasse(pd);
        l.pipeline(p); const float c[4] = {1.0f / kLado, 1.0f / kLado, 0.5f, 1.01f}; auto k = d.transiente(sizeof c, 256); std::memcpy(k.ptr, c, sizeof c);
        rhi::Ligacao lg; lg.constantes = k.buffer; lg.deslocConstantes = k.desloc; lg.bytesConstantes = sizeof c; l.ligar(lg); l.recorte(rhi::Retangulo{0, 0, kLado, kLado});
        for (uint32_t i = 0; i < camadas; ++i) l.desenhar(3);
        l.fecharPasse(); d.lerImagem(alvo, rhi::Retangulo{0, 0, 1, 1}, px); // envia e espera
        return std::chrono::duration<float, std::milli>(rel::now() - t0).count();
    };
    const auto ini = rel::now(); const auto passou = [&] { return std::chrono::duration<float, std::milli>(rel::now() - ini).count(); };
    // A placa parada roda devagar e leva um tempo para acelerar: trabalha seguido por ~0,6 s, com camadas bastantes para cada prova passar de 16 ms, e vale a
    // MENOR (a 1a versao parava em 0,2 s e media ate 3x mais lento). Placa muito fraca: poucas provas longas, sem passar muito do tempo.
    uint32_t n = 2; float cheio = 1e9f; int feitas = 0;
    while (passou() < 600.0f || feitas < 2) { const float t = roda(n); if (t < 16.0f && n < 4096u) { n *= 2u; cheio = 1e9f; feitas = 0; continue; } cheio = std::min(cheio, t); ++feitas; if (passou() > 1500.0f) break; }
    if (cheio > 1e8f) cheio = roda(n);
    const float base = std::min(roda(1), roda(1));
    d.destruirImagem(alvo);
    const float ms = base < cheio && n > 1u ? (cheio - base) / float(n - 1u) : cheio / float(n);
    std::fprintf(stderr, "[PX21-PLACA-V80zzw] prova: %u camadas em %.2f ms (1 em %.2f), %.4f ms por camada, %.0f ms no total\n", n, cheio, base, ms, passou());
    return ms;
}

// =====================================================================================================================
Gravador::Gravador(std::unique_ptr<rhi::Dispositivo> d, uint32_t escala) : m_d(std::move(d)), m(std::make_unique<Impl>(*m_d, std::max(1u, escala))), m_ex(float(std::max(1u, escala))), m_ey(float(std::max(1u, escala))),
    m_pend(std::make_unique<Pend>()), m_jobs(std::make_unique<Px21OrderedJobsV19>()) {
    m_fila = m_jobs.get(); // V80qy
    // PX21 V80xv: a memoria dos modelos (ate 320 MB) e reservada ja na abertura. Antes era no 1o modelo desenhado: 37 ms parado ao entrar na fase.
    if (static const char *a = PX21_CHAVE("PX21_PRIMEIRA_VEZ"), *b = nullptr; (a && a[0] == '1') || (b && b[0] == '1')) // V80zzw
        postar([this] { px21menu::placaMedida(medirPlaca(*m_d)); }, 0, "prova da placa");
    postar([this] { if (!m->arenaV) m->criarArena(); }, 0, "memoria dos modelos");
    // V80qc: PREPARO NA ABERTURA — as variantes ja vistas sao traduzidas e compiladas em paralelo (todos os nucleos menos um),
    // sem segurar o jogo; o que ja estiver no cache de SPIR-V do disco so e carregado.
    { // V81w
        faltaNaPlaca() = {!m_d->capacidades().misturaDupla, !m_d->capacidades().recortePlaca};
    }
    std::vector<uint64_t> lista = lerVariantes();
    lista.insert(lista.end(), std::begin(kVariantesBase), std::end(kVariantesBase)); // V80xk: as conhecidas ja vao no jogo (1a abertura tambem)
    if (faltaNaPlaca().dupla || faltaNaPlaca().recorte) lista.clear(); // V81w: estas variantes usam o que a placa nao tem; as certas nascem das chaves, abaixo
    std::sort(lista.begin(), lista.end()); lista.erase(std::unique(lista.begin(), lista.end()), lista.end());
    for (uint64_t b : lista) m->conhecidas.insert(b);
    { ChaveGs c; // V80xk
      if (std::FILE *fp = std::fopen(arqPipelines().c_str(), "rb")) { while (std::fread(&c, sizeof c, 1, fp) == 1) m->salvas.insert(c); std::fclose(fp); }
      for (const auto &b : kPipelinesBase) { std::memcpy(&c, b, sizeof c); m->salvas.insert(c); }
      for (const auto &b : kPipelinesExtras) { std::memcpy(&c, b, sizeof c); m->salvas.insert(c); m->conhecidas.insert(c.bits); } } // V80zi
    m->curtoThread = std::thread([this] { // V80zzv: faz as versoes curtas pedidas, uma por vez
        for (;;) {
            ChaveGs k; bool tem = false; std::vector<std::function<void()>> disco;
            { std::unique_lock<std::mutex> lk(m->curtoMx); m->curtoCv.wait(lk, [&] { return m->curtoFim || !m->curtoFila.empty() || !m->discoFila.empty(); }); disco.swap(m->discoFila);
              if (m->curtoFim) { lk.unlock(); for (auto &f : disco) f(); return; }
              if (!m->curtoFila.empty()) { k = m->curtoFila.front(); m->curtoFila.pop_front(); tem = true; } }
            for (auto &f : disco) f(); // V80zzx
            if (!tem) continue;
            std::string e; const auto f = traduzirVariante(k.bits, e); if (f[0].empty()) continue;
            if (const rhi::PipelineId id = m_d->criarPipeline(descGs(k, f)))
                postar([this, k, id] { m->pipesGs[k] = id; if (m->salvas.insert(k).second) m->salvarChave(k); }, 0, "versao curta");
        }
    });
    m_preparo = std::thread([this, lista] {
        const auto t0 = std::chrono::steady_clock::now();
        std::vector<rhi::ShaderDesc> ss; std::string e;
        for (uint64_t bits : lista) {
            std::string vs, fs, gs; fontesGsV80pu(bits, vs, fs, gs);
            const std::string a = paraRhiGs(vs, 0, e), b = paraRhiGs(fs, 1, e), c = gs.empty() ? std::string() : paraRhiGs(gs, 2, e);
            if (a.empty() || b.empty()) continue;
            ss.push_back({rhi::Estagio::Vertice, a, {}, "gs_v"}); ss.push_back({rhi::Estagio::Pixel, b, {}, "gs_p"});
            if (!c.empty()) ss.push_back({rhi::Estagio::Geometria, c, {}, "gs_g"});
        }
        m_d->prepararShaders(ss);
        { // V80qv: pipelines das chaves guardadas (criacao segura de outra thread; o resultado entra no mapa pela thread de gravacao)
            std::vector<ChaveGs> chaves; ChaveGs c;
            if (std::FILE *fp = std::fopen(arqPipelines().c_str(), "rb")) { while (std::fread(&c, sizeof c, 1, fp) == 1) chaves.push_back(c); std::fclose(fp); }
            for (const auto &b : kPipelinesBase) { std::memcpy(&c, b, sizeof c); chaves.push_back(c); } // V80xk
            std::sort(chaves.begin(), chaves.end()); chaves.erase(std::unique(chaves.begin(), chaves.end(), [](const ChaveGs &a, const ChaveGs &b) { return std::memcmp(&a, &b, sizeof a) == 0; }), chaves.end());
            { std::vector<ChaveGs> ja = chaves; // V80zi: 2a volta: os extras vao para o fim (cada um e traduzido e feito aqui, um por vez)
              for (const auto &b : kPipelinesExtras) { std::memcpy(&c, b, sizeof c); if (std::none_of(ja.begin(), ja.end(), [&](const ChaveGs &x) { return std::memcmp(&x, &c, sizeof c) == 0; })) chaves.push_back(c); } }
            if (faltaNaPlaca().dupla || faltaNaPlaca().recorte) { // V81w: as mesmas chaves no caminho desta placa, mais a passada do alfa das que precisam
                std::vector<ChaveGs> novas; std::set<ChaveGs> ja;
                for (ChaveGs k : chaves) {
                    if (faltaNaPlaca().dupla && usaFator1(k) && k.cor && (k.mask & 8u) && !(k.bits & (kFatorNoAlfa | kSemFator))) {
                        ChaveGs a = k; a.blend = a.op = a.src = a.dst = 0; { const BlendState b; a.op = uint8_t(b.op); a.src = uint8_t(b.src); a.dst = uint8_t(b.dst); } a.mask = 8;
                        if (a.prof & 2u) a.func = uint8_t(DepthFunc(a.func) == DepthFunc::Greater ? DepthFunc::GEqual : DepthFunc(a.func) == DepthFunc::Less ? DepthFunc::LEqual : DepthFunc(a.func));
                        ajustar(a); if (ja.insert(a).second) novas.push_back(a);
                    }
                    ajustar(k); if (ja.insert(k).second) novas.push_back(k);
                }
                chaves.swap(novas);
            }
            std::map<uint64_t, std::array<std::string, 3>> trad;
            size_t feitos = 0;
            for (const ChaveGs &k : chaves) {
                auto t = trad.find(k.bits);
                if (t == trad.end()) { std::string e; t = trad.emplace(k.bits, traduzirVariante(k.bits, e)).first; }
                if (t->second[0].empty()) continue;
                const rhi::PipelineId id = m_d->criarPipeline(descGs(k, t->second));
                if (!id) continue;
                ++feitos;
                postar([this, k, id] { m->pipesGs.emplace(k, id); }, 0);
            }
        }
        { const auto p = pipelinesMovimento(*m_d); postar([this, p] { if (!m->movFundo && p[0] && p[1] && p[2]) { m->movFundo = p[0]; m->movModelo[0] = p[1]; m->movModelo[1] = p[2]; } }, 0); } // V80zo
    });
}
Gravador::~Gravador() {
    if (g_atual == this) g_atual = nullptr;
    { std::lock_guard<std::mutex> lk(m_pendMx); enviarPendLocked(); }
    if (m_preparo.joinable()) m_preparo.join();
    if (m) { m->encerrarCurto(); } // V80zzv
    for (;;) { std::vector<std::thread> v; { std::lock_guard<std::mutex> lk(m_aquecerMx); v.swap(m_aquecer); } if (v.empty()) break; for (auto &t : v) t.join(); } // V80xk
    { std::vector<std::pair<uint64_t, std::array<uint32_t, 4>>> v; for (auto &k : m_alfaResumo) v.push_back({k.second, k.first}); std::sort(v.rbegin(), v.rend());
    }
    m_jobs.reset(); // termina a fila (executa o que falta) antes de soltar a camada e o dispositivo
    m.reset(); m_d.reset();
}
Api Gravador::api() const {
    switch (m_d->api()) { case rhi::Api::Vulkan: return Api::Vulkan; case rhi::Api::D3D12: return Api::D3D12; case rhi::Api::D3D11: return Api::D3D11; case rhi::Api::Metal: return Api::Metal; default: return Api::OpenGL; }
}

// ---- V80qa: lado do jogo (cada pedido vai para a thread de gravacao, na ordem; os dados sao movidos, sem copia) ----
void Gravador::destroyTexture(TextureId id) { { std::lock_guard<std::mutex> lk(m_alfaMx); m_alfa.erase(id); } /* V80xk */ if (id) postar([this, id] { destroyTextureJa(id); }, 0, "destruir textura"); }
void Gravador::writeTexture(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, std::vector<uint32_t> &&rgba, uint32_t scale) {
    if (!id || !w || !h || rgba.size() < size_t(w) * h) return;
    const size_t bytes = rgba.size() * 4u;
    { uint8_t lo, hi; faixaRgba(rgba, size_t(w) * h, lo, hi); bool inteira = false; // V80xk
      { std::lock_guard<std::mutex> lk(m_alfaMx); if (auto it = m_alfa.find(id); it != m_alfa.end()) inteira = x <= 0 && y <= 0 && x + int64_t(w) >= int64_t(it->second.w) && y + int64_t(h) >= int64_t(it->second.h); }
      { std::lock_guard<std::mutex> lk(m_alfaMx); if (auto it = m_alfa.find(id); it != m_alfa.end() && it->second.alvo) { it->second.vale = false; inteira = false; } } // V80zzf
      alfaEscrita(id, w, h, inteira, lo, hi); }
    auto d = std::make_shared<std::vector<uint32_t>>(std::move(rgba));
    postar([this, id, x, y, w, h, d, scale] { writeTextureJa(id, x, y, w, h, std::move(*d), scale); }, bytes, "envio de textura");
}
void Gravador::copyTexture(TextureId src, TextureId dst, int32_t sx, int32_t sy, int32_t dx, int32_t dy, uint32_t w, uint32_t h) {
    alfaPerdida(dst); // V80xk
    postar([this, src, dst, sx, sy, dx, dy, w, h] { copyTextureJa(src, dst, sx, sy, dx, dy, w, h); }, 0, "copia de textura");
}
void Gravador::clearColor(TextureId id, const float rgba[4]) { alfaPerdida(id); const std::array<float, 4> c{rgba[0], rgba[1], rgba[2], rgba[3]}; postar([this, id, c] { clearColorJa(id, c.data()); }, 0, "limpar cor"); }
void Gravador::clearDepth(TextureId id, float depth) { postar([this, id, depth] { clearDepthJa(id, depth); }, 0, "limpar distancia"); }
void Gravador::readTexture(TextureId id, int32_t x, int32_t y, uint32_t w, uint32_t h, uint32_t scale, std::vector<uint32_t> &out) {
    { std::lock_guard<std::mutex> lk(m_pendMx); enviarPendLocked(); }
    m_jobs->call([&] { readTextureJa(id, x, y, w, h, scale, out); }); // leitura: espera (raro)
}
void Gravador::draw(const Pass &pass, std::vector<Vertex> &&vertices, std::vector<DrawCommand> &&commands) {
    if (vertices.empty() || commands.empty()) return;
    for (const DrawCommand &c : commands) if (c.texture == pass.color) { alfaPerdida(pass.color); break; } // V80zzf: le o proprio alvo
    tirarPassadas(commands, &vertices, nullptr); if (commands.empty()) return; // V80xk
    alfaDesenhada(pass, vertices, commands); // V80zzf (antes: alfaPerdida)
    const size_t bytes = vertices.size() * sizeof(Vertex);
    auto v = std::make_shared<std::vector<Vertex>>(std::move(vertices));
    auto c = std::make_shared<std::vector<DrawCommand>>(std::move(commands));
    postar([this, pass, v, c] { drawJa(pass, std::move(*v), std::move(*c)); }, bytes, "desenho do GS");
}
void Gravador::updateBuffer(BufferId id, uint32_t offset, std::vector<uint8_t> &&bytes) {
    auto d = std::make_shared<std::vector<uint8_t>>(std::move(bytes));
    postar([this, id, offset, d] { updateBufferJa(id, offset, std::move(*d)); }, d->size());
}
void Gravador::destroyBuffer(BufferId id) { postar([this, id] { destroyBufferJa(id); }, 0); }
void Gravador::submit(const NativePass &pass, std::vector<NativeDraw> &&draws) {
    alfaPerdida(pass.color); // V80xk
    auto d = std::make_shared<std::vector<NativeDraw>>(std::move(draws));
    postar([this, pass, d] { submitJa(pass, std::move(*d)); }, 0, "passe nativo");
}
void Gravador::present(const PresentSource &source) {
    const auto postado = std::chrono::steady_clock::now(); // V80qu: atraso da fila
    const uint64_t quadroV80zm = px21ritmo::trocas().load(std::memory_order_acquire); // V80zm
    postar([this, source, postado, quadroV80zm] { m->postadoApres = postado; m_d->idDoQuadro(quadroV80zm); presentJa(source); }, 0, "apresentar");
}

} // namespace px21gfx

