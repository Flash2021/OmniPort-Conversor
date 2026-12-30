// PX21 V80zp: METALFX (Mac com chip da Apple, iPhone e iPad): ampliacao temporal (macOS 13 / iOS 16) e geracao de quadros 2x (macOS 26 / iOS 26).
// So codigo: o teste de verdade e num Mac (etapa 20). Escrito pelas declaracoes da documentacao da Apple e pelos dois exemplos oficiais.
// Convencoes (conferidas neles; as nossas sao as mesmas do Vulkan):
//  - movimento = posicao anterior - atual, em pixels da cena, x para a direita e y para BAIXO -> motionVectorScale = 1 (a Apple da o exemplo: objeto que
//    desce e vai para a direita 10 pontos = (-10,-10));
//  - tremor = quanto a imagem foi deslocada, em pixels, direita e baixo (no exemplo: uv - texelJitter desfaz o tremor) -> mesmo sinal do Gravador;
//  - profundidade invertida (1 = perto) -> depthReversed = YES; perto/longe sao distancias de verdade (perto < longe), campo de visao vertical em GRAUS;
//  - HUD: colorTexture = cena ampliada SEM HUD, uiTexture = a mesma COM HUD e uiTextureComposited = YES (o "composited UI" da Apple);
//  - prevColorTexture tem que ser a colorTexture da chamada anterior de encode: quadro pulado = shouldResetHistory;
//  - com o ampliador ligado ao gerador (descriptor.scaler), os tamanhos e os formatos de distancia e movimento vem dele e o tremor fica em 0 (como no exemplo).
// As duas pecas nascem JUNTAS (Par) numa thread de preparo: o gerador usa o ampliador, e nenhum dos dois e tocado por duas threads ao mesmo tempo.
#pragma once
#include <TargetConditionals.h>
#if defined(__has_include)
#if __has_include(<MetalFX/MetalFX.h>) && (TARGET_OS_OSX || (TARGET_OS_IOS && !TARGET_OS_SIMULATOR))
#define PX21_TEM_METALFX 1
#endif
#endif
#ifdef PX21_TEM_METALFX
#import <Metal/Metal.h>
#import <MetalFX/MetalFX.h>
#include <cstdint>
#include <cstdio>
// a geracao so existe no SDK 26 (Xcode 26); num SDK mais velho o jogo compila so com a ampliacao
#if (TARGET_OS_OSX && defined(__MAC_OS_X_VERSION_MAX_ALLOWED) && __MAC_OS_X_VERSION_MAX_ALLOWED >= 260000) || (TARGET_OS_IOS && defined(__IPHONE_OS_VERSION_MAX_ALLOWED) && __IPHONE_OS_VERSION_MAX_ALLOWED >= 260000)
#define PX21_TEM_METALFX_FG 1
#endif

namespace px21mfx {

inline bool temAmpliacao(id<MTLDevice> dev) {
    if (@available(macOS 13.0, iOS 16.0, *)) return [MTLFXTemporalScalerDescriptor supportsDevice:dev];
    return false;
}
inline bool temGeracao(id<MTLDevice> dev) {
#ifdef PX21_TEM_METALFX_FG
    if (@available(macOS 26.0, iOS 26.0, *)) return [MTLFXFrameInterpolatorDescriptor supportsDevice:dev];
#endif
    (void)dev; return false;
}
inline bool usoServe(id<MTLTexture> t, MTLTextureUsage precisa) { return t && (t.usage & precisa) == precisa; } // sem o uso certo o MetalFX da imagem preta, sem avisar
inline bool mede(id<MTLTexture> t, uint32_t w, uint32_t h) { return t && t.width == w && t.height == h; }

struct Meio { id<MTLTexture> semHud = nil, semHudAntes = nil, comHud = nil, profundidade = nil, movimento = nil, saida = nil;
              float ms = 16.7f, perto = 1.0f, longe = 1000.0f, campoV = 1.0f, proporcao = 4.0f / 3.0f; bool recomecar = false; };

class Par {
public:
    bool tamanho(uint32_t w, uint32_t h, uint32_t sw, uint32_t sh) const { return m_sc && w == m_w && h == m_h && sw == m_sw && sh == m_sh; }
    bool comGerador() const { return m_fi != nil; }
    bool tentouGerador() const { return m_tentou; }
    // thread de preparo. Falso = sem ampliacao neste tamanho; sem o gerador o par ainda serve (comGerador() diz)
    bool preparar(id<MTLDevice> dev, uint32_t w, uint32_t h, uint32_t sw, uint32_t sh, bool gerador) {
        if (!w || !h || !sw || !sh) return false;
        if (@available(macOS 13.0, iOS 16.0, *)) {
            float menor = 1.0f, maior = 3.0f; // (macOS 13 nao informa)
            if (@available(macOS 14.0, iOS 17.0, *)) { menor = [MTLFXTemporalScalerDescriptor supportedInputContentMinScaleForDevice:dev]; maior = [MTLFXTemporalScalerDescriptor supportedInputContentMaxScaleForDevice:dev]; }
            const float ex = float(sw) / float(w), ey = float(sh) / float(h);
            if (ex < menor - 0.001f || ey < menor - 0.001f || ex > maior + 0.001f || ey > maior + 0.001f) {
                std::fprintf(stderr, "[PX21-METALFX-V80zp] %ux%u -> %ux%u fora do que a placa amplia (%.2fx a %.2fx)\n", w, h, sw, sh, menor, maior); return false; }
            MTLFXTemporalScalerDescriptor *d = [MTLFXTemporalScalerDescriptor new];
            d.inputWidth = w; d.inputHeight = h; d.outputWidth = sw; d.outputHeight = sh;
            d.colorTextureFormat = MTLPixelFormatRGBA8Unorm; d.outputTextureFormat = MTLPixelFormatRGBA8Unorm;
            d.depthTextureFormat = MTLPixelFormatDepth32Float; d.motionTextureFormat = MTLPixelFormatRG16Float;
            d.autoExposureEnabled = NO;                 // a imagem do jogo ja tem o brilho final
            d.requiresSynchronousInitialization = YES;  // ja estamos fora da thread de gravacao: sai pronto, sem versao provisoria mais lenta
            id<MTLFXTemporalScaler> s = [d newTemporalScalerWithDevice:dev];
            if (!s) { std::fprintf(stderr, "[PX21-METALFX-V80zp] a placa recusou a ampliacao %ux%u -> %ux%u\n", w, h, sw, sh); return false; }
            s.motionVectorScaleX = 1.0f; s.motionVectorScaleY = 1.0f; s.depthReversed = YES; s.inputContentWidth = w; s.inputContentHeight = h;
            m_sc = s; m_w = w; m_h = h; m_sw = sw; m_sh = sh; m_novo = true;
            if (gerador) { m_tentou = true; criarGerador(dev, s); }
            return true;
        }
        return false;
    }
    bool ampliar(id<MTLCommandBuffer> cb, id<MTLTexture> cor, id<MTLTexture> prof, id<MTLTexture> mov, id<MTLTexture> saida, const float tremor[2], bool recomecar) {
        if (@available(macOS 13.0, iOS 16.0, *)) {
            id<MTLFXTemporalScaler> s = (id<MTLFXTemporalScaler>)m_sc;
            if (!s || !mede(cor, m_w, m_h) || !mede(prof, m_w, m_h) || !mede(mov, m_w, m_h) || !mede(saida, m_sw, m_sh)) return false;
            if (!usoServe(cor, s.colorTextureUsage) || !usoServe(prof, s.depthTextureUsage) || !usoServe(mov, s.motionTextureUsage) || !usoServe(saida, s.outputTextureUsage)) {
                std::fprintf(stderr, "[PX21-METALFX-V80zp] imagem sem o uso que a ampliacao pede\n"); return false; }
            s.colorTexture = cor; s.depthTexture = prof; s.motionTexture = mov; s.outputTexture = saida;
            s.jitterOffsetX = tremor[0]; s.jitterOffsetY = tremor[1]; s.reset = (recomecar || m_novo) ? YES : NO; m_novo = false;
            [s encodeToCommandBuffer:cb]; return true;
        }
        return false;
    }
    MTLTextureUsage usoCor() const {
#ifdef PX21_TEM_METALFX_FG
        if (@available(macOS 26.0, iOS 26.0, *)) if (m_fi) return ((id<MTLFXFrameInterpolator>)m_fi).colorTextureUsage;
#endif
        return MTLTextureUsageShaderRead;
    }
    MTLTextureUsage usoSaida() const {
#ifdef PX21_TEM_METALFX_FG
        if (@available(macOS 26.0, iOS 26.0, *)) if (m_fi) return ((id<MTLFXFrameInterpolator>)m_fi).outputTextureUsage;
#endif
        return MTLTextureUsageShaderRead | MTLTextureUsageShaderWrite;
    }
    bool gerar(id<MTLCommandBuffer> cb, const Meio &q) {
#ifdef PX21_TEM_METALFX_FG
        if (@available(macOS 26.0, iOS 26.0, *)) {
            id<MTLFXFrameInterpolator> f = (id<MTLFXFrameInterpolator>)m_fi; if (!f) return false;
            if (!mede(q.semHud, m_sw, m_sh) || !mede(q.semHudAntes, m_sw, m_sh) || !mede(q.comHud, m_sw, m_sh) || !mede(q.saida, m_sw, m_sh) || !mede(q.profundidade, m_w, m_h) || !mede(q.movimento, m_w, m_h)) return false;
            if (!usoServe(q.semHud, f.colorTextureUsage) || !usoServe(q.semHudAntes, f.colorTextureUsage) || !usoServe(q.comHud, f.uiTextureUsage) || !usoServe(q.saida, f.outputTextureUsage) ||
                !usoServe(q.profundidade, f.depthTextureUsage) || !usoServe(q.movimento, f.motionTextureUsage)) { std::fprintf(stderr, "[PX21-METALFX-V80zp] imagem sem o uso que a geracao pede\n"); return false; }
            f.colorTexture = q.semHud; f.prevColorTexture = q.semHudAntes; f.uiTexture = q.comHud; f.uiTextureComposited = YES; f.outputTexture = q.saida;
            f.depthTexture = q.profundidade; f.motionTexture = q.movimento; f.depthReversed = YES; f.motionVectorScaleX = 1.0f; f.motionVectorScaleY = 1.0f;
            f.deltaTime = q.ms / 1000.0f; f.nearPlane = q.perto; f.farPlane = q.longe; f.fieldOfView = q.campoV * 57.29577951f; f.aspectRatio = q.proporcao;
            f.shouldResetHistory = q.recomecar ? YES : NO;
            [f encodeToCommandBuffer:cb]; return true;
        }
#endif
        (void)cb; (void)q; return false;
    }
private:
    void criarGerador(id<MTLDevice> dev, id ampliador) {
#ifdef PX21_TEM_METALFX_FG
        if (@available(macOS 26.0, iOS 26.0, *)) {
            MTLFXFrameInterpolatorDescriptor *d = [MTLFXFrameInterpolatorDescriptor new];
            d.colorTextureFormat = MTLPixelFormatRGBA8Unorm; d.outputTextureFormat = MTLPixelFormatRGBA8Unorm; d.uiTextureFormat = MTLPixelFormatRGBA8Unorm;
            d.scaler = (id<MTLFXFrameInterpolatableScaler>)ampliador; // tamanhos e formatos de distancia e movimento vem dele
            m_fi = [d newFrameInterpolatorWithDevice:dev];
            std::fprintf(stderr, "[PX21-METALFX-V80zp] geracao de quadros %s\n", m_fi ? "pronta" : "recusada pela placa");
        }
#endif
        (void)dev; (void)ampliador;
    }
    id m_sc = nil, m_fi = nil; // (id: os tipos so existem nos sistemas novos)
    uint32_t m_w = 0, m_h = 0, m_sw = 0, m_sh = 0; bool m_novo = true, m_tentou = false;
};

} // namespace px21mfx
#endif
