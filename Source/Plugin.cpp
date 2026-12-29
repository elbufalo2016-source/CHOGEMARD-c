#include <juce_audio_utils/juce_audio_utils.h>
#include <juce_dsp/juce_dsp.h>
using namespace juce;
static String U(const char* s) { return String::fromUTF8(s); }

static const char* bandNames[] = {"Low Shelf","Low Mid","Mid","High Mid","High Shelf"};
static const uint32 bandCol[] = {0xffffc83d,0xffa66bff,0xff27d3ff,0xff45e68a,0xffff4fc3};
static const float defF[] = {80,250,1000,4500,12000};

// ---------- 300 presets: 18 categorias x estilos ----------
struct Cat { const char* name; float hpf, f[5], g[5]; };
static const Cat cats[18] = {
 {"Voz masculina",80,{120,300,1500,3500,11000},{-1,-3,1,2.5f,2}},
 {"Voz femenina",100,{180,400,1800,4500,12000},{-1,-2,.5f,2,2.5f}},
 {"Bachata",90,{150,350,2000,4000,12000},{-1,-2.5f,1,2.5f,2}},
 {"Reguetón",90,{120,300,1500,5000,12000},{0,-3,1,3,2.5f}},
 {"Trap",80,{100,350,1800,5000,13000},{1,-3,0,2.5f,3}},
 {"Hip Hop",60,{100,300,1200,3500,10000},{2,-2,0,2,1}},
 {"Rap",85,{120,350,1600,4000,11000},{0,-3,1.5f,3,1.5f}},
 {"Pop",80,{110,300,1500,5000,12000},{.5f,-2,.5f,2,3}},
 {"R&B",70,{130,300,1200,4000,13000},{1,-1.5f,0,1,2.5f}},
 {"Dance y EDM",30,{80,300,1000,4000,11000},{3,-2,-1,1.5f,3}},
 {"Bajo",30,{80,250,800,2500,8000},{3,-3,1,1,-2}},
 {"Kick",30,{60,350,1000,3500,9000},{4,-5,-1,3,0}},
 {"Snare",90,{200,450,1500,5000,10000},{2,-3,0,3,2}},
 {"Hi-Hat",300,{400,800,3000,7000,12000},{-4,-2,0,1.5f,3}},
 {"Percusiones",60,{100,400,1500,5000,11000},{1,-2,0,2,2}},
 {"Guitarras",90,{150,350,1200,3000,10000},{-1,-2,1,2,1.5f}},
 {"Piano",40,{100,300,1000,3500,10000},{0,-1.5f,0,1.5f,1.5f}},
 {"Masterización",25,{80,250,1000,3500,12000},{1,-1,0,.5f,1}}};

struct Style { const char* name; float d[5]; };
static const Style styles[17] = {
 {"Natural",{0,0,0,0,0}},{"Clara",{0,-1.5f,0,1,.5f}},{"Presencia",{0,0,1,1.5f,0}},
 {"Brillo",{0,0,0,.5f,2}},{"Cálido",{1.5f,.5f,0,-1,-.5f}},{"Aire",{0,0,0,0,2.5f}},
 {"Pegada",{1.5f,-1,.5f,1,0}},{"Suave",{0,0,-.5f,-1.5f,-1}},{"Moderno",{.5f,-1.5f,0,1,1.5f}},
 {"Vintage",{1,1,.5f,-1,-2}},{"Radio",{-4,0,2,1,-2}},{"Profundo",{3,0,-.5f,0,0}},
 {"Nítido",{-1,-2,0,2,1}},{"Cuerpo",{1,1.5f,0,0,0}},{"Vivo",{.5f,-1,1,1,1}},
 {"Estudio",{0,-1,0,.5f,1}},{"Club",{2.5f,-1.5f,-.5f,.5f,1.5f}}};

struct Preset { String name; int cat, style; };
static std::vector<Preset> makePresets() {
    std::vector<Preset> v;
    for (int c = 0; c < 18; ++c)
        for (int s = 0; s < (c < 12 ? 17 : 16); ++s)   // 12*17 + 6*16 = 300
            v.push_back({U(cats[c].name) + " - " + U(styles[s].name), c, s});
    return v;
}

// ---------- DSP ----------
using AC = dsp::IIR::ArrayCoefficients<float>;
using Coef = dsp::IIR::Coefficients<float>;

struct Ring {
    std::array<std::atomic<float>, 2048> d{}; std::atomic<int> w{0};
    void push(float x) { int i = w.load(); d[(size_t) i] = x; w = (i + 1) & 2047; }
};

class Proc : public AudioProcessor {
public:
    UndoManager undo;
    AudioProcessorValueTreeState apvts;
    Ring pre, post; std::atomic<float> inPk{0}, outPk{0};
    dsp::ProcessorDuplicator<dsp::IIR::Filter<float>, Coef> filt[7];
    dsp::Gain<float> inG, outG; dsp::DryWetMixer<float> mixer;
    double sr = 44100;

    static AudioProcessorValueTreeState::ParameterLayout layout() {
        AudioProcessorValueTreeState::ParameterLayout l;
        auto add = [&l](String id, String n, float lo, float hi, float def, float mid = 0) {
            NormalisableRange<float> r(lo, hi);
            if (mid > 0) r.setSkewForCentre(mid);
            l.add(std::make_unique<AudioParameterFloat>(ParameterID{id, 1}, n, r, def));
        };
        for (int i = 0; i < 5; ++i) {
            String s(i), n(bandNames[i]);
            add("f" + s, n + " Freq", 20, 20000, defF[i], 1000);
            add("g" + s, n + " Gain", -18, 18, 0);
            add("q" + s, n + " Q", .2f, 8, .8f, 1);
        }
        add("hpf", "High Pass", 20, 1000, 20, 120);
        add("lpf", "Low Pass", 1000, 20000, 20000, 6000);
        add("in", "Input", -24, 24, 0); add("out", "Output", -24, 24, 0);
        add("mix", "Mix", 0, 100, 100);
        l.add(std::make_unique<AudioParameterBool>(ParameterID{"bypass", 1}, "Bypass", false));
        return l;
    }
    Proc() : AudioProcessor(BusesProperties().withInput("In", AudioChannelSet::stereo())
                                             .withOutput("Out", AudioChannelSet::stereo())),
             apvts(*this, &undo, "CHOGEMARD", layout()) {}

    float val(const String& id) const { return apvts.getRawParameterValue(id)->load(); }
    void set(const String& id, float v) {
        auto* p = apvts.getParameter(id);
        p->setValueNotifyingHost(p->convertTo0to1(v));
    }
    // 0-4 bandas, 5 high pass, 6 low pass
    std::array<float, 6> coeffs(int i) const {
        if (i == 5) return AC::makeHighPass(sr, val("hpf"), .707f);
        if (i == 6) return AC::makeLowPass(sr, val("lpf"), .707f);
        String s(i);
        float f = val("f" + s), q = val("q" + s), g = Decibels::decibelsToGain(val("g" + s));
        if (i == 0) return AC::makeLowShelf(sr, f, q, g);
        if (i == 4) return AC::makeHighShelf(sr, f, q, g);
        return AC::makePeakFilter(sr, f, q, g);
    }
    bool active(int i) const { return i < 5 || (i == 5 ? val("hpf") > 20.5f : val("lpf") < 19990); }

    void load(const Preset& p) {
        auto& c = cats[p.cat];
        set("hpf", c.hpf); set("lpf", 20000);
        for (int i = 0; i < 5; ++i) {
            set("f" + String(i), c.f[i]); set("q" + String(i), .8f);
            set("g" + String(i), c.g[i] + styles[p.style].d[i]);
        }
    }
    void reset_all() { for (auto* p : getParameters()) p->setValueNotifyingHost(p->getDefaultValue()); }

    void prepareToPlay(double rate, int block) override {
        sr = rate;
        dsp::ProcessSpec spec{rate, (uint32) block, 2};
        for (int i = 0; i < 7; ++i) { *filt[i].state = coeffs(i); filt[i].prepare(spec); }
        inG.prepare(spec); outG.prepare(spec); mixer.prepare(spec);
        inG.setRampDurationSeconds(.02); outG.setRampDurationSeconds(.02);
    }
    void releaseResources() override {}
    bool isBusesLayoutSupported(const BusesLayout& l) const override {
        return l.getMainInputChannelSet() == AudioChannelSet::stereo()
            && l.getMainOutputChannelSet() == AudioChannelSet::stereo();
    }
    void processBlock(AudioBuffer<float>& b, MidiBuffer&) override {
        ScopedNoDenormals nd;
        const int n = b.getNumSamples();
        auto mono = [&](int i) { return .5f * (b.getSample(0, i) + b.getSample(1, i)); };
        inPk = b.getMagnitude(0, n);
        for (int i = 0; i < n; ++i) pre.push(mono(i));
        if (val("bypass") < .5f) {
            dsp::AudioBlock<float> block(b);
            dsp::ProcessContextReplacing<float> ctx(block);
            mixer.setWetMixProportion(val("mix") / 100.f);
            mixer.pushDrySamples(block);
            inG.setGainDecibels(val("in")); inG.process(ctx);
            for (int i = 0; i < 7; ++i)
                if (active(i)) { *filt[i].state = coeffs(i); filt[i].process(ctx); }
            outG.setGainDecibels(val("out")); outG.process(ctx);
            mixer.mixWetSamples(block);
        }
        outPk = b.getMagnitude(0, n);
        for (int i = 0; i < n; ++i) post.push(mono(i));
    }
    AudioProcessorParameter* getBypassParameter() const override { return apvts.getParameter("bypass"); }
    const String getName() const override { return "CHOGEMARD PREMIUM EQUALIZER"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram(int) override {}
    const String getProgramName(int) override { return {}; }
    void changeProgramName(int, const String&) override {}
    bool hasEditor() const override { return true; }
    AudioProcessorEditor* createEditor() override;
    void getStateInformation(MemoryBlock& m) override {
        if (auto x = apvts.copyState().createXml()) copyXmlToBinary(*x, m);
    }
    void setStateInformation(const void* d, int size) override {
        if (auto x = getXmlFromBinary(d, size)) apvts.replaceState(ValueTree::fromXml(*x));
    }
};

// ---------- Interfaz ----------
struct Look : LookAndFeel_V4 {
    Look() {
        setColour(TextButton::buttonColourId, Colour(0xff171a2b));
        setColour(TextButton::buttonOnColourId, Colour(0xff2457ff));
        setColour(ListBox::backgroundColourId, Colour(0xff0d0f1b));
        setColour(ComboBox::backgroundColourId, Colour(0xff171a2b));
        setColour(TextEditor::backgroundColourId, Colour(0xff171a2b));
        setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
    }
    void drawRotarySlider(Graphics& g, int x, int y, int w, int h, float pos,
                          float a0, float a1, Slider& s) override {
        auto r = Rectangle<int>(x, y, w, h).toFloat().reduced(5);
        float rad = jmin(r.getWidth(), r.getHeight()) / 2;
        auto c = r.getCentre(); float a = a0 + pos * (a1 - a0);
        Path bg, fg;
        bg.addCentredArc(c.x, c.y, rad, rad, 0, a0, a1, true);
        fg.addCentredArc(c.x, c.y, rad, rad, 0, a0, a, true);
        g.setColour(Colour(0xff292d45)); g.strokePath(bg, PathStrokeType(3));
        g.setColour(s.findColour(Slider::rotarySliderFillColourId)); g.strokePath(fg, PathStrokeType(3));
        g.setColour(Colour(0xff1c2034)); g.fillEllipse(Rectangle<float>(rad * 1.5f, rad * 1.5f).withCentre(c));
        g.setColour(Colours::white);
        g.drawLine({c.getPointOnCircumference(rad * .3f, a), c.getPointOnCircumference(rad * .65f, a)}, 2.5f);
    }
};

struct Canvas : Component, ListBoxModel, Timer {
    Proc& p;
    std::vector<Preset> presets = makePresets();
    std::vector<int> shown;
    OwnedArray<Slider> knobs;
    OwnedArray<AudioProcessorValueTreeState::SliderAttachment> att;
    TextButton save{"Guardar"}, open{"Cargar"}, reset{"Reset"}, undoB{"Undo"}, redo{"Redo"}, bypass{"Bypass"};
    std::unique_ptr<AudioProcessorValueTreeState::ButtonAttachment> bypassAtt;
    TextEditor search; ComboBox category; ListBox list{"presets", this};
    std::unique_ptr<FileChooser> chooser;
    std::unique_ptr<PropertiesFile> prefs;
    dsp::FFT fft{11};
    dsp::WindowingFunction<float> window{2048, dsp::WindowingFunction<float>::hann};
    std::array<float, 4096> specPre{}, specPost{};
    Rectangle<float> graph{24, 90, 1090, 340};
    int drag = -1; float meterIn = 0, meterOut = 0;

    Canvas(Proc& pr) : p(pr) {
        PropertiesFile::Options o;
        o.applicationName = "Chogemard"; o.filenameSuffix = ".settings";
        o.osxLibrarySubFolder = "Application Support";
        prefs = std::make_unique<PropertiesFile>(o);

        for (int i = 0; i < 5; ++i)
            for (auto id : {"f", "g", "q"}) knob(id + String(i), Colour(bandCol[i]));
        for (auto id : {"hpf", "lpf", "in", "out", "mix"}) knob(id, Colour(0xff5b8cff));

        for (auto* b : {&save, &open, &reset, &undoB, &redo, &bypass}) addAndMakeVisible(b);
        for (int i = 0; i < 6; ++i)
            std::array<TextButton*, 6>{&save, &open, &reset, &undoB, &redo, &bypass}[(size_t) i]
                ->setBounds(660 + i * 87, 24, 80, 34);
        bypass.setClickingTogglesState(true);
        bypassAtt = std::make_unique<AudioProcessorValueTreeState::ButtonAttachment>(p.apvts, "bypass", bypass);
        reset.onClick = [this] { p.undo.beginNewTransaction(); p.reset_all(); };
        undoB.onClick = [this] { p.undo.undo(); };
        redo.onClick = [this] { p.undo.redo(); };
        save.onClick = [this] { file(true); };
        open.onClick = [this] { file(false); };

        addAndMakeVisible(search); addAndMakeVisible(category); addAndMakeVisible(list);
        search.setBounds(24, 600, 220, 30); category.setBounds(24, 638, 220, 30);
        list.setBounds(256, 600, 470, 140); list.setRowHeight(28);
        search.setTextToShowWhenEmpty("Buscar preset", Colours::grey);
        category.addItem("Todas las categorias", 1); category.addItem("Favoritos", 2);
        for (int i = 0; i < 18; ++i) category.addItem(U(cats[i].name), i + 3);
        category.setSelectedId(1, dontSendNotification);
        search.onTextChange = [this] { filter(); };
        category.onChange = [this] { filter(); };
        filter(); setSize(1200, 760); startTimerHz(30);
    }
    void knob(const String& id, Colour c) {
        auto* s = knobs.add(new Slider(Slider::RotaryHorizontalVerticalDrag, Slider::TextBoxBelow));
        s->setColour(Slider::rotarySliderFillColourId, c);
        addAndMakeVisible(s);
        att.add(new AudioProcessorValueTreeState::SliderAttachment(p.apvts, id, *s));
        s->setNumDecimalPlacesToDisplay(id[0] == 'q' || id[0] == 'g' ? 1 : 0);
        s->updateText();
        int k = knobs.size() - 1;
        if (k < 15) s->setBounds(28 + (k / 3) * 222 + (k % 3) * 68, 472, 68, 90);
        else if (k < 17) s->setBounds(742 + (k - 15) * 90, 622, 80, 96);
        else s->setBounds(928 + (k - 17) * 84, 622, 80, 96);
    }
    void file(bool saving) {
        chooser = std::make_unique<FileChooser>("Preset CHOGEMARD",
            File::getSpecialLocation(File::userDocumentsDirectory), "*.chog");
        int flags = saving ? FileBrowserComponent::saveMode | FileBrowserComponent::warnAboutOverwriting
                           : FileBrowserComponent::openMode;
        chooser->launchAsync(flags | FileBrowserComponent::canSelectFiles, [this, saving](const FileChooser& fc) {
            auto f = fc.getResult();
            if (f == File()) return;
            if (saving) {
                if (auto x = p.apvts.copyState().createXml()) x->writeTo(f.withFileExtension("chog"));
            } else if (auto x = parseXML(f)) {
                if (x->hasTagName("CHOGEMARD")) p.apvts.replaceState(ValueTree::fromXml(*x));
            }
        });
    }
    bool fav(int i) const { return prefs->getBoolValue("fav" + String(i)); }
    void filter() {
        shown.clear(); int c = category.getSelectedId();
        for (int i = 0; i < (int) presets.size(); ++i)
            if ((c == 1 || (c == 2 && fav(i)) || presets[(size_t) i].cat == c - 3)
                && presets[(size_t) i].name.containsIgnoreCase(search.getText()))
                shown.push_back(i);
        list.updateContent(); list.repaint();
    }
    int getNumRows() override { return (int) shown.size(); }
    void paintListBoxItem(int row, Graphics& g, int w, int h, bool sel) override {
        if (row >= (int) shown.size()) return;
        int i = shown[(size_t) row];
        if (sel) g.fillAll(Colour(0xff2457ff));
        g.setFont(FontOptions(16.f));
        g.setColour(fav(i) ? Colour(0xffffc83d) : Colours::grey);
        g.drawText(U(fav(i) ? "★" : "☆"), 6, 0, 24, h, Justification::centred);
        g.setColour(Colours::white);
        g.drawText(presets[(size_t) i].name, 38, 0, w - 40, h, Justification::centredLeft);
    }
    void listBoxItemClicked(int row, const MouseEvent& e) override {
        int i = shown[(size_t) row];
        if (e.x < 34) { prefs->setValue("fav" + String(i), !fav(i)); prefs->saveIfNeeded(); filter(); }
        else { p.undo.beginNewTransaction(); p.load(presets[(size_t) i]); }
    }

    float xOf(float f) const { return graph.getX() + graph.getWidth() * std::log(f / 20) / std::log(1000.f); }
    float fOf(float x) const { return 20 * std::pow(1000.f, (x - graph.getX()) / graph.getWidth()); }
    float yOf(float db) const { return graph.getCentreY() - db / 18 * graph.getHeight() / 2; }
    Point<float> node(int i) const { return {xOf(p.val("f" + String(i))), yOf(p.val("g" + String(i)))}; }

    void mouseDown(const MouseEvent& e) override {
        for (int i = 0; i < 5; ++i)
            if (node(i).getDistanceFrom(e.position) < 14) {
                drag = i; p.undo.beginNewTransaction();
                for (auto id : {"f", "g"}) p.apvts.getParameter(id + String(i))->beginChangeGesture();
            }
    }
    void mouseDrag(const MouseEvent& e) override {
        if (drag < 0) return;
        p.set("f" + String(drag), jlimit(20.f, 20000.f, fOf(e.position.x)));
        p.set("g" + String(drag), jlimit(-18.f, 18.f, (graph.getCentreY() - e.position.y) * 36 / graph.getHeight()));
    }
    void mouseUp(const MouseEvent&) override {
        if (drag >= 0)
            for (auto id : {"f", "g"}) p.apvts.getParameter(id + String(drag))->endChangeGesture();
        drag = -1;
    }
    void mouseWheelMove(const MouseEvent& e, const MouseWheelDetails& w) override {
        for (int i = 0; i < 5; ++i)
            if (node(i).getDistanceFrom(e.position) < 24)
                p.set("q" + String(i), jlimit(.2f, 8.f, p.val("q" + String(i)) + w.deltaY));
    }
    void analyse(const Ring& r, std::array<float, 4096>& out) {
        std::array<float, 4096> d{}; int w = r.w;
        for (int i = 0; i < 2048; ++i) d[(size_t) i] = r.d[(size_t) ((w + i) & 2047)];
        window.multiplyWithWindowingTable(d.data(), 2048);
        fft.performFrequencyOnlyForwardTransform(d.data());
        for (int i = 0; i < 1024; ++i) out[(size_t) i] = jmax(d[(size_t) i] / 512, out[(size_t) i] * .8f);
    }
    void timerCallback() override {
        analyse(p.pre, specPre); analyse(p.post, specPost);
        meterIn = jmax(p.inPk.load(), meterIn * .85f); meterOut = jmax(p.outPk.load(), meterOut * .85f);
        if (!isMouseButtonDown(true)) p.undo.beginNewTransaction();
        repaint();
    }
    Path spectrum(const std::array<float, 4096>& s) const {
        Path path; path.startNewSubPath(graph.getBottomLeft());
        for (float x = graph.getX(); x <= graph.getRight(); x += 3) {
            int bin = jlimit(0, 1023, (int) (fOf(x) * 2048 / p.sr));
            float db = Decibels::gainToDecibels(s[(size_t) bin], -72.f);
            path.lineTo(x, jmap(jlimit(-72.f, 0.f, db), -72.f, 0.f, graph.getBottom(), graph.getY()));
        }
        path.lineTo(graph.getBottomRight()); path.closeSubPath();
        return path;
    }
    void text(Graphics& g, const String& t, int x, int y, int w, float size,
              Colour c = Colour(0xffaab0d0), Justification j = Justification::centred) {
        g.setColour(c); g.setFont(FontOptions(size)); g.drawText(t, x, y, w, (int) size + 6, j);
    }
    void paint(Graphics& g) override {
        g.fillAll(Colour(0xff07080f));
        // corona
        Path crown;
        crown.startNewSubPath(28, 58);
        for (auto pt : std::initializer_list<Point<float>>{{22, 24}, {39, 39}, {50, 16}, {61, 39}, {78, 24}, {72, 58}}) crown.lineTo(pt);
        crown.closeSubPath();
        g.setGradientFill(ColourGradient(Colour(0xffffe58a), 50, 16, Colour(0xffd99a00), 50, 58, false));
        g.fillPath(crown);
        // nombre metalico
        g.setGradientFill(ColourGradient(Colours::white, 0, 16, Colour(0xff8d96ad), 0, 54, false));
        g.setFont(FontOptions(40.f, Font::bold | Font::italic));
        g.drawText("CHOGEMARD", 92, 12, 320, 44, Justification::centredLeft);
        text(g, "PREMIUM EQUALIZER", 95, 54, 300, 13, Colour(0xff8fb4ff), Justification::centredLeft);
        text(g, "PROFESSIONAL AUDIO TOOLS", 390, 30, 250, 13);

        g.setColour(Colour(0xff0d0f1b)); g.fillRoundedRectangle(graph, 12);
        for (float f : {50.f, 100.f, 200.f, 500.f, 1000.f, 2000.f, 5000.f, 10000.f}) {
            g.setColour(Colour(0xff1e2238)); g.drawVerticalLine((int) xOf(f), graph.getY(), graph.getBottom());
            text(g, f < 1000 ? String((int) f) : String((int) f / 1000) + "k", (int) xOf(f) - 25, 410, 50, 12);
        }
        for (int db = -12; db <= 12; db += 6) {
            g.setColour(Colour(0xff1e2238)); g.drawHorizontalLine((int) yOf((float) db), graph.getX(), graph.getRight());
            text(g, String(db), 28, (int) yOf((float) db) - 9, 28, 12);
        }
        g.setColour(Colour(0x30ffffff)); g.strokePath(spectrum(specPre), PathStrokeType(1));
        g.setColour(Colour(0x403d6bff)); g.fillPath(spectrum(specPost));

        Coef c[7];
        for (int i = 0; i < 7; ++i) c[i] = p.coeffs(i);
        Path curve;
        for (float x = graph.getX(); x <= graph.getRight(); x += 2) {
            double mag = 1;
            for (int i = 0; i < 7; ++i)
                if (p.active(i)) mag *= c[i].getMagnitudeForFrequency(jmin((double) fOf(x), p.sr * .49), p.sr);
            float y = yOf(jlimit(-18.f, 18.f, (float) Decibels::gainToDecibels(mag)));
            if (curve.isEmpty()) curve.startNewSubPath(x, y); else curve.lineTo(x, y);
        }
        g.setColour(Colour(0x446f7bff)); g.strokePath(curve, PathStrokeType(9));
        g.setColour(Colours::white); g.strokePath(curve, PathStrokeType(2.5f));
        for (int i = 0; i < 5; ++i) {
            g.setColour(Colour(bandCol[i])); g.fillEllipse(Rectangle<float>(18, 18).withCentre(node(i)));
            int x = 28 + i * 222;
            g.fillRoundedRectangle((float) x + 70, 440, 64, 3, 1.5f);
            text(g, bandNames[i], x, 447, 204, 15, Colours::white);
            text(g, "Freq          Gain            Q", x, 563, 204, 12);
        }
        int k = 0;
        for (auto n : {"High Pass", "Low Pass", "Input", "Output", "Mix %"})
            text(g, n, knobs[15 + k]->getX(), 600, 80, 13), ++k;
        int m = 0;
        for (float v : {meterIn, meterOut}) {
            float x = 1130.f + 28 * (float) m;
            float h = jlimit(0.f, 1.f, (Decibels::gainToDecibels(v) + 60) / 60) * 320;
            g.setColour(Colour(0xff161a2c)); g.fillRoundedRectangle(x, 90, 18, 320, 4);
            g.setColour(v >= 1 ? Colours::red : Colour(0xff45e68a)); g.fillRoundedRectangle(x, 410 - h, 18, h, 4);
            text(g, m++ == 0 ? "IN" : "OUT", (int) x - 6, 414, 30, 11);
        }
        text(g, U("CREATE  •  MIX  •  MASTER"), 920, 728, 260, 14, Colour(0xffc49bff));
    }
};

class Editor : public AudioProcessorEditor {
    Look look; Canvas canvas;
public:
    Editor(Proc& p) : AudioProcessorEditor(p), canvas(p) {
        setLookAndFeel(&look); addAndMakeVisible(canvas);
        setResizable(true, true); setResizeLimits(840, 532, 1800, 1140);
        getConstrainer()->setFixedAspectRatio(1200.0 / 760.0);
        setSize(1200, 760);
    }
    ~Editor() override { setLookAndFeel(nullptr); }
    void resized() override { canvas.setTransform(AffineTransform::scale((float) getWidth() / 1200.f)); }
};
AudioProcessorEditor* Proc::createEditor() { return new Editor(*this); }
AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new Proc(); }
