// Motor de HEBERIX COMP. C++ estándar, sin JUCE. Sin asignaciones fuera de prepare().
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <vector>

namespace heberix
{
enum class Mode { clean = 0, smooth, electro, warm };

struct Params
{
    double thresholdDb = -18.0, ratio = 4.0, kneeDb = 6.0;
    double attackMs = 10.0, releaseMs = 150.0;
    double makeupDb = 0.0, mix = 1.0, trimDb = 0.0;
    double feel = 0.0;          // -1..1
    double link = 1.0;          // 0..1
    double scHpfHz = 20.0;
    double ceilingDb = -0.3;
    Mode mode = Mode::clean;
    bool autoRelease = false, rms = false, expand = false, limiter = true, bypass = false;
};

struct Meters
{
    double inPeak = 0.0, outPeak = 0.0; // lineal
    double compGainDb = 0.0;            // ganancia aplicada de mayor magnitud (negativa = reducción)
    double limiterGrDb = 0.0;           // positiva
};

inline double dbToGain (double db) { return std::pow (10.0, db / 20.0); }
inline double gainToDb (double g)  { return 20.0 * std::log10 (std::max (g, 1.0e-9)); }

// Cantidad (dB, >= 0) de cambio de ganancia según la curva estática con rodilla cuadrática.
inline double curveAmountDb (double levelDb, double thresholdDb, double ratio, double kneeDb)
{
    const double over = levelDb - thresholdDb;
    const double slope = 1.0 - 1.0 / std::max (1.0, ratio);
    if (kneeDb > 0.0 && 2.0 * std::abs (over) <= kneeDb)
    {
        const double x = over + kneeDb * 0.5;
        return slope * x * x / (2.0 * kneeDb);
    }
    return over > 0.0 ? slope * over : 0.0;
}

struct Smoothed
{
    double value = 0.0, target = 0.0;
    void snap() { value = target; }
    double next (double coeff)
    {
        value += coeff * (target - value);
        if (std::abs (target - value) < 1.0e-7) value = target;
        return value;
    }
};

class Engine
{
public:
    static constexpr double lookaheadMs = 1.5;
    static constexpr double maxExpansionDb = 24.0;

    void prepare (double sampleRate)
    {
        fs = sampleRate > 0.0 ? sampleRate : 44100.0;
        latency = std::max (1, (int) std::lround (lookaheadMs * 0.001 * fs));
        const int n = latency + 1;
        for (auto& c : ch) { c.wetDelay.assign ((size_t) n, 0.0); c.dryDelay.assign ((size_t) n, 0.0); }
        ceilDelay.assign ((size_t) n, 1.0);
        boxBuf.assign ((size_t) n, 1.0);
        minVal.assign ((size_t) n + 1, 1.0);
        minPos.assign ((size_t) n + 1, 0);
        smoothCoeff = coeff (15.0);
        fadeCoeff = coeff (5.0);
        reset();
    }

    void reset()
    {
        for (auto* s : all()) s->snap();
        for (auto& c : ch)
        {
            std::fill (c.wetDelay.begin(), c.wetDelay.end(), 0.0);
            std::fill (c.dryDelay.begin(), c.dryDelay.end(), 0.0);
            c.hp1 = c.hp2 = c.ms = c.env = c.slowEnv = c.post = 0.0;
            c.fast = c.slow = -90.0;
            c.dcX = c.dcY = 0.0;
        }
        std::fill (ceilDelay.begin(), ceilDelay.end(), dbToGain (p.ceilingDb));
        std::fill (boxBuf.begin(), boxBuf.end(), 1.0);
        boxSum = (double) boxBuf.size();
        head = tail = 0; counter = 0; writePos = 0; held = 1.0;
    }

    int latencySamples() const { return latency; }

    void setParams (const Params& np)
    {
        p = np;
        thr.target = p.thresholdDb; ratio.target = p.ratio;
        knee.target = p.mode == Mode::smooth ? std::min (24.0, p.kneeDb + 6.0) : p.kneeDb;
        makeup.target = dbToGain (p.makeupDb); trim.target = dbToGain (p.trimDb);
        mix.target = p.mix; feel.target = p.feel; link.target = p.link;
        ceiling.target = dbToGain (p.ceilingDb);
        direction.target = p.expand ? -1.0 : 1.0;
        rmsBlend.target = p.rms ? 1.0 : 0.0;
        warm.target = p.mode == Mode::warm ? 1.0 : 0.0;
        limOn.target = p.limiter ? 1.0 : 0.0;
        bypassMix.target = p.bypass ? 1.0 : 0.0;
    }

    template <typename Sample>
    Meters process (Sample* const* data, int numChannels, int numSamples)
    {
        Meters m;
        const int nc = std::min (numChannels, 2);
        if (nc <= 0 || boxBuf.empty()) return m;

        // Constantes de tiempo por bloque
        double att = p.attackMs, rel = p.releaseMs;
        if (p.mode == Mode::smooth)  { att *= 1.5;  rel *= 1.25; }
        if (p.mode == Mode::electro) { att = std::max (0.05, att * 0.35); rel = std::max (5.0, rel * 0.4); }
        const double aAtt = coeff (att), aRel = coeff (rel);
        const double aFastRel = coeff (std::max (40.0, rel * 0.5));
        const double aSlowAtt = coeff (150.0);
        const double aSlowRel = coeff (std::clamp (rel * 8.0, 500.0, 5000.0));
        const double aPost = p.mode == Mode::smooth ? coeff (4.0) : 1.0;
        const double aRms = coeff (10.0);
        const double aTFast = coeff (0.2), aTFastRel = coeff (30.0), aTSlow = coeff (25.0), aTSlowRel = coeff (120.0);
        const double aLimRel = coeff (60.0);
        const double dcR = std::exp (-2.0 * 3.141592653589793 * 5.0 / fs);

        // Paso alto de 2.º orden para el detector (TPT SVF, Butterworth)
        const double g = std::tan (3.141592653589793 * std::clamp (p.scHpfHz, 20.0, 0.45 * fs) / fs);
        const double k = 1.4142135623730951;
        const double a1 = 1.0 / (1.0 + g * (g + k)), a2 = g * a1, a3 = g * a2;

        const int size = latency + 1;

        for (int i = 0; i < numSamples; ++i)
        {
            const double t = thr.next (smoothCoeff), r = ratio.next (smoothCoeff), kn = knee.next (smoothCoeff);
            const double mk = makeup.next (smoothCoeff), mx = mix.next (smoothCoeff), tr = trim.next (smoothCoeff);
            const double fl = feel.next (smoothCoeff), lk = link.next (smoothCoeff), cl = ceiling.next (smoothCoeff);
            const double dir = direction.next (smoothCoeff), rb = rmsBlend.next (smoothCoeff);
            const double wm = warm.next (smoothCoeff), lim = limOn.next (fadeCoeff), byp = bypassMix.next (fadeCoeff);

            double in[2] = {}, level[2] = {}, wet[2] = {};

            for (int c = 0; c < nc; ++c)
            {
                double x = (double) data[c][i];
                if (! std::isfinite (x)) x = 0.0;
                x = std::clamp (x, -64.0, 64.0);
                in[c] = x;
                m.inPeak = std::max (m.inPeak, std::abs (x));

                auto& s = ch[c];
                const double v3 = x - s.hp2;
                const double v1 = a1 * s.hp1 + a2 * v3;
                const double v2 = s.hp2 + a2 * s.hp1 + a3 * v3;
                s.hp1 = 2.0 * v1 - s.hp1;
                s.hp2 = 2.0 * v2 - s.hp2;
                const double sc = x - k * v1 - v2;

                s.ms += aRms * (sc * sc - s.ms);
                if (s.ms < 1.0e-20) s.ms = 0.0;
                const double peakDb = gainToDb (std::abs (sc));
                const double rmsDb = 10.0 * std::log10 (std::max (s.ms, 1.0e-18));
                level[c] = peakDb + rb * (rmsDb - peakDb);
            }

            const double linked = nc == 2 ? std::max (level[0], level[1]) : level[0];
            double meterGain = 0.0;

            for (int c = 0; c < nc; ++c)
            {
                auto& s = ch[c];
                const double lv = level[c] + lk * (linked - level[c]);
                const double target = curveAmountDb (lv, t, r, kn);

                // Liberación: en Electro se acelera cuanto mayor es la reducción
                double release = aRel;
                if (p.mode == Mode::electro) release = std::min (1.0, aRel * (1.0 + s.env / 12.0));

                if (p.autoRelease)
                {
                    s.env += (target > s.env ? aAtt : aFastRel) * (target - s.env);
                    s.slowEnv += (target > s.slowEnv ? aSlowAtt : aSlowRel) * (target - s.slowEnv);
                }
                else
                {
                    s.env += (target > s.env ? aAtt : release) * (target - s.env);
                    s.slowEnv = s.env;
                }
                double amount = std::max (s.env, s.slowEnv);
                s.post += aPost * (amount - s.post);
                amount = s.post;

                // Sensación: diferencia entre envolventes rápida y lenta = transitorio
                const double inDb = std::max (-90.0, gainToDb (std::abs (in[c])));
                s.fast += (inDb > s.fast ? aTFast : aTFastRel) * (inDb - s.fast);
                s.slow += (inDb > s.slow ? aTSlow : aTSlowRel) * (inDb - s.slow);
                const double trans = std::clamp ((s.fast - s.slow) / 12.0, 0.0, 1.0);
                amount *= fl >= 0.0 ? 1.0 - 0.7 * fl * trans : 1.0 - 0.4 * fl * trans;

                const double gainDb = std::clamp (-dir * amount, -90.0, maxExpansionDb);
                if (std::abs (gainDb) > std::abs (meterGain)) meterGain = gainDb;

                double y = in[c] * dbToGain (gainDb);

                // Warm: waveshaper asimétrico suave; solo se suma la diferencia, sin DC
                constexpr double drive = 0.6, bias = 0.15, off = 0.08975778474716;
                const double shaped = (std::tanh (drive * (y + bias)) - off) / (drive * (1.0 - off * off));
                const double diff = shaped - y;
                const double hp = diff - s.dcX + dcR * s.dcY;
                s.dcX = diff;
                s.dcY = std::abs (hp) < 1.0e-18 ? 0.0 : hp;
                y += wm * 0.6 * s.dcY;

                y *= mk;
                wet[c] = (in[c] + mx * (y - in[c])) * tr;
            }

            if (std::abs (meterGain) > std::abs (m.compGainDb)) m.compGainDb = meterGain;

            // Limitador: mínimo deslizante + liberación + media móvil, sobre audio retrasado
            const double peak = std::max (std::abs (wet[0]), nc == 2 ? std::abs (wet[1]) : 0.0);
            const double need = peak > cl ? cl / peak : 1.0;
            const int dq = (int) minVal.size();
            while (head != tail && minVal[(size_t) ((tail + dq - 1) % dq)] >= need) tail = (tail + dq - 1) % dq;
            minVal[(size_t) tail] = need; minPos[(size_t) tail] = counter; tail = (tail + 1) % dq;
            while (minPos[(size_t) head] <= counter - size) head = (head + 1) % dq;
            const double lowest = minVal[(size_t) head];
            ++counter;
            held = lowest < held ? lowest : held + aLimRel * (lowest - held);

            boxSum += held - boxBuf[(size_t) writePos];
            boxBuf[(size_t) writePos] = held;
            const double limGain = std::min (1.0, boxSum / (double) size);

            const int readPos = (writePos + 1) % size; // retardo exacto = latency
            ceilDelay[(size_t) writePos] = cl;
            const double cOut = ceilDelay[(size_t) readPos];
            const double applied = 1.0 + lim * (limGain - 1.0);
            m.limiterGrDb = std::max (m.limiterGrDb, -gainToDb (applied));

            for (int c = 0; c < nc; ++c)
            {
                auto& s = ch[c];
                s.wetDelay[(size_t) writePos] = wet[c];
                s.dryDelay[(size_t) writePos] = in[c];
                double y = s.wetDelay[(size_t) readPos] * applied;
                if (lim >= 1.0) y = std::clamp (y, -cOut, cOut); // seguro contra redondeo
                y += byp * (s.dryDelay[(size_t) readPos] - y);
                data[c][i] = (Sample) y;
                m.outPeak = std::max (m.outPeak, std::abs (y));
            }

            writePos = readPos;
            if (writePos == 0) // evita deriva numérica de la suma
            {
                boxSum = 0.0;
                for (double v : boxBuf) boxSum += v;
            }
        }
        return m;
    }

private:
    struct Channel
    {
        std::vector<double> wetDelay, dryDelay;
        double hp1 = 0, hp2 = 0, ms = 0, env = 0, slowEnv = 0, post = 0, fast = -90, slow = -90, dcX = 0, dcY = 0;
    };

    double coeff (double ms) const { return 1.0 - std::exp (-1.0 / (std::max (0.001, ms) * 0.001 * fs)); }

    std::vector<Smoothed*> all() // solo se usa en prepare/reset
    {
        return { &thr, &ratio, &knee, &makeup, &mix, &trim, &feel, &link, &ceiling,
                 &direction, &rmsBlend, &warm, &limOn, &bypassMix };
    }

    Params p;
    double fs = 44100.0, smoothCoeff = 1.0, fadeCoeff = 1.0, held = 1.0, boxSum = 0.0;
    int latency = 0, writePos = 0, head = 0, tail = 0;
    std::int64_t counter = 0;
    Channel ch[2];
    std::vector<double> ceilDelay, boxBuf, minVal;
    std::vector<std::int64_t> minPos;
    Smoothed thr, ratio, knee, makeup, mix, trim, feel, link, ceiling, direction, rmsBlend, warm, limOn, bypassMix;
};
}
