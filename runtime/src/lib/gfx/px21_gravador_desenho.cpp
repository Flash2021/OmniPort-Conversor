// PX21 V81y: gravador de desenhos, parte de desenhos: os do jogo, os dos modelos e os nativos.
#include "gfx/px21_gravador_interno.h"

namespace px21gfx {
void Gravador::drawJa(const Pass &pass0, std::vector<Vertex> &&vertices, std::vector<DrawCommand> &&commands) {
    if (vertices.empty() || commands.empty()) return;
    ++m->desenhosDesdeApres;
    m->antesDeOutra();
    Pass pass = pass0;
    if (m->desviado) { // PX21 V80zj: HUD vai na imagem grande; quadro novo (ou desenho com teste de distancia) volta para o alvo da cena
        if (m->desv(pass.color)) {
            bool dist = false; for (const DrawCommand &c : commands) dist = dist || (c.pipeline.depthTest && c.pipeline.depthFunc != DepthFunc::Always);
            if (m->desvApres && commands.size() == 1u && !commands.front().texture && m->lisoViraLimpeza(pass, pass.color, pass.depth, vertices, commands)) { m->soltarDesvio(); return; }
            if (m->desvApres || dist) m->voltar(dist ? "teste de distancia" : "quadro novo"); else {
                // o jogo limpa a distancia da cena com um retangulo comum, as vezes ja depois do HUD: essa parte vai para a distancia da cena (sem cor)
                std::vector<DrawCommand> soProf; bool temCor = false;
                for (const DrawCommand &c : commands) { temCor = temCor || c.pipeline.colorMask != 0u; if (c.pipeline.depthWrite) { soProf.push_back(c); soProf.back().pipeline.colorMask = 0u; soProf.back().pipeline.blend.enable = false; } }
                if (pass0.depth && !soProf.empty()) { std::vector<Vertex> v2 = vertices; m->desviado = false; drawJa(pass0, std::move(v2), std::move(soProf)); m->desviado = true; }
                if (!temCor) return;
                pass.color = m->alta; pass.depth = 0; m->baixaEmDia = false; }
        }
        if (m->copiaParaTela(pass, vertices, commands)) { // V80zl
            if (pass0.depth && commands.front().pipeline.depthWrite) { std::vector<DrawCommand> so = commands; so.front().pipeline.colorMask = 0u; so.front().pipeline.blend.enable = false; std::vector<Vertex> v2 = vertices;
                const bool viva = m->telaViva; m->telaViva = false; drawJa(pass0, std::move(v2), std::move(so)); m->telaViva = viva; }
            if (m->prepararTela(pass.color)) { pass.color = m->telaAlta; pass.depth = 0; }
        }
        if (m->desviado) for (DrawCommand &c : commands) { if (m->desv(c.texture)) c.texture = m->alta; if (m->desv(c.palette)) c.palette = m->alta; }
    }
    if (m->telaViva) { if (m->naTela(pass.color)) m->voltarTela("outro desenho"); else for (DrawCommand &c : commands) { if (m->naTela(c.texture)) c.texture = m->telaAlta; if (m->naTela(c.palette)) c.palette = m->telaAlta; } } // V80zl
    TextureId cor, prof; m->alvosDoPasse(pass, cor, prof);
    if (!cor && !prof) return;
    m->antesDaMistura(cor, commands.front().pipeline); // V80xw: lote comum que comeca por transparencia
    std::vector<rhi::ImagemId> le; m->leituras(commands, cor, prof, le);
    if (le.empty() && m->lisoViraLimpeza(pass, cor, prof, vertices, commands)) return; // V80yt
    const Impl::Tex alXj = m->doPasse(pass); m->abrirPasse(cor, prof, alXj.w, alXj.h, std::move(le)); // V80xj
    m->L().marcaTempo(rhi::Trecho::DesenhoGs); // V80rs
    auto tv = m_d->transiente(vertices.size() * sizeof(Vertex), 32);
    std::memcpy(tv.ptr, vertices.data(), vertices.size() * sizeof(Vertex));
    auto tr = m_d->transiente(commands.size() * sizeof(DesenhoGs), 256);
    DesenhoGs *regs = static_cast<DesenhoGs *>(tr.ptr);
    rhi::Lista &l = m->L();
    rhi::Ligacao lg; lg.vertices[0] = tv.buffer; lg.deslocVertices[0] = tv.desloc;
    lg.armazenamento[0] = tr.buffer; lg.deslocArmazenamento[0] = tr.desloc; lg.bytesArmazenamento[0] = commands.size() * sizeof(DesenhoGs);
    if (const uint32_t mr = m_d->capacidades().maxRegistros) lg.bytesArmazenamento[0] = std::min<size_t>(mr, commands.size()) * sizeof(DesenhoGs); // V80qp
    // PX21 V81w: TODOS os registros sao escritos antes de ligar. Onde a memoria do quadro e uma copia enviada a placa (Direct3D 11, OpenGL 3.3 e ES), ligar e
    // desenhar ja mandam o pedaco inteiro: o que era escrito depois nao chegava, e o desenho usava o que sobrou do quadro anterior (um quadro todo azul no 11).
    thread_local std::vector<uint8_t> comCel; comCel.assign(commands.size(), 0);
    for (size_t i = 0; i < commands.size(); ++i) {
        const DrawCommand &c = commands[i]; if (!c.vertexCount) continue;
        DesenhoGs reg; m->registro(reg, pass, c); m->tremer(reg, pass.color, c, false); /* V80zj; V81s: montado fora da memoria da placa */ comCel[i] = m->celDoDesenho(reg, pass.color, c.pipeline.blend.enable, false, c.pipeline.blend.dst == BlendFactor::InvSrc1Alpha, c.pipeline.depthTest == false || c.pipeline.depthFunc == DepthFunc::Always, c.pipeline.depthWrite); // V80xw: mistura normal = da para pintar o traco
        std::memcpy(&regs[i], &reg, sizeof reg);
    }
    l.ligar(lg); // buffers do lote inteiro (uma vez); por desenho so as constantes empurradas
    rhi::PipelineId ultimo = 0;
    for (size_t i = 0; i < commands.size(); ++i) {
        const DrawCommand &c = commands[i];
        if (!c.vertexCount || !m->recorteJogo(c.scissor, alXj)) continue;
        rhi::PipelineId p = m->pipelineGs(c.pipeline, c.pipeline.shaderBits, cor != 0, prof != 0, false, false);
        if (!p) continue;
        const bool temCel = comCel[i] != 0; // V81w (registro ja escrito, acima)
        if (!temCel && (c.pipeline.shaderBits & shader::TME)) p = m->pipelineCurto(p, c, c.pipeline.shaderBits, false, true, cor != 0, prof != 0, false); // V80zzv
        if (p != ultimo) { l.pipeline(p); ultimo = p; }
        TextureId tx = c.texture, pl = c.palette;
        if (cor && (tx == cor || pl == cor)) { // V80qf: le o proprio alvo -> le o espelho (copia so se o alvo mudou)
            const TextureId esp = m->espelho(cor);
            if (tx == cor) tx = esp;
            if (pl == cor) pl = esp;
            std::vector<rhi::ImagemId> le2; if (m->escritas.count(esp)) le2.push_back(esp); // so precisa de barreira se a copia e nova
            if (!le2.empty() || !m->passe) { m->abrirPasse(cor, prof, alXj.w, alXj.h, std::move(le2)); l.pipeline(p); }
        }
        const uint32_t maxReg = m_d->capacidades().maxRegistros; // V80qp: fatias (OpenGL 3.3: blocos uniformes de 96 registros)
        uint32_t local = uint32_t(i);
        if (maxReg) {
            const size_t ini = i / maxReg * maxReg; local = uint32_t(i - ini);
            if (local == 0 && i) { rhi::Ligacao f; f.armazenamento[0] = tr.buffer; f.deslocArmazenamento[0] = tr.desloc + ini * sizeof(DesenhoGs);
                                   f.bytesArmazenamento[0] = std::min<size_t>(maxReg, commands.size() - ini) * sizeof(DesenhoGs); l.ligar(f); }
        }
        const PcGs pc{local};
        rhi::Ligacao e; e.ligaTexturas = true; e.texturas[0] = m->indice(tx, c.linear, c.wrapU, c.wrapV);
        e.texturas[1] = m->indice(pl, false, Wrap::Clamp, Wrap::Clamp);
        std::memcpy(e.empurradas, &pc, sizeof pc); e.nEmpurradas = sizeof pc;
        l.ligar(e);
        l.desenhar(c.vertexCount, 1, c.firstVertex, 0);
        if (const rhi::PipelineId pa = m->passadaAlfa(c.pipeline, c.pipeline.shaderBits, cor != 0, prof != 0, false)) { l.pipeline(pa); ultimo = pa; l.desenhar(c.vertexCount, 1, c.firstVertex, 0); } // V81w
        m->sujou(cor); // o alvo mudou: a proxima leitura dele pede copia nova
    }
}

void Gravador::drawFamilia5(const Pass &pass, std::vector<DrawCommand> &&commands, Familia5Draw &&lote) {
    if (commands.empty() || lote.indices.empty() || lote.vertices.empty()) return;
    alfaPerdida(pass.color); tirarPassadas(commands, nullptr, &lote); if (commands.empty()) return; // V80xk, V80zzf
    std::lock_guard<std::mutex> lk(m_pendMx);
    Pend &q = *m_pend;
    for (const DrawCommand &c : commands) { // varios passos do mesmo lote: um desenho (em lote) por passo, na ordem
        const bool igual = !q.lotes.empty() && q.pass.color == pass.color && q.pass.depth == pass.depth && q.pass.width == pass.width &&
                           q.pass.height == pass.height && q.pass.scale == pass.scale && q.cmd.pipeline == c.pipeline && q.cmd.texture == c.texture &&
                           q.cmd.palette == c.palette && q.cmd.linear == c.linear && q.cmd.wrapU == c.wrapU && q.cmd.wrapV == c.wrapV &&
                           q.cmd.uniforms == c.uniforms && std::memcmp(q.cmd.scissor, c.scissor, sizeof c.scissor) == 0 &&
                           std::memcmp(q.conv, lote.conversao, sizeof q.conv) == 0 && q.costas == lote.descartaCostas;
        if (!igual || q.lotes.size() >= 4096u) {
            enviarPendLocked();
            q.pass = pass; q.cmd = c; std::memcpy(q.conv, lote.conversao, sizeof q.conv); q.costas = lote.descartaCostas;
        }
        if (commands.size() == 1) q.lotes.push_back(std::move(lote));
        else { q.lotes.push_back(lote); enviarPendLocked(); }
    }
}
void Gravador::enviarPendLocked() {
    if (m_pend->lotes.empty()) return;
    auto b = std::make_shared<Pend>(std::move(*m_pend));
    *m_pend = Pend();
    size_t bytes = 0; for (const auto &l : b->lotes) bytes += l.vertices.size() + l.indices.size() * 4u;
    m_jobs->post(cronometrar([this, b] { m->cena3d = b->pass.color; m->cena3dProf = b->pass.depth; m->cena3dUltimo = b->pass.color; m->antesDosModelos = false; ++m->lotesNoQuadro; m->hud = false; /* V80xl, V80xw. V80xx: modelo 3D depois de um 2D = ainda e a cena (um 2D antes do chao desligava o cel do chao naquele quadro: sombras piscando) */ m->pend = std::move(*b); m->enviarF5(); }, "lotes F5"), bytes);
}
void Gravador::postar(std::function<void()> f, size_t bytes, const char *nome) {
    { std::lock_guard<std::mutex> lk(m_pendMx); enviarPendLocked(); } // os lotes juntados vao antes (mantem a ordem)
    // V80qv: PX21_TEMPO_TAREFAS=1 (diagnostico, desligado por padrao): cada tarefa da thread de gravacao que passar do limite sai com o nome
    // (o "atraso da fila" sem causa: qual pedido segurou a fila). A apresentacao espera o vsync (~16,7 ms): limite 20 ms; as outras, 6 ms.
    m_jobs->post(cronometrar(std::move(f), nome), bytes);
}

// ---- passes nativos ----
BufferId Gravador::createBuffer(BufferKind, uint32_t bytes) {
    const BufferId id = m_proxBuf++; postar([this, id, bytes] { m->bufs[id].dados.assign(bytes, 0u); }, 0); return id;
}
void Gravador::updateBufferJa(BufferId id, uint32_t offset, std::vector<uint8_t> &&bytes) {
    auto it = m->bufs.find(id); if (it == m->bufs.end()) return;
    auto &d = it->second.dados; if (d.size() < offset + bytes.size()) d.resize(offset + bytes.size());
    std::memcpy(d.data() + offset, bytes.data(), bytes.size()); // vai para a placa no submit (memoria do quadro: sem esperar a placa)
}
void Gravador::destroyBufferJa(BufferId id) { m->bufs.erase(id); }
ProgramId Gravador::createProgram(const ShaderSource &source) {
    const ProgramId id = m_proxProg++;
    const std::string vs = source.glslVertex ? source.glslVertex : "", fs = source.glslFragment ? source.glslFragment : "", nome = source.name ? source.name : "";
    postar([this, id, vs, fs, nome] { // traducao na thread de gravacao
        Impl::ProgN p; std::string e;
        if (!vs.empty() && !fs.empty()) { p.vs = paraRhiNativo(vs, 0, e); p.fs = paraRhiNativo(fs, 1, e); }
        p.ok = !p.vs.empty() && !p.fs.empty();
        if (!p.ok) std::fprintf(stderr, "[PX21-GRAVADOR-V80py] programa nativo '%s' falhou: %s\n", nome.c_str(), e.c_str());
        m->progs[id] = std::move(p);
    }, 0, "traducao de programa nativo");
    return id;
}

void Gravador::tirarPassadas(std::vector<DrawCommand> &cmds, const std::vector<Vertex> *verts, const Familia5Draw *lote) {
    static const int modoAlfa = 1;
    if (!modoAlfa) return;
    bool tem = false; for (const DrawCommand &c : cmds) tem |= (c.pipeline.shaderBits & shader::ATE) != 0; if (!tem) return;
    uint32_t vl = 0u, vh = 255u; // alfa dos vertices
    if (lote) {
        int32_t modo[4]; std::memcpy(modo, lote->constantes + 28, 16); // uModo (px21_shader_familia5.h)
        if (!modo[2]) vl = vh = 128u;
        else if (modo[1]) { const float af = 128.0f * lote->constantes[19]; if (af >= 0.0f && af < 2147483648.0f) vl = vh = uint32_t(int32_t(af)) & 255u; } // alfa do material
        else { // V80xk3: alfa de cada vertice (aQ2.w x fator), a mesma conta do shader
            vl = 255u; vh = 0u; const uint8_t *q = lote->vertices.data(); const float fator = lote->constantes[19];
            for (size_t k = 0, f = lote->vertices.size() / 48u; k < f; ++k) {
                int32_t w; std::memcpy(&w, q + k * 48u + 44u, 4); const float af = float(w) * fator;
                const uint32_t a = af >= 2147483648.0f ? 255u : af > -2147483648.0f ? uint32_t(int32_t(af)) & 255u : 0u;
                vl = std::min(vl, a); vh = std::max(vh, a);
            }
        }
    }
    // PX21 V80zze (usuario 25/12/2026: "o game inteiro parece perder frame quando pulo nessa parte"; arena do XLR8, partida_1232): as paredes
    // transparentes grandes saiam DUAS vezes (quem passa no teste de alfa, depois quem falha), ~1 ms cada na Radeon 610M, e a placa estourava
    // 16,7 ms em 25% dos quadros. Quando a superficie nao grava profundidade as duas passadas tem o MESMO estado e juntas cobrem todos os pixels:
    // e um desenho so, sem teste (o que o GS fazia: cada pixel uma vez). PX21_JUNTA_PASSADAS=0 volta as duas.
    {
        size_t k = 0;
        for (size_t i = 0; i < cmds.size(); ++i) {
            if (i + 1 < cmds.size() && (cmds[i].pipeline.shaderBits & shader::ATE) && !(cmds[i].pipeline.shaderBits & shader::ATST_INVERT)) {
                DrawCommand &x = cmds[i]; const DrawCommand &y = cmds[i + 1]; Pipeline px = x.pipeline; px.shaderBits |= shader::ATST_INVERT;
                if (!px.depthWrite && px == y.pipeline && x.texture == y.texture && x.palette == y.palette && x.linear == y.linear && x.wrapU == y.wrapU && x.wrapV == y.wrapV &&
                    x.firstVertex == y.firstVertex && x.vertexCount == y.vertexCount && !std::memcmp(x.scissor, y.scissor, sizeof x.scissor) && !std::memcmp(&x.uniforms, &y.uniforms, sizeof x.uniforms)) {
                    x.pipeline.shaderBits &= ~(shader::ATE | shader::ATST_INVERT | (7ull << shader::ATST_SHIFT)); ++m_alfaContas[3];
                    if (k != i) cmds[k] = std::move(cmds[i]);
                    ++k; ++i; continue;
                }
            }
            if (k != i) cmds[k] = std::move(cmds[i]);
            ++k;
        }
        cmds.resize(k);
    }
    // PX21 V80zzp (usuario 26/12/2026: "a luta com a mumia caiu bastante", 33_04): folhas e grades com borda macia saem em duas passadas: quem passa
    // no teste de alfa (grava profundidade) e quem falha (a borda, sem gravar). As duas custavam o mesmo (0,83 ms cada): na segunda a placa refazia
    // tambem os pontos solidos para jogar fora. Eles acabaram de gravar a PROPRIA profundidade; com "maior" no lugar de "maior ou igual" a placa
    // recusa esses pontos antes do shader. PX21_RECUSA_SOLIDOS=0 volta.
    for (size_t i = 0; i + 1 < cmds.size(); ++i) {
        const DrawCommand &x = cmds[i]; DrawCommand &y = cmds[i + 1];
        if (!(x.pipeline.shaderBits & shader::ATE) || (x.pipeline.shaderBits & shader::ATST_INVERT) || y.pipeline.shaderBits != (x.pipeline.shaderBits | shader::ATST_INVERT)) continue;
        if (!x.pipeline.depthTest || !x.pipeline.depthWrite || !y.pipeline.depthTest || y.pipeline.depthWrite || x.pipeline.depthFunc != DepthFunc::GEqual || y.pipeline.depthFunc != DepthFunc::GEqual) continue;
        if (x.texture != y.texture || x.palette != y.palette || x.firstVertex != y.firstVertex || x.vertexCount != y.vertexCount || std::memcmp(x.scissor, y.scissor, sizeof x.scissor) || std::memcmp(&x.uniforms, &y.uniforms, sizeof x.uniforms)) continue;
        y.pipeline.depthFunc = DepthFunc::Greater;
    }
    std::lock_guard<std::mutex> lk(m_alfaMx); size_t n = 0;
    for (size_t i = 0; i < cmds.size(); ++i) {
        DrawCommand &c = cmds[i]; uint64_t &b = c.pipeline.shaderBits; int destino = 0;
        if ((b & shader::ATE) && !c.palette && !((b >> shader::RTTEXA_SHIFT) & 3u) && !((b >> shader::PALRT_SHIFT) & 7u) && !(b & shader::PALGPU)) {
            uint32_t lo = vl, hi = vh;
            if (verts) { lo = 255u; hi = 0u; for (size_t k = c.firstVertex, f = std::min<size_t>(verts->size(), size_t(c.firstVertex) + c.vertexCount); k < f; ++k) { const uint32_t a = (*verts)[k].a; lo = std::min(lo, a); hi = std::max(hi, a); } }
            bool sabe = lo <= hi;
            if (sabe && (b & shader::TME) && (b & shader::TCC)) {
                const auto it = m_alfa.find(c.texture);
                if (it == m_alfa.end() || !it->second.vale) { sabe = false;   /* V80xk6: motivo 1 = numero da textura */ }
                else {
                    const uint32_t tl = it->second.lo, th = it->second.hi, tfx = uint32_t(b >> shader::TFX_SHIFT) & 3u;
                    if (tfx == 0u) { lo = std::min(tl * lo / 128u, 255u); hi = std::min(th * hi / 128u, 255u); }
                    else if (tfx == 2u) { lo = std::min(tl + lo, 255u); hi = std::min(th + hi, 255u); }
                    else { lo = tl; hi = th; }
                }
            }
            if (sabe) {
                const float l = float(lo), h = float(hi), r = c.uniforms.aref; bool todos = false, nenhum = false;
                switch (uint32_t(b >> shader::ATST_SHIFT) & 7u) {
                case 0: nenhum = true; break;
                case 1: todos = true; break;
                case 2: todos = h < r; nenhum = l >= r; break;
                case 3: todos = h <= r; nenhum = l > r; break;
                case 4: todos = l == r && h == r; nenhum = r < l || r > h; break;
                case 5: todos = l >= r; nenhum = h < r; break;
                case 6: todos = l > r; nenhum = h <= r; break;
                default: todos = r < l || r > h; nenhum = l == r && h == r; break;
                }
                if (b & shader::ATST_INVERT) std::swap(todos, nenhum);
                
                destino = todos ? 1 : nenhum ? 2 : 0;
            }
        }
        // V80xk3: passada dos que FALHARAM quando so alfa 0 falha (>= 1 ou > 0), sem gravar profundidade, na mistura (Cs - Cd) x As + Cd ou
        // Cs x As + Cd: com As = 0 a cor do alvo fica igual, ou seja, a placa trabalha para nao mudar nada. Com o alfa do alvo gravado ela ainda
        // zera esse alfa: so sai com PX21_ALFA_PASSADAS=2 (em teste).
        if (!destino && (b & shader::ATST_INVERT) && !c.pipeline.depthWrite && !(b & (shader::FBA | shader::PABE)) && !((b >> shader::FACTOR_SHIFT) & 3u)) {
            const uint32_t at = uint32_t(b >> shader::ATST_SHIFT) & 7u, mul = uint32_t(b >> shader::MUL_SHIFT) & 7u; const BlendState &m = c.pipeline.blend;
            const bool soZero = (at == 5u && c.uniforms.aref <= 1.0f) || (at == 6u && c.uniforms.aref <= 0.0f);
            const bool comum = m.enable && m.op == BlendOp::Add && ((mul == 0u && m.src == BlendFactor::Src1Alpha && m.dst == BlendFactor::InvSrc1Alpha) ||
                                                                     (mul == 1u && m.src == BlendFactor::One && m.dst == BlendFactor::One));
            if (soZero && comum && (!(c.pipeline.colorMask & 8u) || modoAlfa == 2)) destino = 2;
        }
        if (destino == 2) { ++m_alfaContas[1]; continue; }
        if (destino == 1) { b &= ~(shader::ATE | shader::ATST_INVERT | (7ull << shader::ATST_SHIFT)); ++m_alfaContas[0]; } else if (b & shader::ATE) {
            ++m_alfaContas[2];
        }
        if (n != i) cmds[n] = std::move(c);
        ++n;
    }
    cmds.resize(n);
}
PipelineId Gravador::createPipeline(const PipelineDesc &desc) {
    const PipelineId id = m_proxPipe++;
    postar([this, id, desc] {
        m->pipesN[id].desc = desc;
        // V80xk: o pipeline nativo nascia no PRIMEIRO USO (o brilho do poder parava o jogo 244 ms). Agora, assim que e pedido (na abertura,
        // px21preparo), as duas formas (so cor; cor + profundidade) sao feitas numa thread propria e entram no mapa pela thread de gravacao.
        auto pr = m->progs.find(desc.program); if (pr == m->progs.end() || !pr->second.ok) return;
        const rhi::PipelineGraficoDesc so = Impl::descNativo(pr->second, desc, true, false), comProf = Impl::descNativo(pr->second, desc, true, true);
        std::lock_guard<std::mutex> lk(m_aquecerMx);
        m_aquecer.emplace_back([this, id, so, comProf] {
            const rhi::PipelineId a = m_d->criarPipeline(so), b = m_d->criarPipeline(comProf);
            postar([this, id, a, b] { auto it = m->pipesN.find(id); if (it == m->pipesN.end()) return;
                                      if (a) it->second.porFormato.emplace(1u, a); if (b) it->second.porFormato.emplace(3u, b); }, 0);
        });
    }, 0, "criar pipeline nativo");
    return id;
}
void Gravador::submitJa(const NativePass &pass, std::vector<NativeDraw> &&draws) {
    m->antesDeOutra();
    TextureId cor = pass.color, prof = pass.depth && m->tex.count(pass.depth) ? pass.depth : 0;
    if (!m->tex.count(cor)) return;
    if (m->desv(cor)) m->voltar("desenho nativo"); else if (m->desviado) for (const NativeDraw &d : draws) for (uint8_t i = 0; i < d.textureCount && i < 4; ++i) if (m->desv(d.textures[i].texture)) m->baixar(); // V80zj
    if (m->naTela(cor)) m->voltarTela("desenho nativo"); else if (m->telaViva) for (const NativeDraw &d : draws) for (uint8_t i = 0; i < d.textureCount && i < 4; ++i) if (m->naTela(d.textures[i].texture)) m->baixarTela(); // V80zl
    m->brilhoNoQuadro = true; // V80qg
    for (NativeDraw &d : draws) for (uint8_t i = 0; i < d.textureCount && i < 4; ++i) // V80qf: espelho
        if (d.textures[i].texture == cor) d.textures[i].texture = m->espelho(cor);
    std::vector<rhi::ImagemId> le;
    for (const NativeDraw &d : draws) for (uint8_t i = 0; i < d.textureCount && i < 4; ++i) {
        const TextureId t = d.textures[i].texture;
        if (t && t != cor && t != prof && m->escritas.count(t) && std::find(le.begin(), le.end(), t) == le.end()) le.push_back(t);
    }
    m->abrirPasse(cor, prof, pass.width, pass.height, std::move(le), pass.clearColor, pass.clearRgba, pass.clearDepth && prof, pass.clearDepthValue);
    rhi::Lista &l = m->L();
    l.marcaTempo(rhi::Trecho::Nativo); // V80rs
    for (const NativeDraw &d : draws) {
        auto pi = m->pipesN.find(d.pipeline); if (pi == m->pipesN.end() || !d.count) continue;
        const PipelineDesc &pd = pi->second.desc;
        const uint32_t fmt = (cor ? 1u : 0u) | (prof ? 2u : 0u);
        rhi::PipelineId &rp = pi->second.porFormato[fmt];
        if (!rp) {
            auto pr = m->progs.find(pd.program); if (pr == m->progs.end() || !pr->second.ok) continue;
            const rhi::PipelineGraficoDesc g = Impl::descNativo(pr->second, pd, cor != 0, prof != 0); // V80xk
            rp = m_d->criarPipeline(g);
            if (!rp) { rp = ~0u; std::fprintf(stderr, "[PX21-GRAVADOR-V80py] pipeline nativo falhou (fica marcado: nao tenta de novo)\n"); }
        }
        if (rp == ~0u) continue;
        l.pipeline(rp);
        rhi::Ligacao lg;
        for (uint8_t i = 0; i < d.constantCount && i < 1; ++i) { // so o slot 0 (o brilho usa um bloco)
            auto b = m->bufs.find(d.constants[i].buffer); if (b == m->bufs.end()) continue;
            const uint32_t n = d.constants[i].size ? d.constants[i].size : uint32_t(b->second.dados.size() - d.constants[i].offset);
            auto t = m_d->transiente(n, 256); std::memcpy(t.ptr, b->second.dados.data() + d.constants[i].offset, n);
            lg.constantes = t.buffer; lg.deslocConstantes = t.desloc; lg.bytesConstantes = n;
        }
        lg.ligaTexturas = true;
        for (uint8_t i = 0; i < d.textureCount && i < 4; ++i) lg.texturas[d.textures[i].slot & 3u] = m->indice(d.textures[i].texture, d.textures[i].linear, d.textures[i].wrapU, d.textures[i].wrapV);
        l.ligar(lg);
        if (d.scissor[2] > 0) m->recorte(d.scissor); else l.recorte(rhi::Retangulo{0, 0, pass.width, pass.height});
        l.desenhar(d.count, d.instances, d.first, 0);
    }
    m->sujou(cor);
}
} // namespace px21gfx
