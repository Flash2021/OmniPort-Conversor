// usa de verdade as pecas separadas: saves, idioma e controle. Uso: uso_pecas PASTA_VAZIA. A janela aqui e de mentira (teclas escolhidas pelo teste).
#include "runtime/reescrita/px21_jogo.h"
#include "runtime/reescrita/px21_saves_pc.h"
#include "runtime/reescrita/px21_controle_pc.h"
#include "runtime/reescrita/px21_idioma.h"
#include "runtime/reescrita/px21_janela.h"
#include <cstdio>
#include <fstream>
#include <map>
static std::map<std::string, int> nomes; static int apertada = -1, botaoAp = -1; static bool temPad = false; static float ex[4] = {};
static int cod(const char *n) { return nomes.emplace(n, int(nomes.size()) + 1).first->second; }
namespace px21janela { bool controle(int i) { return temPad && i == 0; } int codigoTecla(const char *n) { return cod(n); } int codigoBotao(const char *n) { return cod(n); }
bool teclaNativa(int c) { return c == apertada; } bool botaoNativo(int, int c) { return c == botaoAp; } float eixo(int, int a) { return ex[a]; } }
static int lingua = 0; namespace px21menu { int idioma() { return lingua; } }
static int falhas = 0; static void ve(bool ok, const char *o) { std::printf("%s %s\n", ok ? "ok   " : "FALHA", o); falhas += !ok; }
static bool Start() { return true; }
int main(int, char **v) {
    namespace fs = std::filesystem; const fs::path d = v[1];
    using px21saves::Lido; px21saves::definirPasta(d / "saves"); constexpr uint32_t T = 5000; std::vector<uint8_t> a(T), b(T, 9);
    for (uint32_t i = 0; i < T; ++i) a[i] = uint8_t(i * 7);
    ve(px21saves::lerSlot(0, b.data(), T) == Lido::nenhum && b[0] == 9, "slot vazio: nao mexe na memoria");
    ve(px21saves::gravarSlot(0, a) && px21saves::lerSlot(0, b.data(), T) == Lido::ok && a == b, "grava e le igual");
    ve(px21saves::lerSlot(1, b.data(), T) == Lido::nenhum, "os slots sao separados");
    ve(px21saves::lerSlot(0, b.data(), T - 4) == Lido::estragado, "tamanho de outro jogo e recusado");
    fs::rename(d / "saves/slot1.sav", d / "saves/Slot1.SAV"); ve(px21saves::lerSlot(0, b.data(), T) == Lido::ok, "nome com maiusculas tambem vale");
    { std::fstream f(d / "saves/Slot1.SAV", std::ios::in | std::ios::out | std::ios::binary); f.seekp(1000); f.put(char(0x55)); f.seekp(1001); f.put(char(0x55)); }
    std::fill(b.begin(), b.end(), uint8_t(9)); ve(px21saves::lerSlot(0, b.data(), T) == Lido::estragado && b[0] == 9 && b[T - 1] == 9, "arquivo estragado e recusado e a memoria fica como estava");
    ve(px21saves::gravarSlot(0, a) && px21saves::lerSlot(0, b.data(), T) == Lido::ok, "gravar por cima conserta");
    ve(fs::file_size(d / "saves/Slot1.SAV") == T + 64u, "tamanho do arquivo");
    { std::ofstream f(d / "pt_br.txt", std::ios::binary); char h[40]; std::snprintf(h, sizeof h, "%016llx|", (unsigned long long)px21idioma::marca("Options", 7)); f << "# nome: Portugu\xC3\xAAs\r\n" << h << "Op\xC3\xA7\xC3\xB5""es\r\nlinha ruim\r\n"; }
    ve(px21idioma::linguas().size() == 1 && px21idioma::linguas()[0].nome == "Portugu\xC3\xAAs", "idioma achado pelo arquivo");
    ve(px21idioma::T("Options") == "Options", "em ingles fica o original"); lingua = 1;
    ve(px21idioma::T("Options") == "Op\xC3\xA7\xC3\xB5""es" && px21idioma::T("Outro") == "Outro", "traduz, e sem traducao fica o original");
    ve(px21idioma::combinar("pt-PT") == "pt_br" && px21idioma::combinar("en_US.UTF-8") == "en" && px21idioma::combinar("ja").empty(), "lingua do sistema");
    const auto le = [](int p) { std::array<uint8_t, 8> x{}; x.fill(128); px21controle::lerDispositivos(p, x.data()); return x; };
    auto x = le(0); ve(x[2] == 0xFF && x[3] == 0xFF && x[6] == 128, "nada apertado");
    apertada = cod("Space"); x = le(0); ve(x[3] == 0xBF && x[2] == 0xFF, "Espaco = X"); x = le(1); ve(x[3] == 0xFF, "teclado nao vale na porta 2");
    apertada = cod("W"); x = le(0); ve(x[2] == 0xEF && x[7] == 1, "W = cima e analogico");
    apertada = cod("Return"); x = le(0); ve(x[2] == 0xFF && x[3] == 0xBF, "Enter = so X"); px21jogo::enterValeStart = Start; x = le(0); ve(x[2] == 0xF7 && x[3] == 0xBF, "Enter = X e START quando o jogo pede");
    temPad = true; botaoAp = cod("a"); ex[0] = 1.0f; ex[1] = -1.0f; x = le(0); ve(x[2] == 0xFF && x[3] == 0xBF && x[6] == 255 && x[7] == 1, "controle ligado: vale ele e o teclado trava");
    std::printf("falhas %d\n", falhas); return falhas != 0;
}
