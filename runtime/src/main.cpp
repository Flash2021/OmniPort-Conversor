#include "runtime/reescrita/px21_pastas.h" // PX21 V80wg
#include "runtime/reescrita/px21_reabrir.h" // PX21 V82a
#include "runtime/reescrita/px21_tempo_pc.h"
#include "runtime/reescrita/px21_paginas.h" // PX21 V80vw
#include "runtime/ee_scheduler.h" // PX21 V80vi
#include "runtime/reescrita/px21_config.h" // PX21 V80pr
#include "ps2_runtime.h"
#include "games_database.h"

#ifdef _DEBUG
#include "ps2_log.h"
#endif

#include <iostream>
#include <string>
#include <filesystem>
#include <exception>
#include <algorithm>
#include <cstdlib>

#if defined(__ANDROID__)
#include <android/log.h>
#include <unistd.h>
#include <thread>
#include <cstdio>
#include <cstring>
#endif

namespace
{
#if defined(__ANDROID__)
    int g_logcatPipeFds[2]{-1, -1};
    std::thread g_logcatThread;

    void stopLogcatRedirect()
    {
        std::fflush(stdout);
        close(STDOUT_FILENO);
        close(STDERR_FILENO);
        if (g_logcatPipeFds[1] >= 0)
        {
            close(g_logcatPipeFds[1]);
            g_logcatPipeFds[1] = -1;
        }
        if (g_logcatThread.joinable())
        {
            g_logcatThread.join();
        }
    }

    void redirectStdioToLogcat()
    {
        if (pipe(g_logcatPipeFds) != 0)
        {
            return;
        }

        setvbuf(stdout, nullptr, _IOLBF, 0);
        setvbuf(stderr, nullptr, _IONBF, 0);
        dup2(g_logcatPipeFds[1], STDOUT_FILENO);
        dup2(g_logcatPipeFds[1], STDERR_FILENO);

        g_logcatThread = std::thread([]()
                                     {
                                         FILE *reader = fdopen(g_logcatPipeFds[0], "r");
                                         if (!reader)
                                         {
                                             return;
                                         }
                                         char line[1024];
                                         while (fgets(line, sizeof(line), reader))
                                         {
                                             size_t len = std::strlen(line);
                                             if (len > 0 && line[len - 1] == '\n')
                                             {
                                                 line[len - 1] = '\0';
                                             }
                                             __android_log_write(ANDROID_LOG_INFO, "ps2x", line);
                                         }
                                         fclose(reader);
                                         g_logcatPipeFds[0] = -1;
                                     });
        if (std::atexit(stopLogcatRedirect) != 0)
        {
            close(STDOUT_FILENO);
            close(STDERR_FILENO);
            close(g_logcatPipeFds[1]);
            g_logcatPipeFds[1] = -1;
            if (g_logcatThread.joinable())
            {
                g_logcatThread.join();
            }
        }
    }
#endif

    void setupTerminateLogger() // to help on release build crashs
    {
        std::set_terminate([]()
                           {
                               std::cerr << "[terminate] unhandled exception" << std::endl;
                               const std::exception_ptr ep = std::current_exception();
                               if (ep)
                               {
                                   try
                                   {
                                       std::rethrow_exception(ep);
                                   }
                                   catch (const std::system_error &e)
                                   {
                                       std::cerr << "[terminate] std::system_error code=" << e.code().value()
                                                 << " category=" << e.code().category().name()
                                                 << " message=" << e.what() << std::endl;
                                   }
                                   catch (const std::exception &e)
                                   {
                                       std::cerr << "[terminate] std::exception: " << e.what() << std::endl;
                                   }
                                   catch (...)
                                   {
                                       std::cerr << "[terminate] non-std exception" << std::endl;
                                   }
                               }
                               std::abort(); });
    }

    std::string normalizeGameId(const std::string &folderName)
    {
        std::string result = folderName;

        size_t underscore = result.find('_');
        if (underscore != std::string::npos)
            result[underscore] = '-';

        size_t dot = result.find('.');
        if (dot != std::string::npos)
            result.erase(dot, 1);

        std::ranges::transform(result, result.begin(), [](unsigned char character)
                               { return static_cast<char>(std::toupper(character)); });

        return result;
    }

    std::filesystem::path getExecutablePath(int argc, char *argv[])
    {
        if (argc >= 2 && argv[1] && argv[1][0] != '\0')
        {
            std::cout << "Using argv boot path" << std::endl;
            return std::filesystem::path(argv[1]);
        }
        if (px21pastas::instalado()) return px21pastas::programa(); // PX21 V80wg
#if defined(PS2X_DEFAULT_BOOT_ELF)
        std::cout << "Using default boot file" << std::endl;
        const std::filesystem::path configuredPath = std::filesystem::path(PS2X_DEFAULT_BOOT_ELF);
#if defined(PLATFORM_VITA)
        return configuredPath;
#endif
        if (configuredPath.is_absolute())
        {
            return configuredPath;
        }
        return (std::filesystem::current_path() / configuredPath).lexically_normal();
#else
        throw std::runtime_error("Unable to determine executable path. Pass the guest ELF as argv[1] or define PS2X_DEFAULT_BOOT_ELF.");
#endif
    }
}

#include <atomic>
#include <cstdlib>
#include <new>
// PX21 V80yg: reservas pelo mimalloc (cada thread com a sua area, sem trava do malloc do sistema). A escolha e feita uma vez,
// antes da primeira reserva, e nunca muda (o que foi reservado por um so e solto pelo mesmo).
#if defined(PX21_MIMALLOC)
#include <mimalloc.h>
static inline void *px21ReservarV80yg(std::size_t n) {
    void *p = mi_malloc(n);
#if defined(__GNUC__) || defined(__clang__)
    if (p && n >= sizeof(void *) && n <= 1024u) { void *prox; std::memcpy(&prox, p, sizeof prox); __builtin_prefetch(prox, 1, 3); }
#endif
    return p;
}
static inline void px21SoltarV80yg(void *p) { mi_free(p); }
#else
static inline void *px21ReservarV80yg(std::size_t n) { return std::malloc(n); }
static inline void px21SoltarV80yg(void *p) { std::free(p); }
#endif
void *operator new(std::size_t n) {
    void *p = px21ReservarV80yg(n ? n : 1);
    if (!p) throw std::bad_alloc();
    return p;
}
void *operator new[](std::size_t n) { return operator new(n); }
void *operator new(std::size_t n, const std::nothrow_t &) noexcept { return px21ReservarV80yg(n ? n : 1); }
void *operator new[](std::size_t n, const std::nothrow_t &) noexcept { return px21ReservarV80yg(n ? n : 1); }
void operator delete(void *p) noexcept { px21SoltarV80yg(p); }
void operator delete[](void *p) noexcept { px21SoltarV80yg(p); }
void operator delete(void *p, std::size_t) noexcept { px21SoltarV80yg(p); }
void operator delete[](void *p, std::size_t) noexcept { px21SoltarV80yg(p); }
void operator delete(void *p, const std::nothrow_t &) noexcept { px21SoltarV80yg(p); }
void operator delete[](void *p, const std::nothrow_t &) noexcept { px21SoltarV80yg(p); }


int main(int argc, char *argv[])
{
#if defined(__ANDROID__)
    redirectStdioToLogcat();
#endif
    setupTerminateLogger();
    px21reabrir::guardar(argc, argv); // PX21 V82a: antes de as opcoes entrarem no ambiente
    px21pastas::preparar(argc > 0 ? argv[0] : nullptr); // PX21 V80wg: pasta do jogo instalado (antes de qualquer chave)
    // PX21 V80pr (etapa 9f): px21.ini (configuracao do jogador) antes de qualquer leitura de chave
    { std::error_code ecCfg; const auto exeCfg = std::filesystem::weakly_canonical(std::filesystem::path(argc > 0 ? argv[0] : "."), ecCfg).parent_path();
      px21config::carregar(exeCfg); }
    px21pastas::escolherTexturas(); // PX21 V80wh: textures/<pacote>

    try
    {
        std::filesystem::path pathObj = getExecutablePath(argc, argv);

        std::string filePathStr = pathObj.string();
        std::string elfName = pathObj.filename().string();
        std::string normalizedId = normalizeGameId(elfName);

        std::string windowTitle = "PS2-Recomp | ";
        const char *gameName = getGameName(normalizedId);

#if !defined(PLATFORM_VITA)
        if (gameName)
        {
            windowTitle += std::string(gameName) + " | " + elfName;
        }
        else
#endif
        {
            windowTitle += elfName;
        }

        if (px21pastas::instalado()) windowTitle = "Ben 10: Protector of Earth - OmniPort"; // PX21 V80wg, V81v: nome do projeto

        PS2Runtime runtime;
        if (!runtime.initialize(windowTitle.c_str()))
        {
            std::cerr << "Failed to initialize PS2 runtime" << std::endl;
            return 1;
        }

        if (!runtime.loadELF(filePathStr))
        {
            std::cerr << "Failed to load ELF file: " << filePathStr << std::endl;
            return 1;
        }

        runtime.run();

#ifdef _DEBUG
        ps2_log::print_saved_location();
#endif
        std::cout.flush();
        px21FibrasRelatorioV80vi(); // V80vi: retornos antecipados (tem de dar zero)
        std::cerr.flush();
        px21reabrir::executar(); // PX21 V82a: so com "reiniciar agora"
        std::_Exit(0);
    }
    catch (const std::exception &e)
    {
        std::cerr << "[main] fatal exception: " << e.what() << std::endl;
    }
    catch (...)
    {
        std::cerr << "[main] fatal exception: unknown" << std::endl;
    }

    std::cout.flush();
    std::cerr.flush();
    std::_Exit(1);
}
