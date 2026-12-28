// Pruebas sin host: DSP, procesador, estado y capturas del editor.
#include "PluginEditor.h"
#include "PluginProcessor.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <new>

// Cuenta asignaciones para comprobar que el audio no usa el montón
static std::atomic<bool> counting { false };
static std::atomic<int> allocations { 0 };
void* operator new (std::size_t n)
{
    if (counting) ++allocations;
    if (auto* p = std::malloc (n ? n : 1)) return p;
    throw std::bad_alloc();
}
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, std::size_t) noexcept { std::free (p); }

using namespace heberix;
static int failures = 0, checks = 0;

static void check (bool ok, const juce::String& what)
{
    ++checks;
    if (! ok) ++failures;
    std::printf ("%s  %s\n", ok ? "OK   " : "FALLA", what.toRawUTF8());
}

constexpr double fs = 48000.0, twoPi = 6.283185307179586;

static std::vector<double> sine (double amp, double hz, int n, double rate = fs)
{
    std::vector<double> v ((size_t) n);
    for (int i = 0; i < n; ++i) v[(size_t) i] = amp * std::sin (twoPi * hz * i / rate);
    return v;
}

static Meters run (Engine& e, std::vector<double>& l, std::vector<double>* r = nullptr, int block = 256)
{
    Meters total;
    for (size_t pos = 0; pos < l.size(); pos += (size_t) block)
    {
        const int n = (int) std::min ((size_t) block, l.size() - pos);
        double* d[2] = { l.data() + pos, r != nullptr ? r->data() + pos : nullptr };
        auto m = e.process (d, r != nullptr ? 2 : 1, n);
        if (std::abs (m.compGainDb) > std::abs (total.compGainDb)) total.compGainDb = m.compGainDb;
        total.limiterGrDb = std::max (total.limiterGrDb, m.limiterGrDb);
    }
    return total;
}

static Engine make (const Params& p, double rate = fs)
{
    Engine e;
    e.setParams (p);
    e.prepare (rate);
    return e;
}

static double peakOf (const std::vector<double>& v, size_t from = 0)
{
    double m = 0;
    for (size_t i = from; i < v.size(); ++i) m = std::max (m, std::abs (v[i]));
    return m;
}

static double maxStep (const std::vector<double>& v, size_t from)
{
    double m = 0;
    for (size_t i = std::max<size_t> (from, 1); i < v.size(); ++i) m = std::max (m, std::abs (v[i] - v[i - 1]));
    return m;
}

// Amplitud de una frecuencia (ventana con un número entero de ciclos)
static double bin (const std::vector<double>& v, double hz, size_t from, size_t len)
{
    double re = 0, im = 0;
    for (size_t i = 0; i < len; ++i)
    {
        re += v[from + i] * std::cos (twoPi * hz * (double) i / fs);
        im += v[from + i] * std::sin (twoPi * hz * (double) i / fs);
    }
    return 2.0 * std::sqrt (re * re + im * im) / (double) len;
}

static Params staticParams() // sin dinámica en el tiempo apreciable: CC
{
    Params p;
    p.thresholdDb = -20; p.ratio = 4; p.kneeDb = 0; p.attackMs = 1; p.releaseMs = 50; p.limiter = false;
    return p;
}

static void dspTests()
{
    // Curva estática y medidor. Entrada constante de -8 dB, umbral -20, 4:1 => -9 dB
    {
        auto p = staticParams();
        p.scHpfHz = 20;
        auto e = make (p);
        auto x = sine (dbToGain (-8), 1000, 48000);
        p.attackMs = 0.1; p.releaseMs = 2000; e.setParams (p);
        auto out = x;
        auto m = run (e, out);
        const double applied = gainToDb (peakOf (out, 40000) / peakOf (x, 40000));
        check (std::abs (m.compGainDb - applied) < 0.6, "Medidor (" + juce::String (m.compGainDb, 2)
               + " dB) concuerda con la reduccion aplicada (" + juce::String (applied, 2) + " dB)");
        check (applied < -8.0 && applied > -9.3, "4:1 con 12 dB sobre el umbral reduce cerca de 9 dB: " + juce::String (applied, 2));
    }
    check (std::abs (curveAmountDb (-8, -20, 4, 0) - 9.0) < 1e-9, "Curva dura exacta: 9 dB");
    check (std::abs (curveAmountDb (-20, -20, 4, 12) - 1.125) < 1e-9, "Rodilla suave en el umbral: 1.125 dB");
    check (std::abs (curveAmountDb (-14, -20, 4, 12) - 4.5) < 1e-9, "Rodilla continua en su extremo superior");
    {
        auto p = staticParams(); p.expand = true;
        auto e = make (p);
        auto out = sine (dbToGain (-8), 1000, 48000);
        auto m = run (e, out);
        check (m.compGainDb > 7.0 && peakOf (out, 40000) > dbToGain (-2), "Expansion ascendente sube la senal: +" + juce::String (m.compGainDb, 2) + " dB");
    }
    {
        auto p = staticParams();
        auto e = make (p);
        std::vector<double> l (48000, 0.0), r (48000, 0.0);
        run (e, l, &r);
        check (peakOf (l) == 0.0 && peakOf (r) == 0.0, "Silencio estereo produce silencio exacto");
    }
    {
        auto p = staticParams(); p.limiter = true; p.ceilingDb = -1.0; p.makeupDb = 18; p.mode = Mode::warm;
        for (double rate : { 44100.0, 48000.0, 96000.0, 192000.0 })
        {
            auto e = make (p, rate);
            juce::Random rng (7);
            std::vector<double> l (40000), r (40000);
            for (size_t i = 0; i < l.size(); ++i)
            {
                const double burst = (i / 700) % 3 == 0 ? 8.0 : 0.05;
                l[i] = burst * (rng.nextDouble() * 2 - 1);
                r[i] = burst * (rng.nextDouble() * 2 - 1);
            }
            run (e, l, &r, 333);
            const double pk = std::max (peakOf (l), peakOf (r));
            check (pk <= dbToGain (-1.0) + 1e-9, "Limitador respeta el techo a " + juce::String ((int) rate) + " Hz: " + juce::String (gainToDb (pk), 3) + " dBFS");
        }
        auto e = make (p);
        auto x = sine (4.0, 100, 48000);
        auto m = run (e, x);
        check (m.limiterGrDb > 3.0, "Indicador del limitador: " + juce::String (m.limiterGrDb, 1) + " dB");
    }
    {
        // El limitador, sin superar el techo, es un retardo puro
        auto p = staticParams(); p.ratio = 1; p.limiter = true;
        auto e = make (p);
        std::vector<double> x (1000, 0.0);
        x[100] = 0.5;
        run (e, x);
        size_t at = 0;
        for (size_t i = 0; i < x.size(); ++i) if (std::abs (x[i]) > 0.4) at = i;
        check ((int) at - 100 == e.latencySamples(), "Latencia medida = declarada: " + juce::String (e.latencySamples()) + " muestras");
    }
    {
        auto p = staticParams(); p.thresholdDb = -40; p.ratio = 10; p.makeupDb = 6;
        auto e = make (p);
        auto x = sine (0.5, 100, 48000);
        const auto dry = x;
        std::vector<double> head (x.begin(), x.begin() + 24000), tail (x.begin() + 24000, x.end());
        run (e, head);
        p.bypass = true; e.setParams (p);
        run (e, tail);
        const int lat = e.latencySamples();
        check (maxStep (tail, 0) < 0.03, "Bypass sin saltos (paso maximo " + juce::String (maxStep (tail, 0), 4) + ")");
        double err = 0;
        for (size_t i = 6000; i < tail.size(); ++i) err = std::max (err, std::abs (tail[i] - dry[24000 + i - (size_t) lat]));
        check (err < 1e-9, "Bypass entrega la senal seca alineada con la latencia");
    }
    {
        auto p = staticParams(); p.limiter = true;
        auto e = make (p);
        std::vector<double> all;
        for (int i = 0; i < 40; ++i)
        {
            p.thresholdDb = i % 2 ? -50 : 0; p.makeupDb = i % 2 ? 12 : -12; p.mix = i % 3 ? 1.0 : 0.0;
            p.mode = (Mode) (i % 4); p.expand = i % 5 == 0; p.rms = i % 2 == 0; p.limiter = i % 7 != 0;
            e.setParams (p);
            std::vector<double> b (1200);
            for (int n = 0; n < 1200; ++n) b[(size_t) n] = 0.2 * std::sin (twoPi * 100 * (i * 1200 + n) / fs);
            run (e, b, nullptr, 64);
            all.insert (all.end(), b.begin(), b.end());
        }
        check (maxStep (all, 200) < 0.05, "Cambios bruscos de parametros sin clics (paso maximo " + juce::String (maxStep (all, 200), 4) + ")");
    }
    {
        auto p = staticParams(); p.limiter = true;
        auto e = make (p);
        std::vector<double> x (4096, 1.0e30);
        x[5] = std::numeric_limits<double>::quiet_NaN();
        x[9] = std::numeric_limits<double>::infinity();
        run (e, x);
        auto y = sine (0.1, 1000, 48000);
        run (e, y);
        bool finite = true;
        for (auto v : x) finite = finite && std::isfinite (v);
        for (auto v : y) finite = finite && std::isfinite (v);
        check (finite && peakOf (y, 24000) > 0.05, "NaN, infinito y valores enormes: salida finita y se recupera");
    }
    // Carácter: armónicos y diferencias
    {
        Params p = staticParams(); p.thresholdDb = 0; p.mode = Mode::clean;
        auto measure = [] (Params q)
        {
            auto e = make (q);
            auto x = sine (0.25, 1000, 96000);
            run (e, x);
            return std::pair<double, double> (bin (x, 2000, 48000, 48000) / bin (x, 1000, 48000, 48000),
                                              bin (x, 3000, 48000, 48000) / bin (x, 1000, 48000, 48000));
        };
        const auto clean = measure (p);
        p.mode = Mode::warm;
        const auto warm = measure (p);
        check (clean.first < 1e-6 && clean.second < 1e-6, "Ruta limpia sin armonicos");
        check (warm.first > 0.003 && warm.first < 0.03 && warm.second < 0.01,
               "Warm a -12 dBFS: H2 " + juce::String (warm.first * 100, 2) + " %, H3 " + juce::String (warm.second * 100, 2) + " %");
    }
    {
        auto render = [] (Mode mode, bool autoRel, double feel)
        {
            Params p; p.thresholdDb = -24; p.ratio = 6; p.attackMs = 10; p.releaseMs = 150;
            p.mode = mode; p.autoRelease = autoRel; p.feel = feel; p.limiter = false;
            auto e = make (p);
            auto x = sine (1.0, 200, 96000);
            for (size_t i = 0; i < x.size(); ++i) x[i] *= (i % 24000) < 6000 ? 0.8 : 0.03;
            run (e, x);
            return x;
        };
        auto diff = [] (const std::vector<double>& a, const std::vector<double>& b)
        {
            double s = 0, r = 0;
            for (size_t i = 0; i < a.size(); ++i) { s += (a[i] - b[i]) * (a[i] - b[i]); r += a[i] * a[i]; }
            return 10 * std::log10 (s / r + 1e-30);
        };
        const auto c = render (Mode::clean, false, 0);
        for (auto [name, mode] : { std::pair<const char*, Mode> { "Smooth", Mode::smooth }, { "Electro", Mode::electro }, { "Warm", Mode::warm } })
        {
            const double d = diff (c, render (mode, false, 0));
            check (d > -45, juce::String (name) + " difiere de Clean: " + juce::String (d, 1) + " dB");
        }
        check (diff (c, render (Mode::clean, true, 0)) > -40, "Auto Release cambia la respuesta");
        check (diff (c, render (Mode::clean, false, 1)) > -40, "Feel cambia la respuesta");
    }
    {
        auto p = staticParams(); p.link = 1;
        auto gains = [&p]
        {
            auto e = make (p);
            auto l = sine (0.8, 1000, 48000), r = sine (0.05, 1000, 48000);
            run (e, l, &r);
            return peakOf (r, 40000) / 0.05;
        };
        const double linked = gains();
        p.link = 0;
        const double free = gains();
        check (linked < 0.5 && free > 0.98, "Enlace estereo: canal debil " + juce::String (linked, 2) + " enlazado, " + juce::String (free, 2) + " libre");
    }
}

static void processorTests()
{
    CompProcessor proc;
    juce::MidiBuffer midi;
    for (int channels : { 1, 2 })
        for (double rate : { 44100.0, 96000.0 })
        {
            auto set = channels == 1 ? juce::AudioChannelSet::mono() : juce::AudioChannelSet::stereo();
            juce::AudioProcessor::BusesLayout layout;
            layout.inputBuses.add (set);
            layout.outputBuses.add (set);
            const bool ok = proc.setBusesLayout (layout);
            proc.prepareToPlay (rate, 512);
            bool finite = true;
            for (int n : { 0, 1, 37, 512, 4096 })
            {
                juce::AudioBuffer<float> f (channels, n);
                juce::AudioBuffer<double> d (channels, n);
                for (int c = 0; c < channels; ++c)
                    for (int i = 0; i < n; ++i) { f.setSample (c, i, 0.7f); d.setSample (c, i, 0.7); }
                proc.processBlock (f, midi);
                proc.processBlock (d, midi);
                if (n > 0) finite = finite && std::isfinite (f.getMagnitude (0, n)) && std::isfinite (d.getMagnitude (0, n));
            }
            check (ok && finite && proc.getLatencySamples() == juce::roundToInt (rate * 0.0015),
                   juce::String (channels) + " canal(es) a " + juce::String ((int) rate) + " Hz, 32/64 bits, latencia " + juce::String (proc.getLatencySamples()));
        }

    proc.prepareToPlay (fs, 512);
    juce::AudioBuffer<float> b (2, 512);
    b.clear();
    allocations = 0;
    counting = true;
    for (int i = 0; i < 200; ++i) proc.processBlock (b, midi);
    counting = false;
    check (allocations == 0, "processBlock no asigna memoria (" + juce::String (allocations.load()) + " asignaciones)");

    auto get = [] (CompProcessor& p, const char* id) { return p.apvts.getRawParameterValue (id)->load(); };
    auto userSet = [] (CompProcessor& p, const char* id, float v)
    {
        auto* param = p.apvts.getParameter (id);
        param->beginChangeGesture();
        param->setValueNotifyingHost (param->convertTo0to1 (v));
        param->endChangeGesture();
    };

    proc.history.clear();
    userSet (proc, "threshold", -30);
    auto* mixP = proc.apvts.getParameter ("mix");
    mixP->setValueNotifyingHost (0.5f); // automatización: sin gesto
    check (proc.history.undo() && std::abs (get (proc, "threshold") + 18) < 0.05f && std::abs (get (proc, "mix") - 50) < 0.5f,
           "Deshacer revierte lo manual y respeta la automatizacion");
    check (proc.history.redo() && std::abs (get (proc, "threshold") + 30) < 0.05f, "Rehacer");

    for (int i = 0; i < CompProcessor::presetNames().size(); ++i)
    {
        proc.loadPreset (i);
        check (proc.presetIndex() == i, "Preset: " + CompProcessor::presetNames()[i]);
    }
    proc.loadPreset (1);
    proc.history.undo();
    check (std::abs (get (proc, "ratio") - 1.5f) < 0.05f, "Deshacer un preset completo en un paso");

    // Estado completo
    proc.loadPreset (3);
    userSet (proc, "ceiling", -2.5f);
    userSet (proc, "bypass", 1);
    proc.selectSlot (1);
    userSet (proc, "ratio", 9);
    proc.setSkin (2);
    juce::MemoryBlock state;
    proc.getStateInformation (state);
    CompProcessor other;
    other.setStateInformation (state.getData(), (int) state.getSize());
    bool same = true;
    for (auto& id : ids::all) same = same && std::abs (proc.apvts.getParameter (id)->getValue() - other.apvts.getParameter (id)->getValue()) < 1e-5f;
    check (same && other.skin() == 2 && other.currentSlot() == 1, "Estado restaurado: parametros, skin y slot A/B");
    proc.selectSlot (0);
    other.selectSlot (0);
    check (other.presetName() == "Bajo Firme" && std::abs (get (other, "ceiling") + 2.5f) < 0.05f, "El slot inactivo tambien se restaura");
    other.setStateInformation ("basura", 6);
    check (other.skin() == 2, "Estado corrupto se ignora");

    const auto file = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("prueba.hbcomp");
    proc.savePresetFile (file);
    CompProcessor loaded;
    check (loaded.loadPresetFile (file) && std::abs (get (loaded, "ceiling") + 2.5f) < 0.05f, "Guardar y cargar preset en archivo");
    file.deleteFile();

    float before[18];
    for (int i = 0; i < ids::all.size(); ++i) before[i] = get (proc, ids::all[i].toRawUTF8());
    for (int s = 0; s < 3; ++s) proc.setSkin (s);
    bool unchanged = true;
    for (int i = 0; i < ids::all.size(); ++i) unchanged = unchanged && before[i] == get (proc, ids::all[i].toRawUTF8());
    check (unchanged, "Cambiar de skin no modifica parametros");
}

static void benchmark()
{
    CompProcessor proc;
    proc.loadPreset (2);
    proc.prepareToPlay (fs, 256);
    juce::AudioBuffer<float> source (2, 256), b (2, 256);
    juce::Random rng (1);
    for (int c = 0; c < 2; ++c)
        for (int i = 0; i < 256; ++i) source.setSample (c, i, rng.nextFloat() - 0.5f);
    juce::MidiBuffer midi;
    const int blocks = (int) (60 * fs / 256);
    const auto start = std::chrono::steady_clock::now();
    for (int i = 0; i < blocks; ++i) { b.makeCopyOf (source, true); proc.processBlock (b, midi); }
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count();
    std::printf ("RENDIMIENTO: 60 s estereo, 48 kHz, bloque 256, modo Warm + limitador: %.3f s (%.1fx tiempo real)\n", secs, 60.0 / secs);
}

static void screenshots (const juce::File& dir)
{
    dir.createDirectory();
    CompProcessor proc;
    proc.loadPreset (1);
    proc.prepareToPlay (fs, 4800);
    juce::AudioBuffer<float> b (2, 4800);
    juce::MidiBuffer midi;
    for (int k = 0; k < 4; ++k)
    {
        for (int c = 0; c < 2; ++c)
            for (int i = 0; i < 4800; ++i) b.setSample (c, i, 0.47f * (float) std::sin (twoPi * 1000 * i / fs));
        proc.processBlock (b, midi);
    }
    const float in = proc.meterIn, out = proc.meterOut, red = proc.meterReduction;
    for (int s = 0; s < 3; ++s)
    {
        proc.setSkin (s);
        proc.meterIn = in; proc.meterOut = out; proc.meterReduction = red;
        std::unique_ptr<juce::AudioProcessorEditor> ed (proc.createEditor());
        const auto image = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
        auto file = dir.getChildFile ("skin" + juce::String (s + 1) + ".png");
        file.deleteFile();
        juce::FileOutputStream os (file);
        check (juce::PNGImageFormat().writeImageToStream (image, os), "Captura del editor, skin " + juce::String (skinAt (s).name));
        for (int w : { 768, 1920 })
        {
            ed->setSize (w, w * CompEditor::baseH / CompEditor::baseW);
            check (ed->getWidth() == w, "Redimensiona a " + juce::String (w) + " px");
        }
        proc.uiScale = 0.65f;
    }
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    dspTests();
    processorTests();
    if (argc > 1) screenshots (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1]));
    benchmark();
    std::printf ("\n%d comprobaciones, %d fallos\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
