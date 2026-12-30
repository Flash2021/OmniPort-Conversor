// PX21 V82a (pedido do usuario 29/12/2026): REABRIR O JOGO pela pergunta "reiniciar agora" (troca de renderizador).
// As opcoes do settings.ini viram variaveis de ambiente do processo e a variavel ganha do arquivo: por isso o ambiente ORIGINAL e guardado na
// primeira linha do main() e devolvido ao programa novo; sem isso ele voltaria com o renderizador antigo.
// Linux: troca o programa no mesmo processo (a Steam continua contando o jogo). Mac e Windows: abre outro e este termina.
// Android e iPhone: o sistema nao deixa; disponivel() = false e a pergunta nao aparece (vale na proxima abertura).
#pragma once
#include <atomic>
#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>
#if defined(_WIN32)
#include "runtime/reescrita/px21_windows.h"
extern "C" __declspec(dllimport) BOOL WINAPI AllowSetForegroundWindow(DWORD); // o nosso cabecalho do Windows vem sem a parte das janelas
#else
#include <csignal>
#include <fcntl.h>
#include <unistd.h>
#if defined(__APPLE__)
#include <TargetConditionals.h>
#include <crt_externs.h>
#include <mach-o/dyld.h>
#include <spawn.h>
#endif
#endif

namespace px21reabrir {
inline std::atomic<bool> &pedido() { static std::atomic<bool> p{false}; return p; }
constexpr bool disponivel() {
#if defined(_WIN32) || (defined(__linux__) && !defined(__ANDROID__))
    return true;
#elif defined(__APPLE__)
    return !TARGET_OS_IPHONE;
#else
    return false;
#endif
}
struct Partida {
#if defined(_WIN32)
    std::wstring comando, ambiente, pasta;
#else
    std::vector<std::string> argumentos, ambiente;
#endif
    std::filesystem::path programa;
};
inline Partida &partida() { static Partida p; return p; }

inline void guardar(int argc, char **argv) { // primeira coisa do main()
    Partida &p = partida(); std::error_code ec;
#if defined(_WIN32)
    (void)argc; (void)argv; (void)ec;
    std::vector<wchar_t> b(32768); if (const DWORD n = GetModuleFileNameW(nullptr, b.data(), DWORD(b.size())); n && n < b.size()) p.programa = std::wstring(b.data(), n);
    if (const DWORD n = GetCurrentDirectoryW(DWORD(b.size()), b.data()); n && n < b.size()) p.pasta.assign(b.data(), n);
    p.comando = GetCommandLineW();
    if (wchar_t *e = GetEnvironmentStringsW()) { const wchar_t *f = e; while (*f) f += wcslen(f) + 1; p.ambiente.assign(e, size_t(f - e) + 1); FreeEnvironmentStringsW(e); } // termina com linha vazia
#else
    for (int i = 0; i < argc; ++i) p.argumentos.emplace_back(argv[i]);
#if defined(__APPLE__)
    char **amb = *_NSGetEnviron(); char c[4096]; uint32_t n = sizeof c; if (_NSGetExecutablePath(c, &n) == 0) p.programa = std::filesystem::weakly_canonical(c, ec);
#else
    char **amb = environ; p.programa = std::filesystem::read_symlink("/proc/self/exe", ec);
#endif
    for (char **e = amb; e && *e; ++e) p.ambiente.emplace_back(*e);
#endif
}

// ultima coisa do main(), com o jogo ja encerrado e os saves gravados. So volta se nao deu para abrir.
inline void executar() {
    if (!disponivel() || !pedido().load()) return;
    Partida &p = partida(); if (p.programa.empty()) { std::fprintf(stderr, "[PX21-REABRIR-V82a] sem o caminho do programa\n"); return; }
#if defined(_WIN32)
    STARTUPINFOW si{}; si.cb = sizeof si; PROCESS_INFORMATION pi{};
    if (CreateProcessW(p.programa.c_str(), p.comando.data(), nullptr, nullptr, FALSE, CREATE_UNICODE_ENVIRONMENT, p.ambiente.empty() ? nullptr : p.ambiente.data(), p.pasta.empty() ? nullptr : p.pasta.c_str(), &si, &pi)) {
        AllowSetForegroundWindow(pi.dwProcessId); CloseHandle(pi.hThread); CloseHandle(pi.hProcess); return; }
    std::fprintf(stderr, "[PX21-REABRIR-V82a] nao abriu (erro %lu)\n", (unsigned long)GetLastError());
#elif !defined(__ANDROID__)
    std::vector<char *> a, e; for (auto &x : p.argumentos) a.push_back(x.data()); a.push_back(nullptr); for (auto &x : p.ambiente) e.push_back(x.data()); e.push_back(nullptr);
#if defined(__APPLE__)
#if !TARGET_OS_IPHONE
    pid_t filho = 0; if (const int r = posix_spawn(&filho, p.programa.c_str(), nullptr, nullptr, a.data(), e.data())) std::fprintf(stderr, "[PX21-REABRIR-V82a] nao abriu (erro %d)\n", r);
#endif
#else
    const long lim = sysconf(_SC_OPEN_MAX); // nenhum arquivo ou placa aberta passa para o programa novo
    for (int f = 3; f < (lim > 0 && lim < 65536 ? int(lim) : 65536); ++f) if (const int v = fcntl(f, F_GETFD); v >= 0) fcntl(f, F_SETFD, v | FD_CLOEXEC);
    sigset_t nada; sigemptyset(&nada); sigprocmask(SIG_SETMASK, &nada, nullptr);
    execve(p.programa.c_str(), a.data(), e.data()); std::perror("[PX21-REABRIR-V82a] nao abriu");
#endif
#endif
}
} // namespace px21reabrir
