// PX21 V81w: <windows.h> para as pecas do PC. Sem a parte de janelas e desenho (NOUSER, NOGDI), que tem funcoes com o mesmo nome das da raylib
// (Rectangle, CloseWindow, ShowCursor, DrawText, LoadImage). Quem precisa dela inteira (Direct3D) define PX21_WINDOWS_INTEIRO antes de tudo.
#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef PX21_WINDOWS_INTEIRO
#ifndef NOUSER
#define NOUSER
#endif
#ifndef NOGDI
#define NOGDI
#endif
#endif
#include <windows.h>
#undef EXCEPTION_BREAKPOINT // nome de uma excecao do MIPS em ps2_runtime.h
#endif
