#pragma once
// PX21 V80uh: codigo nativo que chama uma funcao do jogo no meio do proprio trabalho precisa que ela va ate o fim. Enquanto um SemPausa existe,
// o agendador do EE nao pausa a thread do jogo; a pausa acontece no ponto seguro seguinte. So a thread do jogo usa.
namespace px21pausa {
inline int &segurada() { static int n = 0; return n; }
struct SemPausa { SemPausa() { ++segurada(); } ~SemPausa() { --segurada(); } SemPausa(const SemPausa &) = delete; SemPausa &operator=(const SemPausa &) = delete; };
} // namespace px21pausa
