#pragma once // Conserva a API V15 para evitar recompilar cabecalhos globais.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <array> // Filas de tamanho fixo, sem alocacao durante o callback.
#include <algorithm> // Limita volumes e quantidades sem alterar a taxa de amostragem.
#include <atomic> // Publica dados PCM entre a thread IOP e a thread de audio.
#include <cstdint> // Mantem os tipos de amostra e de contadores.
#include <cstring> // Copia trechos contiguos da fila.
#include <mutex> // Serializa somente produtores; o callback nunca adquire esta trava.
#include <cstdio> // Mantem os relatorios fora da thread de audio.
#include <cstdlib> // PX21 V51: chave PX21_AUDIO_STRETCH_V51.
#include <cstring> // PX21 V51: comparacao da chave.
#include "PX21_audio_stretch_v51.h" // PX21 V51: controle de taxa da fila da SPU2.
#if defined(__x86_64__) || defined(_M_X64) // SSE2 pertence a base x64, sem requisitos AVX.
#include "px21_simd.h" // PX21 V80qq: SSE no x64, NEON (sse2neon) no ARM64
#endif // Conserva o decodificador escalar nas demais arquiteturas.
namespace px21PcmV15 { // Mantem os nomes usados pelo servico de audio instalado.
struct Counters {uint64_t blocks=0,inputFrames=0,renderedFrames=0,droppedFrames=0,underflowFrames=0,nonzeroSamples=0;uint32_t peak=0;uint64_t starvedCallbacks=0,bufferedFrames=0;}; // Inclui a fila real e callbacks sem dados, sem contar canais inativos como falhas.
class Mixer { // Mistura PCM nativo com fila de um produtor e um consumidor por canal.
    static constexpr size_t capacity=65536; // V51: 1,36 s de folga para rajadas; a latencia agora e controlada pelo Stretcher (canal 2).
    struct Channel { // O produtor controla head; apenas o callback avanca tail.
        std::array<int16_t,capacity*2> samples{}; // Amostras intercaladas permanecem imutaveis ate serem consumidas.
        alignas(64) std::atomic<uint64_t> head{0}; // Release publica amostras inteiramente escritas.
        alignas(64) std::atomic<uint64_t> tail{0}; // Release libera espaco somente depois da leitura.
        std::atomic<uint64_t> discardUntil{0}; // Stop solicita descarte sem reutilizar memoria ainda lida pelo callback.
        std::atomic<bool> active{false}; // Distingue canal sem reproducao de falta real de PCM.
        std::mutex producer; // Feed, stop e contadores de entrada compartilham somente esta trava.
        std::array<uint8_t,1024> pending{}; // Conserva transferencias ADMA divididas em partes arbitrarias.
        size_t pendingBytes=0; // O produtor possui este estado parcial.
        Counters input{}; // Estatisticas de entrada possuem a mesma protecao do produtor.
        std::atomic<uint64_t> rendered{0},underflow{0},starved{0}; // O callback registra resultados sem chamar funcoes de sistema.
    }; // Encerra o estado independente de cada core SPU2.
    std::array<Channel,3> channels{}; // Cores 0/1: PCM ADMA (CGs). Canal 2 (PX21 V49): vozes da SPU2 nativa.
    px21StretchV51::Stretcher stretcher; // V51: so a thread de audio usa (render); report le os contadores publicados.
    static bool stretchEnabledV51(){return true;} // PX21_AUDIO_STRETCH_V51=0: leitura direta da V49.
    static int16_t sample(const uint8_t*p){return int16_t(uint16_t(p[0])|(uint16_t(p[1])<<8));} // Interpreta PCM little-endian, sem depender de alinhamento.
    static void decode(const uint8_t*data,int16_t*out){ // Conserva exatamente o arranjo planar de 256 amostras.
#if defined(__x86_64__) || defined(_M_X64) // Usa a mesma base SSE2 da V15.
        for(unsigned i=0;i<256;i+=8){ // Intercala oito pares por iteracao.
            const auto l=_mm_loadu_si128(reinterpret_cast<const __m128i*>(data+i*2)); // Le o canal esquerdo.
            const auto r=_mm_loadu_si128(reinterpret_cast<const __m128i*>(data+512+i*2)); // Le o canal direito.
            _mm_storeu_si128(reinterpret_cast<__m128i*>(out+i*2),_mm_unpacklo_epi16(l,r)); // Publica os quatro primeiros pares no bloco temporario.
            _mm_storeu_si128(reinterpret_cast<__m128i*>(out+i*2+8),_mm_unpackhi_epi16(l,r)); // Completa os quatro pares seguintes.
        } // Nenhuma amostra e reamostrada ou repetida.
#else // Mantem compatibilidade fora de x64.
        for(unsigned i=0;i<256;++i){out[i*2]=sample(data+i*2);out[i*2+1]=sample(data+512+i*2);} // Conserva resultados do SSE2.
#endif // Encerra o desempacotamento.
    } // O decodificador nunca e executado pela thread de audio.
    static void block(Channel &c,const uint8_t*data){ // O produtor possui a trava desta funcao.
        std::array<int16_t,512> pcm{};decode(data,pcm.data()); // Prepara o bloco antes de publica-lo.
        ++c.input.blocks;c.input.inputFrames+=256; // Conserva os totais de entrada.
        const uint64_t head=c.head.load(std::memory_order_relaxed); // Apenas o produtor modifica head.
        const uint64_t tail=c.tail.load(std::memory_order_acquire); // Nao sobrescreve memoria que o callback ainda esta lendo.
        const size_t accepted=std::min<size_t>(256,capacity-size_t(head-tail)); // Mantem a politica original de descarte quando a fila enche.
        const size_t at=size_t(head&(capacity-1));const size_t first=std::min(accepted,capacity-at); // Divide somente o cruzamento do fim da fila.
        std::memcpy(c.samples.data()+at*2,pcm.data(),first*4); // Copia a primeira parte contigua.
        if(first<accepted)std::memcpy(c.samples.data(),pcm.data()+first*2,(accepted-first)*4); // Preserva a ordem no wraparound.
        c.head.store(head+accepted,std::memory_order_release);c.active.store(true,std::memory_order_release); // Libera apenas amostras completas.
        c.input.droppedFrames+=256-accepted; // Registra falta de espaco, sem esconder perdas.
        for(auto x:pcm){if(x)++c.input.nonzeroSamples;const auto magnitude=uint32_t(x<0?-int32_t(x):int32_t(x));c.input.peak=std::max(c.input.peak,magnitude);} // Mantem as estatisticas de conteudo fora do callback.
    } // Encerra a publicacao de um bloco.
public: // A API permanece compativel com ps2_audio.cpp.
    // PX21 V49: quadros estereo ja intercalados (vozes da SPU2), sem decodificacao planar.
    void feedFrames(unsigned channel,const int16_t*frames,size_t count){
        if(channel>=channels.size() || (!frames && count))return;
        auto &c=channels[channel];std::lock_guard<std::mutex> lock(c.producer);
        const uint64_t head=c.head.load(std::memory_order_relaxed);
        const uint64_t tail=c.tail.load(std::memory_order_acquire);
        const size_t accepted=std::min<size_t>(count,capacity-size_t(head-tail));
        const size_t at=size_t(head&(capacity-1));const size_t first=std::min(accepted,capacity-at);
        std::memcpy(c.samples.data()+at*2,frames,first*4);
        if(first<accepted)std::memcpy(c.samples.data(),frames+first*2,(accepted-first)*4);
        c.head.store(head+accepted,std::memory_order_release);c.active.store(true,std::memory_order_release);
        ++c.input.blocks;c.input.inputFrames+=count;c.input.droppedFrames+=count-accepted;
        for(size_t i=0;i<count*2;++i){const auto x=frames[i];if(x)++c.input.nonzeroSamples;const auto magnitude=uint32_t(x<0?-int32_t(x):int32_t(x));c.input.peak=std::max(c.input.peak,magnitude);}
    }
    void feed(unsigned core,const void*pointer,size_t bytes){ // Pode receber transferencias parciais da IOP.
        if(core>=channels.size() || (!pointer && bytes))return; // Conserva a validacao das entradas.
        auto &c=channels[core];std::lock_guard<std::mutex> lock(c.producer);const auto*data=static_cast<const uint8_t*>(pointer); // Outros canais e o callback continuam independentes.
        while(bytes){ // Completa todos os blocos recebidos.
            if(!c.pendingBytes && bytes>=1024){block(c,data);data+=1024;bytes-=1024;continue;} // Evita copiar blocos completos para pending.
            const size_t n=std::min(bytes,c.pending.size()-c.pendingBytes);std::memcpy(c.pending.data()+c.pendingBytes,data,n);c.pendingBytes+=n;data+=n;bytes-=n; // Conserva fragmentos na ordem recebida.
            if(c.pendingBytes==c.pending.size()){block(c,c.pending.data());c.pendingBytes=0;} // Publica somente um bloco ADMA completo.
        } // Nao segura nenhuma trava usada pelo dispositivo de audio.
    } // Encerra a entrada PCM.
    void stop(unsigned core){ // Solicita parada sem esperar pelo callback.
        if(core>=channels.size())return; // Conserva o limite de cores.
        auto &c=channels[core];std::lock_guard<std::mutex> lock(c.producer); // Serializa stop com a producao do mesmo canal.
        c.discardUntil.store(c.head.load(std::memory_order_relaxed),std::memory_order_release);c.active.store(false,std::memory_order_release);c.pendingBytes=0; // O consumidor libera os slots, evitando uma corrida de escrita/leitura.
    } // Um callback ja iniciado pode completar seu bloco; o proximo observa a parada.
    void render(int16_t*out,size_t frames){ // Chamado exclusivamente pela thread do dispositivo, sem locks ou alocacoes.
        if(!out && frames)return; // Conserva a validacao do destino.
        struct Cursor {uint64_t tail=0,head=0,consumed=0;bool active=false;}; // Um snapshot por callback evita leituras atomicas por amostra.
        std::array<Cursor,3> cursors{}; // Mantem o estado de leitura fora das filas compartilhadas.
        for(unsigned n=0;n<channels.size();++n){auto &c=channels[n];auto &p=cursors[n];p.tail=c.tail.load(std::memory_order_relaxed);p.head=c.head.load(std::memory_order_acquire);p.tail=std::max(p.tail,std::min(p.head,c.discardUntil.load(std::memory_order_acquire)));p.active=c.active.load(std::memory_order_acquire);} // Acquires tornam visiveis todos os blocos publicados.
        // PX21 V51: o canal 2 (SPU2) passa pelo Stretcher em pedacos de ate 512 quadros;
        // os canais 0/1 (fila V15) continuam lidos um quadro por quadro.
        const bool stretch=stretchEnabledV51();
        const unsigned direct=stretch?2u:unsigned(channels.size());
        std::array<int16_t,1024> voice{};
        for(size_t done=0;done<frames;){
            const size_t chunk=std::min<size_t>(frames-done,512);
            if(stretch){auto &p=cursors[2];const uint64_t before=p.tail;p.tail=std::max(before,stretcher.render(voice.data(),chunk,channels[2].samples.data(),capacity-1,p.tail,p.head));p.consumed+=p.tail-before;}
            for(size_t i=0;i<chunk;++i){int32_t left=0,right=0; // Conserva a soma em 32 bits antes da saturacao final.
                for(unsigned n=0;n<direct;++n){auto &p=cursors[n];if(p.tail<p.head){const size_t at=size_t(p.tail&(capacity-1))*2;left+=channels[n].samples[at];right+=channels[n].samples[at+1];++p.tail;++p.consumed;}} // A leitura nunca espera pelo produtor.
                if(stretch){left+=voice[i*2];right+=voice[i*2+1];}
                out[(done+i)*2]=int16_t(std::clamp(left,-32768,32767));out[(done+i)*2+1]=int16_t(std::clamp(right,-32768,32767)); // Conserva volumes e clipping da V15.
            } // Falta real de entrada produz silencio, sem repetir audio antigo nem mudar seu tom.
            done+=chunk;
        }
        if(stretch)stretcher.publish();
        for(unsigned n=0;n<channels.size();++n){auto &c=channels[n];const auto &p=cursors[n];c.tail.store(p.tail,std::memory_order_release);c.rendered.fetch_add(p.consumed,std::memory_order_relaxed);if(p.active && p.consumed<frames && !(stretch && n==2u)){c.underflow.fetch_add(frames-p.consumed,std::memory_order_relaxed);c.starved.fetch_add(1,std::memory_order_relaxed);}} // Libera espaco apos a leitura e registra falta real de dados (canal 2 com V51: ver silent no relatorio do Stretcher).
    } // Encerra o callback com tempo limitado pelo tamanho solicitado.
    Counters counters(unsigned core){ // O relatorio pode esperar pelo produtor, nunca bloqueia a thread de audio.
        if(core>=channels.size())return {}; // Conserva a consulta fora do intervalo.
        auto &c=channels[core];std::lock_guard<std::mutex> lock(c.producer);Counters out=c.input; // Copia somente dados protegidos do produtor.
        out.renderedFrames=c.rendered.load(std::memory_order_relaxed);out.underflowFrames=c.underflow.load(std::memory_order_relaxed);out.starvedCallbacks=c.starved.load(std::memory_order_relaxed); // Consulta estatisticas atomicas do consumidor.
        const auto tail=c.tail.load(std::memory_order_acquire);const auto head=c.head.load(std::memory_order_acquire);out.bufferedFrames=head-tail;return out; // Exibe a ocupacao real da fila.
    } // Encerra a consulta dos contadores.
    void report(){
    return; // V80pe: relatorios periodicos so com PX21_RELATORIOS=1 // Mantem logs de audio fora do callback.
        
    } // Encerra o relatorio nativo.
}; // Conserva os limites da fila e a API instalada.
} // Encerra o namespace compativel com V15.
