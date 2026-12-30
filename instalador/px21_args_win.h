// V81w: no Windows os argumentos chegam na lingua do sistema e perdem acentos: le de novo em UTF-16 e entrega em UTF-8. Fora do Windows nao faz nada.
#pragma once
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <shellapi.h>
#include <string>
#include <vector>
inline void px21Argumentos(int &n, char **&v) { static std::vector<std::string> s; static std::vector<char *> p; int k = 0; wchar_t **w = CommandLineToArgvW(GetCommandLineW(), &k); if (!w) return;
    for (int i = 0; i < k; ++i) { std::string x(size_t(WideCharToMultiByte(CP_UTF8, 0, w[i], -1, nullptr, 0, nullptr, nullptr)), 0); WideCharToMultiByte(CP_UTF8, 0, w[i], -1, x.data(), int(x.size()), nullptr, nullptr); s.push_back(x); } LocalFree(w); for (auto &x : s) p.push_back(x.data()); p.push_back(nullptr); n = k; v = p.data(); }
#else
inline void px21Argumentos(int &, char **&) {}
#endif
