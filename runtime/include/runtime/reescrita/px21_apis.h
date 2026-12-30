// PX21 V80ui: quais APIs graficas funcionam neste PC, e qual usar.
// escolher() roda uma vez, antes da janela: testa as APIs da plataforma e poe em PX21_GFX_API (PX21_GL_COMPAT/PX21_GL_ES) a pedida, se
// funcionar, ou a melhor que funcione. O px21.ini nao e alterado. Nomes = os do px21.ini (vulkan, opengl, opengl_compativel, ...).
#pragma once
namespace px21apis {
void escolher();
bool funciona(const char *ini); // "automatico" sempre
bool emUso(const char *ini);    // V82a: esta escolha do settings.ini daria a API que ja esta rodando?
bool automatica();              // o usuario deixou no automatico
bool proxima();                 // a atual falhou ao abrir: passa para a seguinte; false = acabaram
void avisarSemApi();            // caixa de mensagem
} // namespace px21apis
