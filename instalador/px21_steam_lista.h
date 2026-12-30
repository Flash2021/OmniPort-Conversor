// PX21 (27/12/2026): lista de atalhos da Steam (userdata/<conta>/config/shortcuts.vdf) sem depender de sistema: ler, acrescentar e tirar UM atalho.
// Regra: o que ja existe nunca e reescrito. Acrescentar = inserir os bytes novos antes do fim da lista; o resto do arquivo fica igual byte a byte.
// Arquivo que nao se entende por inteiro (cortado, tipo desconhecido, sobra no fim) = recusado, sem mexer.
#pragma once
#include <cstdint>
#include <string>
#include <vector>
namespace px21steam {
struct Atalho { size_t ini = 0, chaveFim = 0, fim = 0; std::string chave, nome, exe; uint32_t id = 0; bool temId = false; };
struct Lista { bool ok = false; std::string erro; std::vector<Atalho> itens; size_t fimLista = 0; }; // fimLista = onde entra o proximo
inline std::string minusculas(std::string s) { for (char &c : s) if (c >= 'A' && c <= 'Z') c = char(c + 32); return s; }
inline bool texto(const std::string &v, size_t &p, std::string &r) { const size_t z = v.find('\0', p); if (z == std::string::npos) return false; r.assign(v, p, z - p); p = z + 1; return true; }
// anda por um bloco ate o 0x08 dele; a != nullptr: guarda os campos do primeiro nivel
inline bool bloco(const std::string &v, size_t &p, Atalho *a, int nivel) {
    if (nivel > 16) return false;
    for (;;) {
        if (p >= v.size()) return false;
        const uint8_t t = uint8_t(v[p++]); if (t == 8) return true;
        std::string n, x; if (!texto(v, p, n)) return false; const std::string m = minusculas(n);
        if (t == 0) { if (!bloco(v, p, nullptr, nivel + 1)) return false; }
        else if (t == 1) { if (!texto(v, p, x)) return false; if (a && m == "appname") a->nome = x; if (a && m == "exe") a->exe = x; }
        else if (t == 2 || t == 3) { if (v.size() - p < 4) return false; if (a && t == 2 && m == "appid") { a->id = 0; for (int i = 3; i >= 0; --i) a->id = a->id << 8 | uint8_t(v[p + size_t(i)]); a->temId = true; } p += 4; }
        else if (t == 7) { if (v.size() - p < 8) return false; p += 8; }
        else return false;
    }
}
inline Lista ler(const std::string &v) {
    Lista L; auto falha = [&](const char *e) { L.erro = e; L.itens.clear(); return L; };
    size_t p = 0; std::string n; if (v.empty() || v[p++] != 0 || !texto(v, p, n) || minusculas(n) != "shortcuts") return falha("comeco desconhecido");
    for (;;) {
        if (p >= v.size()) return falha("cortado"); const uint8_t t = uint8_t(v[p]); if (t == 8) break; if (t != 0) return falha("item desconhecido");
        Atalho a; a.ini = p++; if (!texto(v, p, a.chave)) return falha("cortado"); a.chaveFim = p; if (!bloco(v, p, &a, 1)) return falha("atalho ilegivel"); a.fim = p; L.itens.push_back(a);
    }
    L.fimLista = p++; if (p >= v.size() || v[p] != 8 || p + 1 != v.size()) return falha("fim desconhecido");
    L.ok = true; return L;
}
inline std::string vazia() { return std::string("\0shortcuts\0\x08\x08", 13); }
inline uint32_t crc32(const std::string &s) { uint32_t c = ~0u; for (unsigned char b : s) { c ^= b; for (int k = 0; k < 8; ++k) c = c & 1 ? c >> 1 ^ 0xEDB88320u : c >> 1; } return ~c; }
// numero do atalho: o instalador escolhe (bit alto ligado, como a Steam faz) e as imagens usam o mesmo; nunca repete um que ja esta na lista
inline uint32_t numeroNovo(const Lista &L, const std::string &exe, const std::string &nome) {
    uint32_t id = crc32(exe + nome) | 0x80000000u; for (bool ha = true; ha;) { ha = false; for (const Atalho &a : L.itens) if (a.temId && a.id == id) { ha = true; id = (id + 1u) | 0x80000000u; break; } } return id;
}
struct Novo { std::string nome, exe, pasta, icone; uint32_t id = 0; }; // exe e pasta ja entre aspas, em UTF-8
inline std::string acrescentar(const std::string &v, const Novo &n) { // "" = nao deu
    const Lista L = ler(v); if (!L.ok || !n.id) return "";
    unsigned long long k = 0; for (const Atalho &a : L.itens) { unsigned long long x = 0; bool num = !a.chave.empty() && a.chave.size() < 10; for (char c : a.chave) { num = num && c >= '0' && c <= '9'; x = x * 10 + unsigned(c - '0'); } if (num && x + 1 > k) k = x + 1; }
    std::string b; auto s = [&](const char *c, const std::string &x) { b += '\x01'; b += c; b += '\0'; b += x; b += '\0'; };
    auto i = [&](const char *c, uint32_t x) { b += '\x02'; b += c; b += '\0'; for (int q = 0; q < 4; ++q) b += char(x >> (8 * q) & 255u); };
    for (const std::string *x : {&n.nome, &n.exe, &n.pasta, &n.icone}) if (x->find('\0') != std::string::npos) return "";
    b += '\0'; b += std::to_string(k); b += '\0';
    i("appid", n.id); s("AppName", n.nome); s("Exe", n.exe); s("StartDir", n.pasta); s("icon", n.icone); s("ShortcutPath", ""); s("LaunchOptions", "");
    i("IsHidden", 0); i("AllowDesktopConfig", 1); i("AllowOverlay", 1); i("OpenVR", 0); i("Devkit", 0); s("DevkitGameID", ""); i("DevkitOverrideAppID", 0); i("LastPlayTime", 0); s("FlatpakAppID", "");
    b += '\0'; b += "tags"; b += '\0'; b += "\x08\x08";
    std::string r = v; r.insert(L.fimLista, b); return ler(r).ok ? r : "";
}
inline std::string tirar(const std::string &v, uint32_t id, const std::string &exe) { // tira so o atalho com este numero E este programa; os de depois descem um numero
    const Lista L = ler(v); if (!L.ok) return ""; size_t q = L.itens.size(); for (size_t i = 0; i < L.itens.size(); ++i) if (L.itens[i].temId && L.itens[i].id == id && L.itens[i].exe == exe) { q = i; break; }
    if (q == L.itens.size()) return ""; std::string r = v.substr(0, L.itens[q].ini);
    for (size_t i = q + 1; i < L.itens.size(); ++i) { const Atalho &a = L.itens[i]; const bool seguido = a.chave == std::to_string(i); r += '\0'; r += seguido ? std::to_string(i - 1) : a.chave; r += '\0'; r.append(v, a.chaveFim, a.fim - a.chaveFim); }
    r.append(v, L.fimLista, std::string::npos); return ler(r).ok ? r : "";
}
// loginusers.vdf (texto): todas as contas que ja entraram neste PC
struct Conta { uint32_t id = 0; std::string login; bool recente = false; unsigned long long hora = 0; };
inline unsigned long long numero(const std::string &s) { if (s.empty() || s.size() > 19 || s.find_first_not_of("0123456789") != std::string::npos) return 0; return std::stoull(s); }
inline std::vector<Conta> contas(const std::string &t) {
    std::vector<Conta> r; std::string ant; int nivel = 0; bool temChave = false, dentro = false;
    for (size_t i = 0; i < t.size(); ++i) {
        const char c = t[i];
        if (c == '{') { ++nivel; if (nivel == 2) { const unsigned long long k = numero(ant); dentro = k != 0; if (dentro) { r.emplace_back(); r.back().id = uint32_t(k); } } temChave = false; }
        else if (c == '}') { --nivel; if (nivel < 2) dentro = false; temChave = false; }
        else if (c == '"') {
            std::string s; for (++i; i < t.size() && t[i] != '"'; ++i) { if (t[i] == '\\' && i + 1 < t.size()) ++i; s += t[i]; }
            if (nivel == 2 && temChave) { if (dentro) { const std::string k = minusculas(ant); Conta &x = r.back(); if (k == "mostrecent") x.recente = s == "1"; else if (k == "accountname") x.login = s; else if (k == "timestamp") x.hora = numero(s); } temChave = false; }
            else { ant = s; temChave = true; }
        }
    }
    return r;
}
} // namespace px21steam
