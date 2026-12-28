#include "PluginEditor.h"

using juce::Colour;
using juce::Graphics;
using Rect = juce::Rectangle<float>;

const Skin& skinAt (int index)
{
    static const Skin skins[] =
    {
        { "Oscuro Menta",     Colour (0xff111416), Colour (0xff1c2023), Colour (0xff0b0d0e), Colour (0xff3a4245),
          Colour (0xff6be59b), Colour (0xfff2f5f4), Colour (0xff9aa4a3), Colour (0xff07140d), Colour (0xffffc857) },
        { "Grafito Calido",   Colour (0xff1c1917), Colour (0xff2a2522), Colour (0xff131110), Colour (0xff4d433c),
          Colour (0xffe9a35c), Colour (0xfff7efe7), Colour (0xffb5a598), Colour (0xff1f1207), Colour (0xfff26d5b) },
        { "Claro de Estudio", Colour (0xffe4e8e7), Colour (0xfff6f8f7), Colour (0xffd5dbda), Colour (0xffaab4b3),
          Colour (0xff0f7a55), Colour (0xff15201d), Colour (0xff4f5d59), Colour (0xffffffff), Colour (0xffb45309) },
    };
    return skins[juce::jlimit (0, 2, index)];
}

namespace
{
juce::Font font (float h, bool bold = false, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions (h, bold ? juce::Font::bold : juce::Font::plain))
             .withExtraKerningFactor (tracking);
}

void panel (Graphics& g, Rect r, const Skin& s, float radius = 26.0f)
{
    g.setGradientFill (juce::ColourGradient (s.panel.brighter (0.04f), r.getX(), r.getY(), s.panel, r.getX(), r.getBottom(), false));
    g.fillRoundedRectangle (r, radius);
    g.setColour (s.edge);
    g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.2f);
}

juce::String signedDb (float v, int decimals = 1)
{
    return (v > 0.049f ? "+" : "") + juce::String (std::abs (v) < 0.05f ? 0.0f : v, decimals);
}

juce::String format (const juce::String& id, float v)
{
    if (id == "threshold" || id == "ceiling") return juce::String (v, 1) + " dB";
    if (id == "output" || id == "trim")       return signedDb (v) + " dB";
    if (id == "ratio")   return juce::String (v, 2) + " : 1";
    if (id == "attack")  return juce::String (v, 1) + " ms";
    if (id == "release") return v < 1000.0f ? juce::String (juce::roundToInt (v)) + " ms" : juce::String (v / 1000.0f, 2) + " s";
    if (id == "mix" || id == "link") return juce::String (juce::roundToInt (v)) + " %";
    if (id == "feel")    return (v > 0.5f ? "+" : "") + juce::String (juce::roundToInt (v)) + " %";
    if (id == "knee")    return juce::String (v, 1) + " dB";
    if (id == "schpf")   return juce::String (juce::roundToInt (v)) + " Hz";
    return juce::String (v, 2);
}

struct Look : juce::LookAndFeel_V4
{
    const Skin* s = &skinAt (0);

    void apply (const Skin& skin)
    {
        s = &skin;
        setColour (juce::PopupMenu::backgroundColourId, skin.panel);
        setColour (juce::PopupMenu::textColourId, skin.text);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, skin.accent);
        setColour (juce::PopupMenu::highlightedTextColourId, skin.onAccent);
        setColour (juce::PopupMenu::headerTextColourId, skin.dim);
        setColour (juce::TooltipWindow::backgroundColourId, skin.panel);
        setColour (juce::TooltipWindow::textColourId, skin.text);
        setColour (juce::TooltipWindow::outlineColourId, skin.edge);
    }

    void drawRotarySlider (Graphics& g, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override
    {
        const auto area = Rect ((float) x, (float) y, (float) w, (float) h);
        const float radius = juce::jmin (area.getWidth(), area.getHeight()) * 0.5f - 5.0f;
        const auto c = area.getCentre();
        const float angle = start + pos * (end - start);

        juce::Path back, value;
        back.addCentredArc (c.x, c.y, radius, radius, 0.0f, start, end, true);
        value.addCentredArc (c.x, c.y, radius, radius, 0.0f, start, angle, true);
        const juce::PathStrokeType stroke (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (s->edge);
        g.strokePath (back, stroke);
        g.setColour (s->accent);
        g.strokePath (value, stroke);

        const float body = radius - 9.0f;
        g.setGradientFill (juce::ColourGradient (s->panel.brighter (0.18f), c.x - body, c.y - body,
                                                 s->well, c.x + body, c.y + body, false));
        g.fillEllipse (c.x - body, c.y - body, body * 2, body * 2);
        g.setColour (s->edge);
        g.drawEllipse (c.x - body, c.y - body, body * 2, body * 2, 1.2f);
        g.setColour (s->accent);
        g.drawLine ({ c.getPointOnCircumference (body * 0.35f, angle), c.getPointOnCircumference (body * 0.85f, angle) }, 4.5f);
    }

    void drawLinearSlider (Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider&) override
    {
        const float cx = (float) x + (float) w * 0.5f;
        const Rect track (cx - 10.0f, (float) y - 8.0f, 20.0f, (float) h + 16.0f);
        g.setColour (s->well);
        g.fillRoundedRectangle (track, 10.0f);
        g.setColour (s->edge);
        g.drawRoundedRectangle (track, 10.0f, 1.0f);
        g.setColour (s->accent);
        g.fillRoundedRectangle (Rect (cx - 6.0f, pos, 12.0f, track.getBottom() - pos - 4.0f), 6.0f);
        g.setColour (s->panel);
        g.fillEllipse (cx - 19.0f, pos - 19.0f, 38.0f, 38.0f);
        g.setColour (s->accent);
        g.drawEllipse (cx - 19.0f, pos - 19.0f, 38.0f, 38.0f, 3.5f);
    }

    void drawButtonBackground (Graphics& g, juce::Button& b, const Colour&, bool over, bool down) override
    {
        const auto r = b.getLocalBounds().toFloat().reduced (1.0f);
        auto fill = b.getToggleState() ? s->accent : s->panel.brighter (0.05f);
        if (down) fill = fill.darker (0.15f);
        else if (over) fill = fill.brighter (0.08f);
        g.setColour (fill);
        g.fillRoundedRectangle (r, 10.0f);
        g.setColour (b.getToggleState() ? s->accent : s->edge);
        g.drawRoundedRectangle (r, 10.0f, 1.2f);
    }

    void drawButtonText (Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setColour ((b.getToggleState() ? s->onAccent : s->text).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.35f));
        g.setFont (font (b.getHeight() > 45 ? 22.0f : 19.0f, true));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (4), juce::Justification::centred, 1);
    }
};
} // namespace

//==============================================================================
class CompView : public juce::Component, private juce::Timer
{
public:
    explicit CompView (CompProcessor& p) : proc (p)
    {
        look.apply (skinAt (proc.skin()));
        setLookAndFeel (&look);
        setSize (CompEditor::baseW, CompEditor::baseH);

        addSlider (threshold, "threshold", true,  { 160, 297, 80, 500 }, "Umbral");
        addSlider (output,    "output",    true,  { 1330, 297, 80, 500 }, "Ganancia de compensacion");
        addSlider (attack,    "attack",    false, { 397, 650, 140, 140 }, "Tiempo de ataque");
        addSlider (release,   "release",   false, { 703, 650, 140, 140 }, "Tiempo de liberacion");
        addSlider (mix,       "mix",       false, { 1029, 615, 112, 112 }, "Mezcla paralela");
        addSlider (trim,      "trim",      false, { 1029, 803, 112, 112 }, "Nivel final antes del limitador");
        addSlider (knee,      "knee",      false, { 75, 1040, 100, 100 }, "Ancho de la rodilla");
        addSlider (feel,      "feel",      false, { 230, 1040, 100, 100 }, "Sensacion: negativo aprieta los transitorios, positivo conserva la pegada");
        addSlider (link,      "link",      false, { 385, 1040, 100, 100 }, "Enlace estereo del detector");
        addSlider (hpf,       "schpf",     false, { 540, 1040, 100, 100 }, "Filtro paso alto del detector");
        addSlider (ceiling,   "ceiling",   false, { 1345, 1040, 100, 100 }, "Techo del limitador (pico de muestra)");

        // El ratio es un deslizador horizontal invisible con flechas
        addSlider (ratio, "ratio", false, { 665, 230, 208, 50 }, "Arrastra para cambiar el ratio; doble clic restaura");
        ratio.setSliderStyle (juce::Slider::LinearBar);
        ratio.setAlpha (0.0f);

        addButton (ratioDown, "<", { 618, 232, 44, 46 }, [this] { nudge ("ratio", -0.5f); });
        addButton (ratioUp,   ">", { 874, 232, 44, 46 }, [this] { nudge ("ratio", 0.5f); });

        const char* modeNames[] = { "SMOOTH", "ELECTRO", "WARM" };
        for (int i = 0; i < 3; ++i)
            addButton (modes[i], modeNames[i], { 402 + i * 184, 866, 164, 52 }, [this, i]
            {
                // Pulsar el modo activo vuelve a la ruta limpia
                setValue ("mode", value ("mode") == (float) (i + 1) ? 0.0f : (float) (i + 1));
            });

        addButton (autoRel,  "AUTO RELEASE", { 700, 1035, 180, 46 }, [this] { flip ("autorelease"); });
        addButton (detector, "PEAK",         { 700, 1095, 180, 46 }, [this] { flip ("detector"); });
        addButton (curve,    "COMPRESS",     { 895, 1035, 180, 46 }, [this] { flip ("curve"); });
        addButton (limiter,  "LIMITER",      { 1130, 1035, 160, 46 }, [this] { flip ("limiter"); });

        addButton (power,    "ON",      { 34, 14, 64, 46 },   [this] { flip ("bypass"); });
        addButton (presetsB, "Presets", { 152, 14, 186, 46 }, [this] { presetMenu(); });
        addButton (undoB,    "Undo",    { 366, 14, 80, 46 },  [this] { proc.history.undo(); });
        addButton (redoB,    "Redo",    { 450, 14, 80, 46 },  [this] { proc.history.redo(); });
        addButton (prevB,    "<",       { 562, 14, 46, 46 },  [this] { step (-1); });
        addButton (nameB,    "",        { 614, 14, 356, 46 }, [this] { presetMenu(); });
        addButton (nextB,    ">",       { 976, 14, 46, 46 },  [this] { step (1); });
        addButton (aB,       "A",       { 1060, 14, 58, 46 }, [this] { proc.selectSlot (0); });
        addButton (bB,       "B",       { 1122, 14, 58, 46 }, [this] { proc.selectSlot (1); });
        addButton (setupB,   "Setup",   { 1222, 14, 120, 46 }, [this] { setupMenu(); });
        addButton (saveB,    "Save",    { 1362, 14, 94, 46 }, [this] { chooseFile (true); });

        timerCallback();
        startTimerHz (30);
    }

    ~CompView() override { setLookAndFeel (nullptr); }

    void paint (Graphics& g) override
    {
        const auto& s = *look.s;
        g.fillAll (s.bg);
        g.setColour (s.panel);
        g.fillRect (0, 0, getWidth(), 74);
        g.setColour (s.edge);
        g.fillRect (0, 74, getWidth(), 1);

        g.setFont (font (54.0f, true, 0.12f));
        g.setColour (s.text);
        g.drawText ("HEBERIX", 460, 100, 370, 62, juce::Justification::centredRight);
        g.setColour (s.accent);
        g.drawText ("COMP", 854, 100, 260, 62, juce::Justification::centredLeft);
        g.fillRect (390, 130, 80, 2);
        g.fillRect (1070, 130, 80, 2);

        panel (g, { 55, 170, 260, 800 }, s);
        panel (g, { 344, 182, 848, 790 }, s, 40.0f);
        panel (g, { 1222, 170, 260, 800 }, s);
        panel (g, { 55, 990, 1427, 185 }, s);

        auto title = [&] (const juce::String& t, int x, int y, int w, float h = 22.0f)
        {
            g.setColour (s.text);
            g.setFont (font (h, true, 0.12f));
            g.drawText (t, x, y, w, 30, juce::Justification::centred);
        };
        auto label = [&] (const juce::String& t, int x, int y, int w, float h, Colour c,
                          juce::Justification j = juce::Justification::centred)
        {
            g.setColour (c);
            g.setFont (font (h));
            g.drawText (t, x, y, w, 30, j);
        };

        // Faders laterales con escala
        title ("THRESHOLD", 55, 195, 260);
        title ("OUTPUT GAIN", 1222, 195, 260);
        g.setColour (s.text);
        g.setFont (font (36.0f, true));
        g.drawText (format ("threshold", value ("threshold")), 55, 232, 260, 44, juce::Justification::centred);
        g.drawText (format ("output", value ("output")), 1222, 232, 260, 44, juce::Justification::centred);

        auto scale = [&] (juce::Slider& sl, int x, std::initializer_list<int> marks)
        {
            for (int m : marks)
            {
                const float y = (float) sl.getY() + sl.getPositionOfValue (m);
                label ((m > 0 ? "+" : "") + juce::String (m), x, (int) y - 15, 46, 18.0f, s.dim, juce::Justification::centredRight);
                g.fillRect ((float) x + 54.0f, y, 14.0f, 1.5f);
            }
        };
        scale (threshold, 85, { 0, -6, -12, -18, -24, -30, -36, -42, -48, -54, -60 });
        scale (output, 1255, { 18, 12, 6, 0, -6, -12, -18 });

        levelBar (g, { 262, 289, 12, 516 }, inDb);
        levelBar (g, { 1437, 289, 12, 516 }, outDb);

        auto readout = [&] (const char* name, int x, float db)
        {
            panel (g, { (float) x, 845, 196, 88 }, s, 16.0f);
            label (name, x, 850, 196, 18.0f, s.dim);
            g.setColour (db > -0.05f ? s.warn : s.text);
            g.setFont (font (30.0f, true));
            g.drawText (db <= -99.0f ? juce::String ("-inf dB") : signedDb (db) + " dB", x, 882, 196, 38, juce::Justification::centred);
        };
        readout ("INPUT", 87, inDb);
        readout ("OUTPUT", 1254, outDb);

        // Ratio
        title ("RATIO", 344, 192, 848);
        g.setColour (s.accent);
        g.drawRoundedRectangle (612, 228, 312, 54, 27.0f, 2.0f);
        g.setColour (s.text);
        g.setFont (font (34.0f, true));
        g.drawText (format ("ratio", value ("ratio")), 665, 232, 208, 46, juce::Justification::centred);

        paintReduction (g);

        title ("ATTACK", 370, 615, 270);
        title ("RELEASE", 676, 615, 270);
        title ("MIX", 1029, 583, 112, 20.0f);
        title ("TRIM", 1029, 771, 112, 20.0f);
        g.setColour (s.text);
        g.setFont (font (26.0f, true));
        g.drawText (format ("attack", value ("attack")), 540, 700, 112, 40, juce::Justification::centredLeft);
        g.drawText (format ("release", value ("release")) + (value ("autorelease") > 0.5f ? " (A)" : ""),
                    846, 700, 130, 40, juce::Justification::centredLeft);
        label ("0.1", 375, 778, 60, 17.0f, s.dim);
        label ("100", 505, 778, 60, 17.0f, s.dim);
        label ("10", 680, 778, 60, 17.0f, s.dim);
        label ("2.00 s", 812, 778, 70, 17.0f, s.dim);
        label (format ("mix", value ("mix")), 1009, 726, 152, 20.0f, s.text);
        label (format ("trim", value ("trim")), 1009, 914, 152, 20.0f, s.text);
        g.setColour (s.edge);
        g.fillRect (660, 615, 1, 180);
        g.fillRect (990, 600, 1, 340);
        g.fillRect (1005, 760, 170, 1);
        g.drawRoundedRectangle (378, 846, 576, 92, 24.0f, 1.2f);

        // Franja avanzada
        const std::pair<const char*, const char*> advanced[] = { { "KNEE", "knee" }, { "FEEL", "feel" },
                                                                 { "LINK", "link" }, { "SC HPF", "schpf" } };
        for (int i = 0; i < 4; ++i)
        {
            title (advanced[i].first, 65 + i * 155, 1005, 120, 18.0f);
            label (format (advanced[i].second, value (advanced[i].second)), 65 + i * 155, 1140, 120, 18.0f, s.text);
        }
        title ("CEILING", 1335, 1005, 120, 18.0f);
        label (format ("ceiling", value ("ceiling")), 1335, 1140, 120, 18.0f, s.text);

        // Indicador de actividad del limitador
        const bool active = limDb > 0.05f;
        g.setColour (active ? s.warn : s.well);
        g.fillEllipse (1140, 1108, 20, 20);
        g.setColour (s.edge);
        g.drawEllipse (1140, 1108, 20, 20, 1.2f);
        label (active ? "-" + juce::String (limDb, 1) + " dB" : juce::String ("LIMIT"), 1168, 1103, 120, 20.0f,
               active ? s.text : s.dim, juce::Justification::centredLeft);
    }

private:
    struct Control { juce::Slider* slider; std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment; };

    float value (const char* id) const { return proc.apvts.getRawParameterValue (id)->load(); }

    void setValue (const char* id, float v)
    {
        auto* p = proc.apvts.getParameter (id);
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (v));
        p->endChangeGesture();
    }
    void flip (const char* id)              { setValue (id, value (id) > 0.5f ? 0.0f : 1.0f); }
    void nudge (const char* id, float d)    { setValue (id, value (id) + d); }

    void addSlider (juce::Slider& sl, const char* id, bool vertical, juce::Rectangle<int> bounds, const juce::String& tip)
    {
        sl.setSliderStyle (vertical ? juce::Slider::LinearVertical : juce::Slider::RotaryHorizontalVerticalDrag);
        sl.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        sl.setTooltip (tip);
        sl.setTitle (id);
        sl.setBounds (bounds);
        addAndMakeVisible (sl);
        controls.push_back ({ &sl, std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, sl) });
        auto* p = proc.apvts.getParameter (id);
        sl.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    }

    void addButton (juce::TextButton& b, const juce::String& text, juce::Rectangle<int> bounds, std::function<void()> action)
    {
        b.setButtonText (text);
        b.setBounds (bounds);
        b.onClick = std::move (action);
        addAndMakeVisible (b);
    }

    void step (int delta)
    {
        const int n = CompProcessor::presetNames().size();
        const int i = proc.presetIndex();
        proc.loadPreset (i < 0 ? 0 : (i + delta + n) % n);
    }

    juce::PopupMenu::Options menuOptions (juce::Component& target)
    {
        return juce::PopupMenu::Options().withTargetComponent (target).withParentComponent (getParentComponent());
    }

    void presetMenu()
    {
        juce::PopupMenu m;
        const auto names = CompProcessor::presetNames();
        for (int i = 0; i < names.size(); ++i) m.addItem (i + 1, names[i], true, names[i] == proc.presetName());
        m.addSeparator();
        m.addItem (100, "Cargar preset desde archivo...");
        juce::Component::SafePointer<CompView> safe (this);
        m.showMenuAsync (menuOptions (nameB), [safe] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r == 100) safe->chooseFile (false);
            else safe->proc.loadPreset (r - 1);
        });
    }

    void setupMenu()
    {
        juce::PopupMenu m;
        m.addSectionHeader ("Skin");
        for (int i = 0; i < 3; ++i) m.addItem (i + 1, skinAt (i).name, true, i == proc.skin());
        m.addSectionHeader ("Tamano de la interfaz");
        const int sizes[] = { 55, 65, 80, 100 };
        for (int i = 0; i < 4; ++i) m.addItem (10 + i, juce::String (sizes[i]) + " %");
        juce::Component::SafePointer<CompView> safe (this);
        m.showMenuAsync (menuOptions (setupB), [safe] (int r)
        {
            if (safe == nullptr || r == 0) return;
            if (r <= 3) { safe->proc.setSkin (r - 1); safe->timerCallback(); return; }
            constexpr float factors[] = { 0.55f, 0.65f, 0.8f, 1.0f };
            const float f = factors[r - 10];
            if (auto* editor = safe->getParentComponent())
                editor->setSize (juce::roundToInt (CompEditor::baseW * f), juce::roundToInt (CompEditor::baseH * f));
        });
    }

    void chooseFile (bool saving)
    {
        chooser = std::make_unique<juce::FileChooser> (saving ? "Guardar preset" : "Cargar preset",
                      juce::File::getSpecialLocation (juce::File::userDocumentsDirectory), "*.hbcomp");
        const int browserFlags = juce::FileBrowserComponent::canSelectFiles
                        | (saving ? juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::warnAboutOverwriting
                                  : juce::FileBrowserComponent::openMode);
        juce::Component::SafePointer<CompView> safe (this);
        chooser->launchAsync (browserFlags, [safe, saving] (const juce::FileChooser& fc)
        {
            const auto file = fc.getResult();
            if (safe == nullptr || file == juce::File()) return;
            const bool ok = saving ? safe->proc.savePresetFile (file.withFileExtension ("hbcomp"))
                                   : safe->proc.loadPresetFile (file);
            if (! ok)
                juce::AlertWindow::showAsync (juce::MessageBoxOptions().withTitle ("HEBERIX COMP")
                    .withMessage ("No se pudo leer o escribir el preset.").withButton (juce::String ("Aceptar"), 1)
                    .withAssociatedComponent (safe.getComponent()), nullptr);
        });
    }

    void levelBar (Graphics& g, Rect r, float db)
    {
        const auto& s = *look.s;
        g.setColour (s.well);
        g.fillRoundedRectangle (r, 5.0f);
        const float n = juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        g.setColour (db > -0.05f ? s.warn : s.accent);
        g.fillRoundedRectangle (r.withTop (r.getBottom() - r.getHeight() * n), 5.0f);
    }

    void paintReduction (Graphics& g)
    {
        const auto& s = *look.s;
        const Rect outer (368, 305, 800, 256);
        g.setColour (s.accent.withAlpha (0.55f));
        g.drawRoundedRectangle (outer, 52.0f, 2.0f);
        g.setColour (s.well);
        g.fillRoundedRectangle ({ 395, 360, 745, 188 }, 30.0f);

        const bool expanding = value ("curve") > 0.5f;
        const float amount = expanding ? boostDb : redDb;
        g.setColour (s.dim);
        g.setFont (font (22.0f, true, 0.18f));
        g.drawText (expanding ? "UPWARD EXPANSION" : "GAIN REDUCTION", 368, 318, 800, 30, juce::Justification::centred);
        g.setColour (s.text);
        g.setFont (font (44.0f, true));
        g.drawText ((amount < 0.05f ? juce::String ("0.0") : (expanding ? "+" : "-") + juce::String (amount, 1)) + " dB",
                    368, 372, 800, 54, juce::Justification::centred);

        const float x0 = 405.0f, width = 720.0f;
        constexpr int segments = 30;
        const float sw = width / segments;
        for (int i = 0; i < segments; ++i)
        {
            const float level = 18.0f * (float) i / segments;
            g.setColour (amount > level + 0.05f ? s.accent : s.edge.withAlpha (0.45f));
            g.fillRect (x0 + (float) i * sw, 438.0f, sw - 5.0f, 52.0f);
        }
        g.setColour (s.warn);
        if (holdDb > 0.05f) g.fillRect (x0 + width * juce::jmin (holdDb, 18.0f) / 18.0f - 1.5f, 432.0f, 3.0f, 64.0f);
        g.setColour (s.dim);
        g.setFont (font (20.0f));
        for (int db = 0; db <= 18; db += 3)
            g.drawText (juce::String (db == 0 ? 0 : (expanding ? db : -db)), (int) (x0 + width * (float) db / 18.0f) - 25,
                        502, 50, 26, juce::Justification::centred);
    }

    void timerCallback() override
    {
        auto fall = [] (float& shown, float now, float perTick) { shown = now > shown ? now : juce::jmax (now, shown - perTick); };
        auto toDb = [] (float g) { return juce::Decibels::gainToDecibels (g, -100.0f); };
        fall (inDb,  toDb (proc.meterIn.exchange (0.0f)), 1.2f);
        fall (outDb, toDb (proc.meterOut.exchange (0.0f)), 1.2f);
        fall (redDb,   proc.meterReduction.exchange (0.0f), 1.0f);
        fall (boostDb, proc.meterBoost.exchange (0.0f), 1.0f);
        fall (limDb,   proc.meterLimiter.exchange (0.0f), 0.6f);

        const float current = value ("curve") > 0.5f ? boostDb : redDb;
        if (current >= holdDb) { holdDb = current; holdTicks = 36; }
        else if (--holdTicks < 0) holdDb = juce::jmax (current, holdDb - 0.5f);

        if (look.s != &skinAt (proc.skin())) { look.apply (skinAt (proc.skin())); sendLookAndFeelChange(); }

        const int mode = juce::roundToInt (value ("mode"));
        for (int i = 0; i < 3; ++i) modes[i].setToggleState (mode == i + 1, juce::dontSendNotification);
        auto toggle = [] (juce::TextButton& b, bool on) { b.setToggleState (on, juce::dontSendNotification); };
        toggle (autoRel, value ("autorelease") > 0.5f);
        toggle (limiter, value ("limiter") > 0.5f);
        toggle (curve, value ("curve") > 0.5f);
        toggle (power, value ("bypass") < 0.5f);
        toggle (aB, proc.currentSlot() == 0);
        toggle (bB, proc.currentSlot() == 1);
        power.setButtonText (value ("bypass") < 0.5f ? "ON" : "OFF");
        detector.setButtonText (value ("detector") > 0.5f ? "RMS" : "PEAK");
        curve.setButtonText (value ("curve") > 0.5f ? "UP EXPAND" : "COMPRESS");
        nameB.setButtonText (proc.presetName());
        undoB.setEnabled (proc.history.canUndo());
        redoB.setEnabled (proc.history.canRedo());
        repaint();
    }

    CompProcessor& proc;
    Look look;
    juce::Slider threshold, output, attack, release, mix, trim, knee, feel, link, hpf, ceiling, ratio;
    juce::TextButton modes[3], ratioDown, ratioUp, autoRel, detector, curve, limiter,
                     power, presetsB, undoB, redoB, prevB, nameB, nextB, aB, bB, setupB, saveB;
    std::vector<Control> controls;
    std::unique_ptr<juce::FileChooser> chooser;
    float inDb = -100, outDb = -100, redDb = 0, boostDb = 0, limDb = 0, holdDb = 0;
    int holdTicks = 0;
};

//==============================================================================
CompEditor::CompEditor (CompProcessor& p) : AudioProcessorEditor (p), processor (p)
{
    const float scale = p.uiScale.load();
    view = std::make_unique<CompView> (p);
    addAndMakeVisible (*view);
    setResizable (true, true);
    setResizeLimits (baseW / 2, baseH / 2, baseW * 5 / 4, baseH * 5 / 4);
    getConstrainer()->setFixedAspectRatio ((double) baseW / baseH);
    setSize (juce::roundToInt (baseW * scale), juce::roundToInt (baseH * scale));
}

CompEditor::~CompEditor() = default;

void CompEditor::resized()
{
    if (view == nullptr) return;
    const float scale = (float) getWidth() / baseW;
    view->setTransform (juce::AffineTransform::scale (scale));
    processor.uiScale = scale;
}
