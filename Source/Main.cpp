#include <JuceHeader.h>
#include <atomic>
#include <array>
#include <cmath>

class GoldenStream final : public juce::AudioAppComponent,
                           private juce::Timer
{
public:
    GoldenStream() : formatManager()
    {
        setSize(1180, 760);
        setAudioChannels(2, 2);
        formatManager.addDefaultFormats();
        addAndMakeVisible(title);
        addAndMakeVisible(subtitle);
        addAndMakeVisible(status);
        addAndMakeVisible(inputLabel);
        addAndMakeVisible(outputLabel);
        addAndMakeVisible(hpfLabel); addAndMakeVisible(gateLabel);
        addAndMakeVisible(compLabel); addAndMakeVisible(deessLabel);
        addAndMakeVisible(satLabel); addAndMakeVisible(limitLabel);
        addAndMakeVisible(hpf); addAndMakeVisible(gate); addAndMakeVisible(comp);
        addAndMakeVisible(deess); addAndMakeVisible(sat); addAndMakeVisible(limit);
        addAndMakeVisible(inputGain); addAndMakeVisible(outputGain);
        addAndMakeVisible(deviceButton); addAndMakeVisible(pluginButton);
        addAndMakeVisible(presetButton); addAndMakeVisible(loadPresetButton); addAndMakeVisible(bypassButton);
        addAndMakeVisible(pluginName);
        visual.in = &inMeter; visual.out = &outMeter; visual.w = &wave;
        addAndMakeVisible(visual);
        styleSlider(hpf, 80, 30, 180, " Hz");
        bindSlider(hpf, hpHz); bindSlider(gate, gateDb); bindSlider(comp, compRatio);
        bindSlider(deess, deEssKHz); bindSlider(sat, warmthPct); bindSlider(limit, ceilingDb);
        bindSlider(inputGain, inputDb); bindSlider(outputGain, outputDb);
        styleSlider(gate, -48, -75, -20, " dB");
        styleSlider(comp, 3, 1, 8, ":1");
        styleSlider(deess, 6.5, 3, 12, " kHz");
        styleSlider(sat, 8, 0, 30, "%");
        styleSlider(limit, -1, -12, 0, " dB");
        styleSlider(inputGain, 0, -12, 24, " dB");
        styleSlider(outputGain, 0, -18, 12, " dB");
        hpfLabel.setText("HIGH PASS", juce::dontSendNotification);
        gateLabel.setText("EXPANDER / GATE", juce::dontSendNotification);
        compLabel.setText("COMPRESSOR", juce::dontSendNotification);
        deessLabel.setText("DE-ESSER", juce::dontSendNotification);
        satLabel.setText("WARMTH", juce::dontSendNotification);
        limitLabel.setText("PEAK CEILING", juce::dontSendNotification);
        inputLabel.setText("INPUT TRIM", juce::dontSendNotification);
        outputLabel.setText("OUTPUT TRIM", juce::dontSendNotification);
        title.setText("GOLDENSTREAM", juce::dontSendNotification);
        subtitle.setText("VOICE PROCESSOR  /  SCARLETT EDITION", juce::dontSendNotification);
        status.setText("OUTPUT MUTED - OPEN AUDIO DEVICES TO START", juce::dontSendNotification);
        pluginName.setText("No VST3 loaded", juce::dontSendNotification);
        for (auto* l : {&title,&subtitle,&status,&inputLabel,&outputLabel,&hpfLabel,&gateLabel,&compLabel,&deessLabel,&satLabel,&limitLabel,&pluginName})
            l->setColour(juce::Label::textColourId, juce::Colours::white);
        title.setFont(juce::Font(juce::FontOptions(29.0f, juce::Font::bold)));
        subtitle.setColour(juce::Label::textColourId, lime.withAlpha(0.85f));
        status.setColour(juce::Label::textColourId, lime);
        for (auto* b : {&deviceButton,&pluginButton,&presetButton,&loadPresetButton,&bypassButton}) {
            addAndMakeVisible(*b);
            b->setColour(juce::TextButton::buttonColourId, panel2);
            b->setColour(juce::TextButton::textColourOffId, juce::Colours::white);
        }
        deviceButton.setButtonText("AUDIO DEVICES");
        pluginButton.setButtonText("SCAN / LOAD VST3");
        presetButton.setButtonText("SAVE PRESET");
        loadPresetButton.setButtonText("LOAD PRESET");
        bypassButton.setButtonText("BYPASS: OFF");
        deviceButton.onClick = [this] { showDeviceWindow(); };
        pluginButton.onClick = [this] { scanPlugins(); };
        presetButton.onClick = [this] { savePreset(); };
        loadPresetButton.onClick = [this] { loadPreset(); };
        bypassButton.onClick = [this] { bypass.store(!bypass.load(std::memory_order_relaxed), std::memory_order_relaxed); bypassButton.setButtonText(bypass.load(std::memory_order_relaxed) ? "BYPASS: ON" : "BYPASS: OFF"); };
        startTimerHz(30);
    }

    ~GoldenStream() override { shutdownAudio(); }

    void prepareToPlay(int samplesPerBlockExpected, double sampleRate) override
    {
        sr.store(sampleRate, std::memory_order_relaxed);
        blockSize.store(samplesPerBlockExpected, std::memory_order_relaxed);
        scratch.setSize(2, juce::jmax(samplesPerBlockExpected, 4096));
        resetDsp();
        if (auto activePlugin = pluginBlocking()) activePlugin->prepareToPlay(sampleRate, samplesPerBlockExpected);
        currentSampleRate.store(sampleRate, std::memory_order_relaxed);
    }

    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override
    {
        auto* buffer = info.buffer;
        const int start = info.startSample, n = info.numSamples;
        if (buffer == nullptr) return;
        const int channels = juce::jmin(2, buffer->getNumChannels());
        float peakIn = 0.0f, peakOut = 0.0f;
        if (!outputArmed.load(std::memory_order_relaxed)) {
            for (int c = 0; c < buffer->getNumChannels(); ++c) {
                auto* m = buffer->getWritePointer(c, start);
                for (int i = 0; i < n; ++i) peakIn = juce::jmax(peakIn, std::abs(m[i]));
            }
            buffer->clear(start, n);
            inMeter.store(peakIn); outMeter.store(0.0f); wave.store(peakIn);
            return;
        }
        for (int c=0;c<channels;++c) {
            auto* d = buffer->getWritePointer(c, start);
            for (int i=0;i<n;++i) peakIn = juce::jmax(peakIn, std::abs(d[i]));
        }
        const bool isBypassed = bypass.load(std::memory_order_relaxed);
        if (!isBypassed) processBuiltIn(*buffer, start, n);
        if (!isBypassed) if (auto activePlugin = pluginSnapshot(); activePlugin && activePlugin->getTotalNumInputChannels() == 2 && activePlugin->getTotalNumOutputChannels() == 2 && n <= scratch.getNumSamples()) {
            scratch.clear();
            for (int c=0;c<juce::jmin(channels, scratch.getNumChannels());++c)
                scratch.copyFrom(c,0,*buffer,c,start,n);
            juce::MidiBuffer midi;
            activePlugin->processBlock(scratch, midi);
            for (int c=0;c<juce::jmin(channels, scratch.getNumChannels());++c)
                buffer->copyFrom(c,start,scratch,c,0,n);
        }
        for (int c=0;c<channels;++c) {
            auto* d = buffer->getWritePointer(c,start);
            for (int i=0;i<n;++i) peakOut = juce::jmax(peakOut,std::abs(d[i]));
        }
        inMeter.store(peakIn); outMeter.store(peakOut);
        wave.store(peakIn);
    }

    void releaseResources() override { if (auto activePlugin = pluginBlocking()) activePlugin->releaseResources(); }

    void paint(juce::Graphics& g) override
    {
        g.fillAll(bg);
        g.setColour(lime); g.fillRect(0,0,getWidth(),4);
        g.setColour(panel); g.fillRoundedRectangle(24,112,getWidth()-48,168,12);
        g.fillRoundedRectangle(24,300,getWidth()-48,330,12);
        g.setColour(panel2); g.fillRoundedRectangle(24,646,getWidth()-48,88,12);
        g.setColour(lime.withAlpha(0.65f)); g.drawRoundedRectangle(24,112,getWidth()-48,168,12,1.0f);
        g.setColour(juce::Colours::white.withAlpha(0.15f));
        g.drawFittedText("LIVE INPUT  →  CLEANUP  →  DYNAMICS  →  OUTPUT", 48,126,getWidth()-96,24,juce::Justification::centredLeft,1);
        g.setColour(lime); g.drawFittedText("SIGNAL CHAIN",48,312,240,24,juce::Justification::centredLeft,1);
        g.setColour(juce::Colours::white.withAlpha(0.6f));
        g.drawFittedText("SM7dB  /  SCARLETT 2i2 4TH GEN  /  WINDOWS 11",48,664,getWidth()-96,24,juce::Justification::centredLeft,1);
    }

    void resized() override
    {
        auto w=getWidth();
        title.setBounds(28,18,390,42); subtitle.setBounds(30,61,420,24); status.setBounds(w-340,30,310,28);
        visual.setBounds(210,158,w-420,105);
        int x=48, y=354, cw=(w-120)/6;
        juce::Component* comps[]={&hpf,&gate,&comp,&deess,&sat,&limit};
        juce::Label* labs[]={&hpfLabel,&gateLabel,&compLabel,&deessLabel,&satLabel,&limitLabel};
        for(int i=0;i<6;++i){ labs[i]->setBounds(x+i*cw,y,cw-12,24); comps[i]->setBounds(x+i*cw,y+34,cw-16,150); }
        inputLabel.setBounds(48,145,150,20); inputGain.setBounds(48,170,150,85);
        outputLabel.setBounds(w-198,145,150,20); outputGain.setBounds(w-198,170,150,85);
        deviceButton.setBounds(48,696,132,28); pluginButton.setBounds(188,696,150,28);
        presetButton.setBounds(346,696,128,28); loadPresetButton.setBounds(482,696,128,28);
        pluginName.setBounds(620,696, w-830,28); bypassButton.setBounds(w-190,696,140,28);
    }

private:
    inline static const juce::Colour bg = juce::Colour(0xff090b0d);
    inline static const juce::Colour panel = juce::Colour(0xff171b1f);
    inline static const juce::Colour panel2 = juce::Colour(0xff252b30);
    inline static const juce::Colour lime = juce::Colour(0xffffc84a);
    juce::AudioPluginFormatManager formatManager;
    juce::KnownPluginList knownPlugins;
    juce::AudioBuffer<float> scratch;
    std::shared_ptr<juce::AudioPluginInstance> plugin;
    juce::Label title,subtitle,status,inputLabel,outputLabel,hpfLabel,gateLabel,compLabel,deessLabel,satLabel,limitLabel,pluginName;
    juce::Slider hpf,gate,comp,deess,sat,limit,inputGain,outputGain;
    juce::TextButton deviceButton,pluginButton,presetButton,loadPresetButton,bypassButton;
    class Visual final : public juce::Component {
    public:
        std::atomic<float>* in=nullptr; std::atomic<float>* out=nullptr; std::atomic<float>* w=nullptr;
        void paint(juce::Graphics& g) override {
            auto r=getLocalBounds().toFloat(); g.setColour(juce::Colour(0xff0c1012)); g.fillRoundedRectangle(r,8);
            float a=in?in->load():0, b=out?out->load():0;
            auto mid=r.getCentreY(); g.setColour(juce::Colours::white.withAlpha(0.08f)); g.drawHorizontalLine((int)mid,0,r.getWidth());
            for(int x=0;x<(int)r.getWidth();x+=4){
                float t=(float)x/r.getWidth();
                float v=(0.12f+0.88f*std::abs(std::sin(t*22.0f+juce::Time::getMillisecondCounterHiRes()*0.002)))*juce::jmax(0.015f,a);
                auto c = juce::Colour::fromHSV(0.12f + 0.68f*t, 0.88f, 1.0f, 0.9f);
                g.setColour(c);
                g.drawLine((float)x,mid-v*r.getHeight()*2.1f,(float)x,mid+v*r.getHeight()*2.1f,2.0f);
            }
            g.setColour(juce::Colour(0xff59b8ff).withAlpha(0.9f)); g.fillRoundedRectangle(10,8,juce::jlimit(2.0f,r.getWidth()-20,b*(r.getWidth()-20)),5,2);
            g.setColour(juce::Colours::white.withAlpha(0.6f)); g.setFont(11); g.drawText("INPUT",12,10,48,14,juce::Justification::left); g.drawText("OUTPUT",62,10,58,14,juce::Justification::left);
        }
    } visual;
    std::atomic<float> inMeter{0},outMeter{0},wave{0};
    std::atomic<double> currentSampleRate{0.0};
    double lastShownSampleRate = 0.0;
    std::atomic<float> hpHz{80.0f},gateDb{-48.0f},compRatio{3.0f},deEssKHz{6.5f},warmthPct{8.0f},ceilingDb{-1.0f},inputDb{0.0f},outputDb{0.0f};
    std::array<float,2> hpX{},hpY{},env{},deEnv{},deLow{};
    std::atomic<double> sr{48000.0}; std::atomic<bool> bypass{false};
    // Feedback guard: output stays muted until the user has opened the device
    // dialog at least once (the default mic + speakers would otherwise howl).
    std::atomic<bool> outputArmed{false};
    std::atomic<int> blockSize{512};
    // Plug-in swap without locking the audio thread.
    juce::SpinLock pluginLock;
    std::shared_ptr<juce::AudioPluginInstance> pluginBlocking() { const juce::SpinLock::ScopedLockType l(pluginLock); return plugin; }
    std::shared_ptr<juce::AudioPluginInstance> pluginSnapshot() { const juce::SpinLock::ScopedTryLockType l(pluginLock); return l.isLocked() ? plugin : nullptr; }
    void bindSlider(juce::Slider& s,std::atomic<float>& target) { target.store((float)s.getValue()); s.onValueChange=[&s,&target]{ target.store((float)s.getValue(),std::memory_order_relaxed); }; }
    void styleSlider(juce::Slider& s,double v,double mn,double mx,juce::String suffix) {
        s.setRange(mn,mx,0.1); s.setValue(v); s.setTextBoxStyle(juce::Slider::TextBoxBelow,false,76,22);
        s.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag); s.setTextValueSuffix(suffix);
        s.setColour(juce::Slider::rotarySliderFillColourId,lime); s.setColour(juce::Slider::thumbColourId,juce::Colours::white);
        s.setColour(juce::Slider::textBoxTextColourId,juce::Colours::white); s.setColour(juce::Slider::textBoxBackgroundColourId,panel2);
        s.setColour(juce::Slider::textBoxOutlineColourId,juce::Colours::transparentBlack);
    }
    void resetDsp(){ hpX={}; hpY={}; env={}; deEnv={}; deLow={}; }
    void processBuiltIn(juce::AudioBuffer<float>& b,int start,int n) {
        const float hpCut=hpHz.load(std::memory_order_relaxed), gateThresholdDb=gateDb.load(std::memory_order_relaxed), ratio=compRatio.load(std::memory_order_relaxed);
        const float deHz=deEssKHz.load(std::memory_order_relaxed)*1000.0f, warm=warmthPct.load(std::memory_order_relaxed)/100.0f;
        const float hpA=std::exp(-2.0f*juce::MathConstants<float>::pi*hpCut/(float)sr.load(std::memory_order_relaxed));
        const float gateFloor=juce::Decibels::decibelsToGain(gateThresholdDb);
        const float inG=juce::Decibels::decibelsToGain(inputDb.load(std::memory_order_relaxed));
        const float outG=juce::Decibels::decibelsToGain(outputDb.load(std::memory_order_relaxed));
        const float limitG=juce::Decibels::decibelsToGain(ceilingDb.load(std::memory_order_relaxed));
        const float deA=std::exp(-2.0f*juce::MathConstants<float>::pi*deHz/(float)sr.load(std::memory_order_relaxed));
        for(int c=0;c<juce::jmin(2,b.getNumChannels());++c){
            auto* d=b.getWritePointer(c,start);
            for(int i=0;i<n;++i){
                float x=d[i]*inG;
                float hp=x-hpX[c]+hpA*hpY[c]; hpX[c]=x; hpY[c]=hp; x=hp;
                float absx=std::abs(x); float coeff=absx>env[c]?0.025f:0.0015f; env[c]+=coeff*(absx-env[c]);
                float gateGain=env[c]<gateFloor?juce::jlimit(0.08f,1.0f,env[c]/juce::jmax(0.0001f,gateFloor)):1.0f;
                x*=gateGain;
                const float lowCoeff = 1.0f - deA;
                deLow[c] += lowCoeff * (x - deLow[c]);
                const float sibilance = x - deLow[c];
                float detector=std::abs(sibilance); deEnv[c]=deA*deEnv[c]+(1.0f-deA)*detector;
                float deReduction=1.0f-juce::jlimit(0.0f,0.55f,(deEnv[c]-0.018f)*5.0f);
                x*=deReduction;
                float level=std::abs(x); float threshold=0.22f;
                if(level>threshold){ float compressed=threshold+(level-threshold)/ratio; x*=compressed/level; }
                x=(1.0f-warm)*x+warm*std::tanh(x*1.7f);
                x *= outG;
                x=juce::jlimit(-limitG,limitG,x);
                d[i]=x;
            }
        }
    }
    void timerCallback() override {
        visual.repaint();
        const auto rate = currentSampleRate.load(std::memory_order_relaxed);
        if (outputArmed.load(std::memory_order_relaxed) && rate > 0.0 && rate != lastShownSampleRate) {
            lastShownSampleRate = rate;
            status.setText("ENGINE ONLINE  •  " + juce::String((int)rate) + " Hz", juce::dontSendNotification);
        }
    }
    void showDeviceWindow(){
        outputArmed.store(true, std::memory_order_relaxed);
        auto* content=new juce::AudioDeviceSelectorComponent(deviceManager,0,2,0,2,true,true,true,false);
        content->setSize(560,420);
        juce::DialogWindow::LaunchOptions o; o.content.setOwned(content); o.dialogTitle="GoldenStream • Audio Devices";
        o.dialogBackgroundColour=panel; o.escapeKeyTriggersCloseButton=true; o.useNativeTitleBar = true; 
        o.resizable=true; o.launchAsync();
        lastShownSampleRate = 0.0;
    }
    void scanPlugins(){
        juce::AudioPluginFormat* vst3 = nullptr;
        for (int i=0; i<formatManager.getNumFormats(); ++i)
            if (formatManager.getFormat(i)->getName().containsIgnoreCase("VST3"))
                vst3 = formatManager.getFormat(i);
        if (!vst3) { status.setText("VST3 FORMAT NOT AVAILABLE",juce::dontSendNotification); return; }
        juce::FileSearchPath paths;
        paths.add(juce::File::getSpecialLocation(juce::File::globalApplicationsDirectory).getChildFile("Common Files/VST3"));
        paths.add(juce::File::getSpecialLocation(juce::File::userHomeDirectory).getChildFile("AppData/Local/Programs/Common/VST3"));
        juce::File deadMansPedal = juce::File::getSpecialLocation(juce::File::tempDirectory).getChildFile("GoldenStreamPluginScan.txt");
        juce::PluginDirectoryScanner scanner(knownPlugins, *vst3, paths, true, deadMansPedal);
        juce::String name;
        while (scanner.scanNextFile(true, name)) {}
        auto types = knownPlugins.getTypes();
        if (types.isEmpty()) { status.setText("NO VST3 FOUND • CHECK YOUR VST3 FOLDER",juce::dontSendNotification); return; }
        juce::PopupMenu menu;
        for (int i=0;i<types.size();++i)
            menu.addItem(i+1,types.getReference(i).name+" — "+types.getReference(i).manufacturerName);
        menu.showMenuAsync(juce::PopupMenu::Options().withTargetComponent(&pluginButton),[this,types](int result) {
            if(result<=0||result>types.size()) return;
            juce::String error;
            auto desc=types.getReference(result-1);
            auto instance=formatManager.createPluginInstance(desc,sr.load(std::memory_order_relaxed),juce::jmax(blockSize.load(),512),error);
            if(instance){
                instance->prepareToPlay(sr.load(std::memory_order_relaxed),juce::jmax(blockSize.load(),512));
                std::shared_ptr<juce::AudioPluginInstance> nextPlugin(std::move(instance));
                { const juce::SpinLock::ScopedLockType l(pluginLock); plugin = std::move(nextPlugin); }
                pluginName.setText(desc.name,juce::dontSendNotification);
                status.setText("VST3 LOADED",juce::dontSendNotification);
            } else status.setText("PLUGIN LOAD FAILED: "+error,juce::dontSendNotification);
        });
    }
    void loadPreset(){
        auto f=juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("GoldenStream.preset");
        if(!f.existsAsFile()){ status.setText("NO SAVED PRESET IN DOCUMENTS",juce::dontSendNotification); return; }
        juce::var parsed=juce::JSON::parse(f);
        auto* o=parsed.getDynamicObject();
        if(o==nullptr){ status.setText("PRESET FILE IS INVALID",juce::dontSendNotification); return; }
        auto set=[o](const char* key,juce::Slider& slider){ if(o->hasProperty(key)) slider.setValue((double)o->getProperty(key),juce::sendNotificationSync); };
        set("hpf",hpf); set("gate",gate); set("comp",comp); set("deess",deess);
        set("sat",sat); set("limit",limit); set("input",inputGain); set("output",outputGain);
        status.setText("PRESET LOADED FROM DOCUMENTS",juce::dontSendNotification);
    }
    void savePreset(){
        auto f=juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile("GoldenStream.preset");
        juce::DynamicObject::Ptr o=new juce::DynamicObject();
        o->setProperty("hpf",hpf.getValue());o->setProperty("gate",gate.getValue());o->setProperty("comp",comp.getValue());
        o->setProperty("deess",deess.getValue());o->setProperty("sat",sat.getValue());o->setProperty("limit",limit.getValue());
        o->setProperty("input",inputGain.getValue());o->setProperty("output",outputGain.getValue());
        f.replaceWithText(juce::JSON::toString(juce::var(o.get())));
        status.setText("PRESET SAVED TO DOCUMENTS",juce::dontSendNotification);
    }
};

class App final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "GoldenStream"; }
    const juce::String getApplicationVersion() override { return "1.2.0"; }
    void initialise(const juce::String&) override { window=std::make_unique<Window>(); }
    void shutdown() override { window.reset(); }
    class Window final : public juce::DocumentWindow {
    public:
        Window():DocumentWindow("GoldenStream",juce::Colour(0xff090b0d),allButtons){
            setUsingNativeTitleBar(true); setContentOwned(new GoldenStream(),true); centreWithSize(1180,760);
            setResizable(true,true); setVisible(true);
        }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
private: std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION(App)
