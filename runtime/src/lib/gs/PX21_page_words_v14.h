#pragma once // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
#include <array> // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
#include <bitset> // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
#include <cstdint> // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
#include <utility> // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
template<size_t... N> void px21StorePageWordsImplV14(const std::bitset<512> &pages,uint32_t *words,std::index_sequence<N...>){ // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
    const auto put=[&](size_t n){const uint64_t value=((pages>>(n*64u))&std::bitset<512>{UINT64_MAX}).to_ullong();words[n*2u]=uint32_t(value);words[n*2u+1u]=uint32_t(value>>32u);}; // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
    (put(N),...); // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
} // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
template<size_t... N> std::bitset<512> px21LoadPageWordsImplV14(const uint32_t *words,std::index_sequence<N...>){ // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
    std::bitset<512> pages;((pages|=std::bitset<512>{uint64_t(words[N*2u])|(uint64_t(words[N*2u+1u])<<32u)}<<(N*64u)),...);return pages; // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
} // Preserva todos os bits de pagina sem assumir layout, alinhamento ou endian de bitset.
