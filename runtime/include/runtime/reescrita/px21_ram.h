// PX21 V81q: A MEMORIA DO JOGO EM CADA SISTEMA (era so Linux dentro de ps2_memory.cpp). Tres coisas, com a mesma funcao em todos:
//   alocar(n)      n bytes com a 1a pagina repetida logo depois do fim (o caminho rapido das macros le ate 15 bytes alem do fim)
//   proteger(...)  libera ou bloqueia a escrita de paginas (usado pela vigia, px21_paginas.h)
//   pagina()       tamanho da pagina do sistema
// Linux/Android: memfd + mmap. macOS: shm_open + mmap (paginas de 16 KB no chip Apple). Windows: CreateFileMapping + MapViewOfFileEx.
// Generico: nao conhece o jogo.
#pragma once
#include <cstddef>
#include <cstdint>
#include <cstdio>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "runtime/reescrita/px21_windows.h" // V81w
#else
#include <fcntl.h>
#include <sys/mman.h>
#include <unistd.h>
#if defined(__ANDROID__)
#include <sys/syscall.h> // memfd_create so existe na biblioteca a partir do Android 11; a chamada direta depende so do kernel
#endif
#endif

namespace px21ram {
#if defined(_WIN32)
inline size_t pagina() { static const size_t v = [] { SYSTEM_INFO s; GetSystemInfo(&s); return size_t(s.dwPageSize); }(); return v; }
inline size_t espelho() { static const size_t v = [] { SYSTEM_INFO s; GetSystemInfo(&s); return size_t(s.dwAllocationGranularity); }(); return v; } // 64 KB: o Windows so mapeia nesses passos
inline uint8_t *alocar(size_t n) {
    const size_t e = espelho(); if (n % e) return nullptr;
    const HANDLE h = CreateFileMappingW(INVALID_HANDLE_VALUE, nullptr, PAGE_READWRITE, DWORD(uint64_t(n) >> 32), DWORD(n), nullptr);
    if (!h) return nullptr;
    uint8_t *r = nullptr;
    for (int t = 0; t < 64 && !r; ++t) { // acha um lugar livre e mapeia nele; se outra thread pegar o lugar no meio, tenta de novo
        uint8_t *b = static_cast<uint8_t *>(VirtualAlloc(nullptr, n + e, MEM_RESERVE, PAGE_NOACCESS)); if (!b) break;
        VirtualFree(b, 0, MEM_RELEASE);
        if (!MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, 0, n, b)) continue;
        if (!MapViewOfFileEx(h, FILE_MAP_ALL_ACCESS, 0, 0, e, b + n)) { UnmapViewOfFile(b); continue; }
        r = b;
    }
    CloseHandle(h); // os mapeamentos seguram o bloco
    return r;
}
inline void liberar(uint8_t *b, size_t n) { if (b) { UnmapViewOfFile(b + n); UnmapViewOfFile(b); } }
inline bool proteger(uint8_t *p, size_t n, bool escrita) { DWORD v; return VirtualProtect(p, n, escrita ? PAGE_READWRITE : PAGE_READONLY, &v) != 0; }
#else
inline size_t pagina() { static const size_t v = size_t(sysconf(_SC_PAGESIZE)); return v; }
inline size_t espelho() { return pagina() > 16384u ? pagina() : 16384u; } // 16 KB: serve para sistemas de 4 KB e de 16 KB (Apple, Android novo)
inline int bloco() {
#if defined(__ANDROID__)
    return int(syscall(__NR_memfd_create, "px21_ram_ps2", 1u /* MFD_CLOEXEC */));
#elif defined(__linux__)
    return memfd_create("px21_ram_ps2", MFD_CLOEXEC);
#else
    char nome[40]; // o nome some na hora: so este programa enxerga o bloco
    for (int t = 0; t < 64; ++t) { std::snprintf(nome, sizeof nome, "/px21ram.%ld.%d", long(getpid()), t); const int fd = shm_open(nome, O_RDWR | O_CREAT | O_EXCL, 0600); if (fd >= 0) { shm_unlink(nome); return fd; } }
    return -1;
#endif
}
inline uint8_t *alocar(size_t n) {
    const size_t e = espelho(); const int fd = bloco(); if (n % e || fd < 0) { if (fd >= 0) close(fd); return nullptr; }
    void *b = MAP_FAILED; bool ok = ftruncate(fd, off_t(n)) == 0;
    if (ok) { b = mmap(nullptr, n + e, PROT_NONE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0); ok = b != MAP_FAILED; }
    if (ok) ok = mmap(b, n, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) != MAP_FAILED;
    if (ok) ok = mmap(static_cast<uint8_t *>(b) + n, e, PROT_READ | PROT_WRITE, MAP_SHARED | MAP_FIXED, fd, 0) != MAP_FAILED;
    close(fd);
    if (!ok && b != MAP_FAILED) munmap(b, n + e);
    return ok ? static_cast<uint8_t *>(b) : nullptr;
}
inline void liberar(uint8_t *b, size_t n) { if (b) munmap(b, n + espelho()); }
inline bool proteger(uint8_t *p, size_t n, bool escrita) { return mprotect(p, n, escrita ? PROT_READ | PROT_WRITE : PROT_READ) == 0; }
#endif
} // namespace px21ram
