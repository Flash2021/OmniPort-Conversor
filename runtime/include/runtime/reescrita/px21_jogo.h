#pragma once
// Identidade do jogo (modelo: o converter.py preenche a do jogo em final/enderecos/runtime/reescrita/px21_jogo.h).
namespace px21jogo {
inline constexpr const char *kNome = "Nome do jogo";        // janela e mensagens
inline constexpr const char *kPrograma = "slus_000.00";     // executavel dentro do disco (minusculas)
inline constexpr const char *kPastaAntiga = "nome-do-jogo"; // pasta de configuracao no sistema
inline constexpr char kMarcaSave[9] = "PX21SAVE";           // 8 letras no comeco de cada save
inline constexpr const char *kSavePs2 = "BASLUS-00000";     // pasta do save no cartao do PS2
inline bool (*enterValeStart)() = [] { return false; };     // em que telas o Enter tambem aperta START
}
