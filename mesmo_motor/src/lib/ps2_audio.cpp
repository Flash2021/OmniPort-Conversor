#include "runtime/reescrita/px21_chaves.h" // V81v
#include <cstdio>
#include <memory>
#include <mutex>
#include <utility>
#include <bit>
#include "runtime/diagnostics/AudioTrace.h" // Diagnostico B10OR; nao altera estado do jogo.
#include "runtime/ps2_audio.h"
#include "runtime/ps2_memory.h"
#include "ps2_host_backend.h"
#include "PX21_native_pcm_v15.h" // Reproduz PCM16 estereo diretamente pelo dispositivo nativo.
#include <atomic> // Mantem seguro o acesso do callback de audio ao backend ativo.
#include <cstring>
#include <cstdlib>
#include <vector>
#include "runtime/som/px21_som_alasd.h" // PX21 V80tj (etapa 11): driver de som nativo mistura na thread de audio

namespace
{
    std::vector<uint8_t> buildWavFromPcm(const int16_t *pcm, size_t sampleCount, uint32_t sampleRate)
    {
        const uint32_t dataSize = static_cast<uint32_t>(sampleCount * 2);
        const uint32_t fileSize = 36 + dataSize;
        std::vector<uint8_t> wav(8 + fileSize);

        uint8_t *p = wav.data();
        p[0] = 'R';
        p[1] = 'I';
        p[2] = 'F';
        p[3] = 'F';
        p[4] = static_cast<uint8_t>(fileSize);
        p[5] = static_cast<uint8_t>(fileSize >> 8);
        p[6] = static_cast<uint8_t>(fileSize >> 16);
        p[7] = static_cast<uint8_t>(fileSize >> 24);
        p[8] = 'W';
        p[9] = 'A';
        p[10] = 'V';
        p[11] = 'E';
        p[12] = 'f';
        p[13] = 'm';
        p[14] = 't';
        p[15] = ' ';
        p[16] = 16;
        p[17] = 0;
        p[18] = 0;
        p[19] = 0;
        p[20] = 1;
        p[21] = 0;
        p[22] = 1;
        p[23] = 0;
        p[24] = static_cast<uint8_t>(sampleRate);
        p[25] = static_cast<uint8_t>(sampleRate >> 8);
        p[26] = static_cast<uint8_t>(sampleRate >> 16);
        p[27] = static_cast<uint8_t>(sampleRate >> 24);
        const uint32_t byteRate = sampleRate * 2;
        p[28] = static_cast<uint8_t>(byteRate);
        p[29] = static_cast<uint8_t>(byteRate >> 8);
        p[30] = static_cast<uint8_t>(byteRate >> 16);
        p[31] = static_cast<uint8_t>(byteRate >> 24);
        p[32] = 2;
        p[33] = 0;
        p[34] = 16;
        p[35] = 0;
        p[36] = 'd';
        p[37] = 'a';
        p[38] = 't';
        p[39] = 'a';
        p[40] = static_cast<uint8_t>(dataSize);
        p[41] = static_cast<uint8_t>(dataSize >> 8);
        p[42] = static_cast<uint8_t>(dataSize >> 16);
        p[43] = static_cast<uint8_t>(dataSize >> 24);
        std::memcpy(p + 44, pcm, dataSize);
        return wav;
    }
}

namespace
{
    // PX21 V49: com a SPU2 nativa ativa, o renderizador antigo (banco VAG
    // decodificado no EE + Sound do raylib escolhido por palpite sobre bytes de
    // RPC) fica fora do caminho, para nao tocar sons inventados nem em dobro.
    // PX21_SPU2_V49=0 volta ao comportamento anterior no mesmo executavel.
    bool nativeSpu2V49()
    {
        return true;
    }
}

// PX21 V80tj (etapa 11): gravacao da saida final de audio para a conferencia automatica (PX21_SOM_GRAVAR=arquivo.raw,
// PCM 16 bits estereo 48 kHz). Desligado por padrao.
static void px21GravarSomV80tj(const int16_t *pcm,size_t quadros)
{
    static FILE *arquivo=[]()->FILE*{return nullptr;}();
    if(arquivo){std::fwrite(pcm,4,quadros,arquivo);static unsigned n=0;if(!(++n%64))std::fflush(arquivo);}
}

namespace ps2_vag
{
    bool decode(const uint8_t *data, uint32_t sizeBytes,
                std::vector<int16_t> &outPcm, uint32_t &outSampleRate);
}

struct PS2AudioBackend::Impl
{
    struct TrackedSound
    {
        Sound snd;
        uint32_t sampleKey;
    };
    std::vector<TrackedSound> activeSounds;
    px21PcmV15::Mixer pcm; // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    AudioStream pcmStream{}; // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    bool pcmReady = false; // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    uint64_t voiceTransfers = 0; // PX21 V49: lotes entregues pela SPU2 nativa.
    uint64_t pcmTransfers = 0; // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    static inline std::atomic<Impl*> pcmOwner{nullptr}; // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    static void renderPcm(void *buffer,unsigned frames) // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
    { // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
        if(auto *owner=pcmOwner.load(std::memory_order_acquire))owner->pcm.render(static_cast<int16_t*>(buffer),frames); // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
        else std::memset(buffer,0,size_t(frames)*4u); // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
        // PX21 V80tj (etapa 11): o som nativo mistura aqui, na thread de audio, com o tique de 10 ms do driver entre blocos.
        if(auto *som=px21som::alasd())som->misturarSomando(static_cast<int16_t*>(buffer),frames);
        px21GravarSomV80tj(static_cast<const int16_t*>(buffer),frames);
        if(b10or::diagnostics::enabled()) {
            bool nonzero=false;auto*pcm=static_cast<const int16_t*>(buffer);
            for(size_t i=0;i<size_t(frames)*2;++i)nonzero|=pcm[i]!=0;
            b10or::diagnostics::audio::callback(frames,nonzero);
        } // Somente contadores atomicos, sem IO/locks/alocacao.
    } // Usa um stream continuo 48 kHz e duas filas PCM limitadas; o callback nao executa MIPS.
};

PS2AudioBackend::PS2AudioBackend() : m_impl(std::make_unique<Impl>())
{
}

PS2AudioBackend::~PS2AudioBackend()
{
    if (m_impl) // Encerra o callback antes que sua memoria seja liberada.
    { // Mantem a politica de CPU, preserva estado e documenta esta integracao V15.
        setAudioReady(false); // Desconecta o stream enquanto o dispositivo ainda existe.
        stopAll();
    } // Conserva o encerramento dos samples VAG anteriores.
}

void PS2AudioBackend::setAudioReady(bool ready) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
{ // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::Device,ready);
    if(!ready && m_impl->pcmReady) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    { // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        m_impl->pcm.report(); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        Impl::pcmOwner.store(nullptr,std::memory_order_release); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        StopAudioStream(m_impl->pcmStream); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        UnloadAudioStream(m_impl->pcmStream); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        m_impl->pcmStream={};m_impl->pcmReady=false; // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        m_impl->pcm.stop(0);m_impl->pcm.stop(1); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    } // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    m_audioReady=ready; // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    if(ready && !m_impl->pcmReady) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    { // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        m_impl->pcmStream=LoadAudioStream(48000,16,2); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        if(m_impl->pcmStream.buffer) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        { // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
            Impl *empty=nullptr; // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
            if(Impl::pcmOwner.compare_exchange_strong(empty,m_impl.get(),std::memory_order_acq_rel)) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
            { // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
                SetAudioStreamCallback(m_impl->pcmStream,&Impl::renderPcm); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
                PlayAudioStream(m_impl->pcmStream);m_impl->pcmReady=true; // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.

            } // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
            else {UnloadAudioStream(m_impl->pcmStream);m_impl->pcmStream={};} // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
        } // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    } // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
} // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
void PS2AudioBackend::onPcmTransfer(unsigned core,const void *data,size_t bytes) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
{ // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::PcmInput,core,bytes,m_audioReady,m_impl->pcmReady);
    if(!m_audioReady || !m_impl->pcmReady)return; // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.

    b10or::diagnostics::audio::probePcm(core,data,bytes);
    m_impl->pcm.feed(core,data,bytes); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
    const bool px21ReportAudio=b10or::diagnostics::enabled();
    if(++m_impl->pcmTransfers<=4 || !(m_impl->pcmTransfers%512) || px21ReportAudio)m_impl->pcm.report(); // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
} // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
void PS2AudioBackend::onVoiceFrames(const int16_t *frames,size_t count)
{
    // PX21 V49: vozes da SPU2 nativa no terceiro canal do mesmo stream de 48 kHz.
    if(!m_audioReady || !m_impl->pcmReady)return;
    m_impl->pcm.feedFrames(2,frames,count);
    if(!(++m_impl->voiceTransfers%2048))m_impl->pcm.report();
}
void PS2AudioBackend::stopPcm(unsigned core) // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.
{ b10or::diagnostics::audio::event(b10or::diagnostics::audio::PcmStop,core);m_impl->pcm.stop(core); } // Conecta o PCM do jogo ao audio Windows/Linux sem recriar WAVs, sem espera da CPU e com parada segura.

void PS2AudioBackend::onVagTransfer(const uint8_t *rdram, uint32_t srcAddr, uint32_t sizeBytes)
{
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::VagInput,srcAddr,sizeBytes);
    if (nativeSpu2V49())
        return;
    if (!rdram || sizeBytes < 48)
        return;

    const uint32_t physAddr = srcAddr & PS2_RAM_MASK;
    if (physAddr + sizeBytes > PS2_RAM_SIZE)
        return;

    std::vector<int16_t> pcm;
    uint32_t sampleRate = 44100;

    if(b10or::diagnostics::audioPayloadsEnabled())b10or::diagnostics::audio::blob("vag-input",physAddr,rdram+physAddr,sizeBytes,true);
    if (!ps2_vag::decode(rdram + physAddr, sizeBytes, pcm, sampleRate))
        return;

    std::lock_guard<std::mutex> lock(m_mutex);
    DecodedSample sample;
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::VagDecoded,physAddr,pcm.size(),sampleRate);
    sample.pcm = std::move(pcm);
    sample.sampleRate = sampleRate;
    m_sampleBank[physAddr] = std::move(sample);
    m_mostRecentSampleKey = physAddr;
}

void PS2AudioBackend::onVagTransferFromBuffer(const uint8_t *data, uint32_t sizeBytes, uint32_t keyAddr)
{
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::VagInput,keyAddr,sizeBytes);
    if (nativeSpu2V49())
        return;
    if (!data || sizeBytes < 48)
        return;

    std::vector<int16_t> pcm;
    uint32_t sampleRate = 44100;

    if(b10or::diagnostics::audioPayloadsEnabled())b10or::diagnostics::audio::blob("vag-input",keyAddr,data,sizeBytes,true);
    if (!ps2_vag::decode(data, sizeBytes, pcm, sampleRate))
        return;

    const uint32_t physAddr = keyAddr & PS2_RAM_MASK;
    std::lock_guard<std::mutex> lock(m_mutex);
    DecodedSample sample;
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::VagDecoded,physAddr,pcm.size(),sampleRate);
    sample.pcm = std::move(pcm);
    sample.sampleRate = sampleRate;
    m_sampleBank[physAddr] = sample;
    m_mostRecentSampleKey = physAddr;
    m_loadOrderSamples.push_back(std::move(sample));
    m_loadOrderSampleKeys.push_back(physAddr);
    constexpr size_t kMaxLoadOrderSamples = 32;
    if (m_loadOrderSamples.size() > kMaxLoadOrderSamples)
    {
        m_loadOrderSamples.erase(m_loadOrderSamples.begin());
        m_loadOrderSampleKeys.erase(m_loadOrderSampleKeys.begin());
    }
}

namespace
{
    constexpr uint32_t LIBSD_CMD_SET_VOICE = 0x8010u;
}

void PS2AudioBackend::onSoundCommand(uint32_t sid, uint32_t rpcNum,
                                     const uint8_t *sendBuf, uint32_t sendSize,
                                     uint8_t *recvBuf, uint32_t recvSize)
{
    b10or::diagnostics::audio::Rpc b10orRpc(sid,rpcNum,sendBuf,sendSize,recvBuf,recvSize);
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::SoundRpc,sid,rpcNum,sendSize,recvSize);
    if (nativeSpu2V49() || sid != 0x80000701u)
        return;

    if ((rpcNum == LIBSD_CMD_SET_VOICE || (rpcNum & 0xFF00u) == 0x8100u) &&
        sendBuf && sendSize >= 20)
    {
        uint32_t sampleAddr = 0;
        uint32_t voiceIndex = 0xFFFFFFFFu;
        for (int vo = 4; vo >= 0 && voiceIndex == 0xFFFFFFFFu; vo -= 4)
        {
            if (vo < static_cast<int>(sendSize))
            {
                uint32_t v = 0;
                std::memcpy(&v, sendBuf + vo, sizeof(v));
                if (v < 24u)
                    voiceIndex = v;
            }
        }

        constexpr uint32_t kMinPlausibleAddr = 0x1000u;
        for (int off = 12; off <= 24 && sampleAddr == 0; off += 4)
        {
            if (sendSize >= static_cast<uint32_t>(off + 4))
            {
                uint32_t cand = 0;
                std::memcpy(&cand, sendBuf + off, sizeof(cand));
                if (cand >= kMinPlausibleAddr && (cand <= PS2_RAM_MASK || (cand & ~PS2_RAM_MASK) == 0))
                    sampleAddr = cand;
            }
        }
        if (sampleAddr == 0)
            sampleAddr = m_mostRecentSampleKey;

        float pitch = 1.0f;
        if (sendSize >= 12)
        {
            uint16_t pitchHalf = 0;
            std::memcpy(&pitchHalf, sendBuf + 8, sizeof(pitchHalf));
            if (pitchHalf != 0)
                pitch = 4096.0f / static_cast<float>(pitchHalf);
        }
        play(sampleAddr, pitch, 1.0f, voiceIndex);
    }
}

void PS2AudioBackend::play(uint32_t sampleAddr, float pitch, float volume, uint32_t voiceIndex)
{
    b10or::diagnostics::audio::event(b10or::diagnostics::audio::PlayRequest,sampleAddr,voiceIndex,std::bit_cast<uint32_t>(pitch),std::bit_cast<uint32_t>(volume));
    std::lock_guard<std::mutex> lock(m_mutex);
    DecodedSample *sampleToPlay = nullptr;
    uint32_t sampleKey = 0;

    auto it = m_sampleBank.find(sampleAddr & PS2_RAM_MASK);
    if (it != m_sampleBank.end())
    {
        sampleToPlay = &it->second;
        sampleKey = it->first;
    }
    else if (voiceIndex != 0xFFFFFFFFu &&
             voiceIndex < m_loadOrderSamples.size() &&
             voiceIndex < m_loadOrderSampleKeys.size())
    {
        sampleToPlay = &m_loadOrderSamples[voiceIndex];
        sampleKey = m_loadOrderSampleKeys[voiceIndex];
    }
    else
    {
        it = m_sampleBank.find(m_mostRecentSampleKey);
        if (it == m_sampleBank.end()){b10or::diagnostics::audio::event(b10or::diagnostics::audio::PlayResult,sampleAddr,voiceIndex,0,1);return;}
        sampleToPlay = &it->second;
        sampleKey = it->first;
    }
    if (!sampleToPlay || sampleToPlay->pcm.empty())
        return;

    const bool isBgm = (sampleToPlay->pcm.size() > static_cast<size_t>(sampleToPlay->sampleRate * 5));
    playDecodedSample(sampleKey, *sampleToPlay, pitch, volume, isBgm);
}

void PS2AudioBackend::pruneFinishedSounds()
{
#if defined(PLATFORM_VITA)
    return;
#else
    
#endif
}

void PS2AudioBackend::playDecodedSample(uint32_t sampleKey, DecodedSample &sample, float pitch, float volume,
                                        bool isBgm)
{
#if defined(PLATFORM_VITA)
    (void)sampleKey;
    (void)sample;
    (void)pitch;
    (void)volume;
    (void)isBgm;
    return;
#else
    
#endif
}

void PS2AudioBackend::stop(uint32_t voiceId)
{
    (void)voiceId;
}

void PS2AudioBackend::stopAll()
{
    std::lock_guard<std::mutex> lock(m_mutex);
#if defined(PLATFORM_VITA)
    return;
#else
    // Limpa o audio ja enfileirado quando o jogo solicita parada completa.
#endif
}
