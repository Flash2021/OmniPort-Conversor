#pragma once
// PX21 V51: leitura com controle de taxa da fila da SPU2 (canal 2 do mixer PCM).
//
// A SPU2 gera 48 000 quadros por segundo do relogio do PS2; a placa de som
// consome 48 000 por segundo do relogio real. Quando os dois se afastam a fila
// enchia (descarte, latencia de ~330 ms) ou esvaziava (silencio): estalos.
// Aqui o consumidor mantem a fila perto de Target quadros:
//  - erro de ate +/-25% do alvo: reamostragem cubica com taxa ate +/-0,5%
//    (inaudivel; cobre deriva e oscilacao);
//  - alem disso (jogo abaixo/acima da velocidade real por mais tempo):
//    esticamento sem mudar o tom (WSOLA: trechos de 768 quadros com
//    cruzamento de 256, alinhados por correlacao), velocidade 0,4x..1,1x
//    (V56; antes 2x);
//  - excesso grande (rajada depois de carregamento, fila acima de 2x o alvo;
//    V56, antes 4x): salto direto para perto do alvo, com cruzamento. Assim a
//    musica nunca acelera mais que 10%: o excesso e pulado, nao tocado rapido.
//    PX21_AUDIO_FAST_CAP_V56=0 volta a 2x / 4x.
//  - falta real de dados: o ultimo valor decai a zero (sem clique) e a volta
//    entra com rampa de 64 quadros.
// Roda somente na thread de audio, sem locks, sem alocacao.
#include "runtime/reescrita/px21_chaves.h" // V81v
#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>

namespace px21StretchV51 {

struct Report {
    uint64_t resampled = 0, stretched = 0, silent = 0, jumps = 0, restarts = 0;
    double speedMin = 1.0, speedMax = 1.0, fill = 0.0;
};

class Stretcher {
public:
    static constexpr double Target = 4800.0;      // Quadros na fila (100 ms): rajada do dispositivo (~1200) + olhar a frente do esticamento (~1024) + folga.
    static constexpr unsigned Hop = 768u;          // Saida por trecho no modo esticado.
    static constexpr unsigned Overlap = 256u;      // Cruzamento entre trechos.
    static constexpr int Search = 192;             // Janela de alinhamento (+/- quadros).
    static constexpr unsigned Fade = 64u;          // Rampa de entrada/saida.
    static constexpr double MinSpeed = 0.4; // Jogo a ~45% ainda sem faltas.

    // PX21 V56: limite de aceleracao (1,1x) e salto a partir de 2x o alvo.
    static bool fastCapEnabled() noexcept
    {
        return true;
    }
    static double maxSpeed() noexcept { return fastCapEnabled() ? 1.10 : 2.0; }
    static double jumpFill() noexcept { return Target * (fastCapEnabled() ? 2.0 : 4.0); }

    // ring: amostras intercaladas L,R; mask = capacidade-1 (potencia de 2).
    // tail/head: indices absolutos (head exclusivo). Devolve o novo tail
    // (quadro mais antigo que ainda sera lido).
    uint64_t render(int16_t *out, size_t frames, const int16_t *ring, uint64_t mask, uint64_t tail, uint64_t head) noexcept
    {
        m_ring = ring; m_mask = mask; m_head = head;
        if (m_mode != Mode::Idle && (consumePoint() < tail || consumePoint() > head))
            m_mode = Mode::Idle; // A fila foi descartada por fora.
        m_tail = tail;

        const double fill = double(head - (m_mode == Mode::Idle ? tail : consumePoint()));
        const double alpha = 1.0 - std::exp(-double(frames) / 9600.0); // Media de ~200 ms: ignora as rajadas do dispositivo.
        m_fill += (fill - m_fill) * alpha;
        // Mudanca grande (rajada, dreno rapido): a media acompanha na hora para o
        // controle nao passar do ponto. As rajadas do dispositivo sao ~25% do alvo.
        if (std::fabs(fill - m_fill) > Target * 0.5)
            m_fill = fill;
        m_speed = speedFor(m_fill);
        if (m_mode != Mode::Idle && fill > jumpFill())
            m_jumpPending = true;
        m_report.fill = m_fill;
        m_report.speedMin = std::min(m_report.speedMin, m_speed);
        m_report.speedMax = std::max(m_report.speedMax, m_speed);

        for (size_t i = 0; i < frames; ++i)
            next(out[i * 2], out[i * 2 + 1]);
        return std::min(neededFrom(), head);
    }

    // Publica os totais acumulados (thread de audio escreve, relatorio le).
    void publish() noexcept
    {
        m_shared.resampled.store(m_report.resampled, std::memory_order_relaxed);
        m_shared.stretched.store(m_report.stretched, std::memory_order_relaxed);
        m_shared.silent.store(m_report.silent, std::memory_order_relaxed);
        m_shared.jumps.store(m_report.jumps, std::memory_order_relaxed);
        m_shared.restarts.store(m_report.restarts, std::memory_order_relaxed);
        m_shared.speedMin.store(m_report.speedMin, std::memory_order_relaxed);
        m_shared.speedMax.store(m_report.speedMax, std::memory_order_relaxed);
        m_shared.fill.store(m_report.fill, std::memory_order_relaxed);
    }
    Report snapshot() const noexcept
    {
        Report r;
        r.resampled = m_shared.resampled.load(std::memory_order_relaxed);
        r.stretched = m_shared.stretched.load(std::memory_order_relaxed);
        r.silent = m_shared.silent.load(std::memory_order_relaxed);
        r.jumps = m_shared.jumps.load(std::memory_order_relaxed);
        r.restarts = m_shared.restarts.load(std::memory_order_relaxed);
        r.speedMin = m_shared.speedMin.load(std::memory_order_relaxed);
        r.speedMax = m_shared.speedMax.load(std::memory_order_relaxed);
        r.fill = m_shared.fill.load(std::memory_order_relaxed);
        return r;
    }

    // Velocidade de leitura (quadros de entrada por quadro de saida).
    static double speedFor(double fill) noexcept
    {
        // Zona fina: fila entre 75% e 125% do alvo -> +/-0,5%. Fora dela o ganho
        // alto mantem o equilibrio acima de ~3000 quadros mesmo com o jogo a 50%.
        const double err = (fill - Target) / Target;
        if (std::fabs(err) <= 0.25)
            return 1.0 + 0.02 * err;
        const double extra = 0.005 + 4.0 * (std::fabs(err) - 0.25);
        return std::clamp(err > 0 ? 1.0 + extra : 1.0 - extra, MinSpeed, maxSpeed());
    }
    static bool resampleZone(double speed) noexcept { return std::fabs(speed - 1.0) <= 0.00501; }

private:
    enum class Mode { Idle, Resample, Stretch };

    int32_t at(uint64_t index, unsigned side) const noexcept { return m_ring[(index & m_mask) * 2u + side]; }

    uint64_t consumePoint() const noexcept
    {
        if (m_mode == Mode::Resample) return m_base + uint64_t(m_phase);
        if (m_mode == Mode::Stretch) return m_segment + m_position;
        return m_tail;
    }
    uint64_t neededFrom() const noexcept
    {
        if (m_mode == Mode::Resample) { const uint64_t i = m_base + uint64_t(m_phase); return i ? i - 1u : 0u; }
        // Esticado: o proximo trecho pode comecar ANTES da posicao atual (velocidade
        // < 1), no minimo em segment + MinSpeed*Hop - Search. Esses quadros ficam na
        // fila. Um quadro antes da posicao: a volta para a reamostragem le p0.
        if (m_mode == Mode::Stretch)
        {
            if (m_crossfade) return std::min(m_segment, m_continuation);
            const uint64_t earliestNext = m_segment + uint64_t(MinSpeed * Hop) - unsigned(Search);
            return std::min<uint64_t>(m_segment + m_position - (m_position ? 1u : 0u), earliestNext);
        }
        return m_tail;
    }

    void silence(int16_t &left, int16_t &right) noexcept
    {
        m_lastL = (m_lastL * 15) / 16;
        m_lastR = (m_lastR * 15) / 16;
        left = int16_t(m_lastL);
        right = int16_t(m_lastR);
        ++m_report.silent;
    }
    void emit(int32_t l, int32_t r, int16_t &left, int16_t &right) noexcept
    {
        if (m_fadeIn < Fade)
        {
            // Rampa de entrada a partir do valor que estava saindo.
            const int32_t w = int32_t(++m_fadeIn);
            l = (m_lastL * int32_t(Fade - w) + l * w) / int32_t(Fade);
            r = (m_lastR * int32_t(Fade - w) + r * w) / int32_t(Fade);
        }
        m_lastL = std::clamp(l, -32768, 32767);
        m_lastR = std::clamp(r, -32768, 32767);
        left = int16_t(m_lastL);
        right = int16_t(m_lastR);
    }
    void starve(int16_t &left, int16_t &right) noexcept
    {
        m_mode = Mode::Idle;
        silence(left, right);
    }

    void startStretch(uint64_t from) noexcept
    {
        m_mode = Mode::Stretch;
        m_segment = from;
        m_position = 0;
        m_crossfade = false;
    }

    // Proximo trecho: alinhado por correlacao normalizada com a continuacao natural.
    bool nextSegment() noexcept
    {
        const uint64_t continuation = m_segment + Hop;
        if (m_head < continuation + Overlap)
            return false;
        if (resampleZone(m_speed) && !m_jumpPending)
        {
            m_mode = Mode::Resample;
            m_base = continuation;
            m_phase = 0.0;
            return true;
        }
        int64_t nominal = int64_t(m_segment) + int64_t(std::llround(m_speed * Hop));
        if (m_jumpPending)
        {
            nominal = int64_t(m_head) - int64_t(Target);
            m_jumpPending = false;
            ++m_report.jumps;
        }
        int64_t low = std::max<int64_t>(nominal - Search, int64_t(m_tail));
        int64_t high = std::min<int64_t>(nominal + Search, int64_t(m_head) - int64_t(Hop + Overlap));
        if (high < low)
        {
            high = int64_t(m_head) - int64_t(Hop + Overlap);
            low = std::max<int64_t>(high, int64_t(m_tail));
            if (high < low)
                return false;
        }
        int64_t best = std::clamp<int64_t>(nominal, low, high);
        double bestScore = -1e300;
        for (int64_t c = low; c <= high; ++c)
        {
            double corr = 0.0, energy = 1.0;
            for (unsigned j = 0; j < Overlap; j += 2u)
            {
                const int32_t al = at(continuation + j, 0), ar = at(continuation + j, 1);
                const int32_t bl = at(uint64_t(c) + j, 0), br = at(uint64_t(c) + j, 1);
                corr += double(al) * bl + double(ar) * br;
                energy += double(bl) * bl + double(br) * br;
            }
            const double score = corr / std::sqrt(energy);
            if (score > bestScore) { bestScore = score; best = c; }
        }
        m_continuation = continuation;
        m_segment = uint64_t(best);
        m_position = 0;
        m_crossfade = true;
        return true;
    }

    void next(int16_t &left, int16_t &right) noexcept
    {
        if (m_mode == Mode::Idle)
        {
            // Partida (e volta de uma parada real) com a fila ja no alvo: o controle
            // comeca na zona fina, sem passar pelo esticamento.
            if (double(m_head - m_tail) < Target) { silence(left, right); return; }
            m_fill = double(m_head - m_tail);
            m_mode = Mode::Resample;
            m_base = m_tail + 1u;
            m_phase = 0.0;
            m_fadeIn = 0;
            ++m_report.restarts;
        }
        if (m_mode == Mode::Resample)
        {
            if (!resampleZone(m_speed) || m_jumpPending)
            {
                startStretch(m_base + uint64_t(std::llround(m_phase)));
            }
            else
            {
                const uint64_t i = m_base + uint64_t(m_phase);
                if (i + 2u >= m_head || i < m_tail + 1u) { starve(left, right); return; }
                const float t = float(m_phase - std::floor(m_phase));
                int32_t v[2];
                for (unsigned s = 0; s < 2u; ++s)
                {
                    const float p0 = float(at(i - 1u, s)), p1 = float(at(i, s)), p2 = float(at(i + 1u, s)), p3 = float(at(i + 2u, s));
                    const float y = 0.5f * (2.0f * p1 + (-p0 + p2) * t + (2.0f * p0 - 5.0f * p1 + 4.0f * p2 - p3) * t * t +
                                            (-p0 + 3.0f * p1 - 3.0f * p2 + p3) * t * t * t);
                    v[s] = int32_t(std::lrint(y));
                }
                m_phase += m_speed;
                if (m_phase >= 4096.0) { const double whole = std::floor(m_phase); m_base += uint64_t(whole); m_phase -= whole; }
                ++m_report.resampled;
                emit(v[0], v[1], left, right);
                return;
            }
        }
        // Mode::Stretch
        if (m_position >= Hop)
        {
            if (!nextSegment()) { starve(left, right); return; }
            if (m_mode == Mode::Resample) { next(left, right); return; }
        }
        const uint64_t i = m_segment + m_position;
        if (i >= m_head || (m_crossfade && m_continuation + m_position >= m_head)) { starve(left, right); return; }
        int32_t l = at(i, 0), r = at(i, 1);
        if (m_crossfade && m_position < Overlap)
        {
            const float w = (float(m_position) + 0.5f) / float(Overlap);
            l = int32_t(std::lrint(float(at(m_continuation + m_position, 0)) * (1.0f - w) + float(l) * w));
            r = int32_t(std::lrint(float(at(m_continuation + m_position, 1)) * (1.0f - w) + float(r) * w));
        }
        else
            m_crossfade = false;
        ++m_position;
        ++m_report.stretched;
        emit(l, r, left, right);
    }

    const int16_t *m_ring = nullptr;
    uint64_t m_mask = 0, m_head = 0, m_tail = 0;
    Mode m_mode = Mode::Idle;
    uint64_t m_base = 0;      // Reamostragem: indice do quadro p1 quando phase=0.
    double m_phase = 0.0;
    uint64_t m_segment = 0, m_continuation = 0;
    unsigned m_position = 0;
    bool m_crossfade = false, m_jumpPending = false;
    double m_fill = Target, m_speed = 1.0;
    int32_t m_lastL = 0, m_lastR = 0;
    unsigned m_fadeIn = Fade;
    Report m_report;
    struct Shared {
        std::atomic<uint64_t> resampled{0}, stretched{0}, silent{0}, jumps{0}, restarts{0};
        std::atomic<double> speedMin{1.0}, speedMax{1.0}, fill{0.0};
    } m_shared;
};

} // namespace px21StretchV51
