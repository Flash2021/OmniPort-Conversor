// PX21 V80qm (etapa 9b, passo d): SHADERS PARA O DIRECT3D. O corpo do shader e o mesmo das outras APIs (contrato da px21rhi); aqui ele
// ganha o CABECALHO DO D3D, vira SPIR-V (shaderc) e depois HLSL (SPIRV-Cross), que o D3DCompile do proprio Windows compila.
// Ligacoes (iguais no D3D11 e no D3D12):
//   texturas dos slots 0..3   -> t0..t3 + s0..s3            constantes empurradas -> b7 (root constants no D3D12)
//   bloco do lote (set 1, 0)  -> b0                         armazenamento (set 1, 1 e 2) -> t4, t5 (SRV, so leitura)
// O Y: no contrato o NDC -1 e a linha 0 (em cima), no D3D o NDC +1 e o topo: o ultimo estagio antes do raster inverte o Y (a frente dos
// triangulos fica como no Vulkan: horario na tela). Variaveis entre estagios: TEXCOORD{posicao*4+componente} (o FXC empacota sozinho).
// So compila no Windows (ou na conferencia com o MinGW).
#if defined(_WIN32)
#include "runtime/gfx/px21_rhi.h"
#include <shaderc/shaderc.h>
#include <spirv_cross/spirv_cross_c.h>
#include <algorithm>
#include <string>
#include <vector>

namespace px21rhi {

std::string cabecalhoD3D(Estagio e, bool blocos) { // V80zq: blocos = nivel 10: registros em blocos de constantes de tamanho fixo (96 e 80), como no OpenGL 3.3
    std::string h = "#version 450\n"
                    "layout(set = 0, binding = 0) uniform sampler2D px21Slot0;\nlayout(set = 0, binding = 1) uniform sampler2D px21Slot1;\n"
                    "layout(set = 0, binding = 2) uniform sampler2D px21Slot2;\nlayout(set = 0, binding = 3) uniform sampler2D px21Slot3;\n"
                    "#define PX21_TEXTURA(k) px21Slot##k\n"
                    "#define PX21_LAYOUT_CONSTANTES layout(push_constant)\n"
                    "#define PX21_LAYOUT_BLOCO layout(std140, set = 1, binding = 0)\n"
                    "#define PX21_LAYOUT_ARMAZ(n) layout(std430, set = 1, binding = n)\n"
                    "#define PX21_VARYING(l, c) layout(location = l * 4 + c)\n"
                    "#define PX21_VERTICE gl_VertexIndex\n"
                    "#define PX21_ARMAZ_SO_LEITURA readonly buffer\n#define PX21_N_DESENHOS\n#define PX21_N_LOTES\n";
    if (blocos) { const std::string a = "#define PX21_LAYOUT_ARMAZ(n) layout(std430, set = 1, binding = n)\n", b = "#define PX21_ARMAZ_SO_LEITURA readonly buffer\n#define PX21_N_DESENHOS\n#define PX21_N_LOTES\n"; h.replace(h.find(a), a.size(), "#define PX21_LAYOUT_ARMAZ(n) layout(std140, set = 1, binding = n)\n"); h.replace(h.find(b), b.size(), "#define PX21_ARMAZ_SO_LEITURA uniform\n#define PX21_N_DESENHOS 96\n#define PX21_N_LOTES 80\n"); }
    if (e == Estagio::Vertice) h += "layout(location = 15) in int px21Instancia;\n#define PX21_INSTANCIA px21Instancia\n";
    else h += "#define PX21_INSTANCIA 0\n";
    return h;
}

// corpo do contrato (ou fonte completa com #version) -> HLSL. modelo: 50 (D3D11) ou 51 (D3D12). inverterY: ultimo estagio antes do raster.
std::string paraHlsl(const std::string &corpo, Estagio e, unsigned modelo, bool inverterY, const std::vector<Especializacao> &esp, std::string &erro) {
    const std::string fonte = corpo.rfind("#version", 0) == 0 ? corpo : cabecalhoD3D(e, modelo < 50) + corpo;
    shaderc_compiler_t c = shaderc_compiler_initialize();
    shaderc_compile_options_t o = shaderc_compile_options_initialize();
    shaderc_compile_options_set_target_env(o, shaderc_target_env_vulkan, shaderc_env_version_vulkan_1_1);
    shaderc_compile_options_set_optimization_level(o, shaderc_optimization_level_performance);
    const shaderc_shader_kind k = e == Estagio::Vertice ? shaderc_vertex_shader : e == Estagio::Pixel ? shaderc_fragment_shader :
                                  e == Estagio::Geometria ? shaderc_geometry_shader : shaderc_compute_shader;
    shaderc_compilation_result_t r = shaderc_compile_into_spv(c, fonte.data(), fonte.size(), k, "px21", "main", o);
    std::string hlsl;
    if (shaderc_result_get_compilation_status(r) != shaderc_compilation_status_success) erro = shaderc_result_get_error_message(r);
    else {
        const SpvId *spv = reinterpret_cast<const SpvId *>(shaderc_result_get_bytes(r));
        const size_t n = shaderc_result_get_length(r) / 4;
        spvc_context ctx = nullptr; spvc_context_create(&ctx);
        spvc_parsed_ir ir = nullptr; spvc_compiler comp = nullptr; spvc_compiler_options op = nullptr;
        if (spvc_context_parse_spirv(ctx, spv, n, &ir) == SPVC_SUCCESS &&
            spvc_context_create_compiler(ctx, SPVC_BACKEND_HLSL, ir, SPVC_CAPTURE_MODE_TAKE_OWNERSHIP, &comp) == SPVC_SUCCESS) {
            spvc_compiler_create_compiler_options(comp, &op);
            spvc_compiler_options_set_uint(op, SPVC_COMPILER_OPTION_HLSL_SHADER_MODEL, modelo);
            spvc_compiler_options_set_bool(op, SPVC_COMPILER_OPTION_HLSL_POINT_SIZE_COMPAT, SPVC_TRUE); // V80zq: o HLSL nao tem tamanho de ponto: ignora (sem isto o programa do menu e do HUD era recusado inteiro)
            spvc_compiler_options_set_bool(op, SPVC_COMPILER_OPTION_FLIP_VERTEX_Y, inverterY ? SPVC_TRUE : SPVC_FALSE);
            spvc_compiler_install_compiler_options(comp, op);
            const SpvExecutionModel st = e == Estagio::Vertice ? SpvExecutionModelVertex : e == Estagio::Pixel ? SpvExecutionModelFragment :
                                         e == Estagio::Geometria ? SpvExecutionModelGeometry : SpvExecutionModelGLCompute;
            auto ligar = [&](unsigned set, unsigned bind, unsigned cbv, unsigned srv, unsigned smp) {
                spvc_hlsl_resource_binding b; spvc_hlsl_resource_binding_init(&b);
                b.stage = st; b.desc_set = set; b.binding = bind;
                b.cbv.register_binding = cbv; b.srv.register_binding = srv; b.sampler.register_binding = smp; b.uav.register_binding = srv;
                spvc_compiler_hlsl_add_resource_binding(comp, &b);
            };
            for (unsigned i = 0; i < 4; ++i) ligar(0, i, 0, i, i);          // texturas t0..t3 / s0..s3
            ligar(1, 0, 0, 0, 0);                                         // bloco do lote b0
            ligar(1, 1, 1, 4, 0); ligar(1, 2, 2, 5, 0);                    // armazenamento t4, t5
            ligar(SPVC_HLSL_PUSH_CONSTANT_DESC_SET, SPVC_HLSL_PUSH_CONSTANT_BINDING, 7, 0, 0); // constantes empurradas b7
            for (const Especializacao &x : esp) { // constantes de especializacao: o valor vira o padrao (o HLSL nao tem especializacao)
                spvc_constant cst = spvc_compiler_get_constant_handle(comp, x.id);
                (void)cst;
                const spvc_specialization_constant *sc = nullptr; size_t nsc = 0;
                spvc_compiler_get_specialization_constants(comp, &sc, &nsc);
                for (size_t i = 0; i < nsc; ++i) if (sc[i].constant_id == x.id) {
                    spvc_constant h = spvc_compiler_get_constant_handle(comp, sc[i].id);
                    spvc_constant_set_scalar_u32(h, 0, 0, x.valor);
                }
            }
            const char *out = nullptr;
            if (spvc_compiler_compile(comp, &out) == SPVC_SUCCESS && out) hlsl = out;
            else erro = spvc_context_get_last_error_string(ctx);
        } else erro = spvc_context_get_last_error_string(ctx);
        spvc_context_destroy(ctx);
    }
    shaderc_result_release(r); shaderc_compile_options_release(o); shaderc_compiler_release(c);
    return hlsl;
}

// PX21 V81w: ENTRADA DO PIXEL = SAIDA DO VERTICE. No Direct3D os dois estagios casam pelo registrador, que o compilador distribui na ordem da lista: basta o
// pixel nao declarar um valor (o tradutor so declara o que ele usa) para todos os seguintes chegarem trocados (o cenario saia todo preto). Aqui a lista do
// pixel e refeita com as linhas do vertice, na mesma ordem e com os mesmos tipos; os que ele nao usa entram com um nome qualquer. (Vulkan, OpenGL e Metal
// casam pela posicao ou pelo nome: la isto nao existe.) Devolve o HLSL do pixel; 'aviso' = o que o pixel pede e o vertice nao entrega.
std::string casarEstagios(const std::string &vs, const std::string &ps, std::string &aviso) {
    struct Campo { std::string tipo, nome, sem; };
    auto bloco = [](const std::string &h, const char *qual, size_t &a, size_t &b) { // [a, b) = as linhas de dentro da estrutura
        a = h.find(qual); if (a == std::string::npos) return false;
        a = h.find("{\n", a); if (a == std::string::npos) return false;
        a += 2; b = h.find("};", a); return b != std::string::npos;
    };
    auto lista = [](const std::string &h, size_t a, size_t b) {
        std::vector<Campo> v;
        while (a < b) {
            const size_t f = h.find('\n', a); if (f == std::string::npos || f > b) break;
            const std::string l = h.substr(a, f - a); a = f + 1;
            const size_t t = l.find(" : "), pv = l.find(';'); if (t == std::string::npos || pv == std::string::npos) continue;
            const size_t n = l.rfind(' ', t - 1), i = l.find_first_not_of(' ');
            v.push_back({l.substr(i, n - i), l.substr(n + 1, t - n - 1), l.substr(t + 3, pv - t - 3)});
        }
        return v;
    };
    size_t va, vb, pa, pb;
    if (!bloco(vs, "struct SPIRV_Cross_Output\n", va, vb) || !bloco(ps, "struct SPIRV_Cross_Input\n", pa, pb)) return ps; // (pixel sem entrada: nada a casar)
    const std::vector<Campo> sai = lista(vs, va, vb); std::vector<Campo> entra = lista(ps, pa, pb);
    std::string novo; int sobra = 0;
    for (const Campo &s : sai) {
        const auto e = std::find_if(entra.begin(), entra.end(), [&](const Campo &x) { return x.sem == s.sem; });
        if (e != entra.end()) {
            if (e->tipo != s.tipo) aviso = s.sem + ": o vertice entrega '" + s.tipo + "' e o pixel le '" + e->tipo + "'";
            novo += "    " + e->tipo + " " + e->nome + " : " + e->sem + ";\n"; entra.erase(e);
        } else if (s.sem.rfind("TEXCOORD", 0) == 0) novo += "    " + s.tipo + " px21Sobra" + std::to_string(sobra++) + " : " + s.sem + ";\n";
        else novo += "    " + s.tipo + " px21Sobra" + std::to_string(sobra++) + " : " + s.sem + ";\n"; // (posicao e recorte tambem ocupam registrador)
    }
    for (const Campo &e : entra) { // valores que a propria placa da ao pixel (frente/costas...) vao no fim; os outros sao erro nosso
        novo += "    " + e.tipo + " " + e.nome + " : " + e.sem + ";\n";
        if (e.sem.rfind("TEXCOORD", 0) == 0) aviso = e.sem + ": o vertice nao entrega";
    }
    return ps.substr(0, pa) + novo + ps.substr(pb);
}

} // namespace px21rhi
#endif
