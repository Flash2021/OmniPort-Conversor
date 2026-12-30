#pragma once
// Identidade do jogo, preenchida pelo converter.py a partir do disco. Pode corrigir a mao: ele nao escreve por cima.
namespace px21jogo {
inline constexpr const char *kNome = "Ben 10: Protector of Earth"; // janela e mensagens
inline constexpr const char *kPrograma = "slus_216.61"; // executavel dentro do disco (minusculas)
inline constexpr const char *kPastaAntiga = "ben10-px21"; // pasta de configuracao no sistema
inline constexpr char kMarcaSave[9] = "B10SAVE"; // ate 8 letras no comeco de cada save
inline constexpr const char *kSavePs2 = "BASLUS-21661"; // pasta do save no cartao do PS2
inline bool (*enterValeStart)() = [] { return false; }; // em que telas o Enter tambem aperta START
}
