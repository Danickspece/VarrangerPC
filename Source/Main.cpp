#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cmath>

class VarrangerPC final : public juce::AudioAppComponent, private juce::MidiInputCallback, private juce::Timer {
public:
    VarrangerPC() {
        setSize(820, 540);
        setAudioChannels(0, 2);
        refreshMidiInputs();
        addAndMakeVisible(title); title.setText("VarrangerPC", juce::dontSendNotification); title.setFont(juce::FontOptions(32.0f, juce::Font::bold));
        addAndMakeVisible(subtitle); subtitle.setText("Fase 1 · MIDI y audio", juce::dontSendNotification);
        addAndMakeVisible(inputs);
        addAndMakeVisible(scan); scan.setButtonText("Buscar MIDI"); scan.onClick = [this] { refreshMidiInputs(); };
        addAndMakeVisible(connect); connect.setButtonText("Conectar"); connect.onClick = [this] { toggleInput(); };
        addAndMakeVisible(audioSettings); audioSettings.setButtonText("Audio..."); audioSettings.onClick = [this] { showAudioSettings(); };
        addAndMakeVisible(deviceLabel); deviceLabel.setText("Entrada MIDI", juce::dontSendNotification);
        addAndMakeVisible(audioLabel); audioLabel.setText("Audio: selecciona M-Track Solo en Windows como dispositivo de salida. Tono de prueba generado localmente.", juce::dontSendNotification);
        addAndMakeVisible(noteLabel); noteLabel.setText("Toca una tecla del WK-200", juce::dontSendNotification);
        addAndMakeVisible(panic); panic.setButtonText("Pánico / Silenciar"); panic.onClick = [this] { for (auto& n : held) n.store(false); noteLabel.setText("Silenciado", juce::dontSendNotification); };
        addAndMakeVisible(audioStatus);
        startTimerHz(20);
    }
    ~VarrangerPC() override { if (input) input->stop(); shutdownAudio(); }

    void prepareToPlay(int, double sr) override { sampleRate = sr; phase.fill(0.0); }
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override {
        auto* buffer = info.buffer;
        for (int i=0; i<info.numSamples; ++i) {
            double sample = 0.0;
            for (int n=0; n<128; ++n) if (held[(size_t)n].load(std::memory_order_relaxed)) {
                const double hz = 440.0 * std::pow(2.0, (n - 69) / 12.0);
                phase[(size_t)n] += hz / sampleRate;
                if (phase[(size_t)n] >= 1.0) phase[(size_t)n] -= 1.0;
                sample += std::sin(phase[(size_t)n] * juce::MathConstants<double>::twoPi);
            }
            const float out = static_cast<float>(sample * 0.10);
            for (int c=0; c<buffer->getNumChannels(); ++c) buffer->setSample(c, info.startSample+i, out);
        }
    }
    void releaseResources() override {}
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff111827)); g.setColour(juce::Colour(0xff263449)); g.fillRoundedRectangle(getLocalBounds().reduced(24).toFloat(), 16.0f); }
    void resized() override {
        auto r=getLocalBounds().reduced(48); title.setBounds(r.removeFromTop(54)); subtitle.setBounds(r.removeFromTop(36)); r.removeFromTop(20);
        deviceLabel.setBounds(r.removeFromTop(28)); auto row=r.removeFromTop(42); inputs.setBounds(row.removeFromLeft(340)); scan.setBounds(row.removeFromLeft(105).reduced(4)); connect.setBounds(row.removeFromLeft(115).reduced(4)); audioSettings.setBounds(row.removeFromLeft(105).reduced(4));
        r.removeFromTop(18); noteLabel.setBounds(r.removeFromTop(70)); audioStatus.setBounds(r.removeFromTop(32)); audioLabel.setBounds(r.removeFromTop(70)); panic.setBounds(r.removeFromTop(48).removeFromLeft(220));
    }
private:
    void refreshMidiInputs() {
        auto devices=juce::MidiInput::getAvailableDevices(); inputs.clear(juce::dontSendNotification);
        for (int i=0;i<devices.size();++i) inputs.addItem(devices[i].name, i+1);
        if (!devices.isEmpty()) inputs.setSelectedItemIndex(0); else noteLabel.setText("No se encontraron entradas MIDI", juce::dontSendNotification);
    }
    void toggleInput() {
        if (input) { input->stop(); input.reset(); for (auto& n : held) n.store(false); connect.setButtonText("Conectar"); noteLabel.setText("Desconectado", juce::dontSendNotification); return; }
        auto devices=juce::MidiInput::getAvailableDevices(); const int i=inputs.getSelectedItemIndex();
        if (i<0 || i>=devices.size()) { noteLabel.setText("Conecta el WK-200 y pulsa Buscar MIDI", juce::dontSendNotification); return; }
        input=juce::MidiInput::openDevice(devices[i].identifier, this);
        if (input) { input->start(); connect.setButtonText("Desconectar"); noteLabel.setText("Conectado · toca el teclado", juce::dontSendNotification); }
        else noteLabel.setText("Windows no pudo abrir la entrada MIDI", juce::dontSendNotification);
    }
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
        if (m.isNoteOn()) { const int n=m.getNoteNumber()-midiOffset; if(n>=0&&n<128) held[(size_t)n].store(true, std::memory_order_relaxed); }
        if (m.isNoteOff()) { const int n=m.getNoteNumber()-midiOffset; if(n>=0&&n<128) held[(size_t)n].store(false, std::memory_order_relaxed); }
    }
    void showAudioSettings() {
        juce::DialogWindow::LaunchOptions options;
        auto* selector = new juce::AudioDeviceSelectorComponent(deviceManager, 0, 0, 1, 2, false, false, true, true);
        selector->setSize(520, 360);
        options.content.setOwned(selector);
        options.dialogTitle = "Configuración de audio";
        options.dialogBackgroundColour = juce::Colour(0xff172235);
        options.useNativeTitleBar = true;
        options.resizable = true;
        options.launchAsync();
    }
    void timerCallback() override {
        juce::String activeNotes;
        for (int n = 0; n < 128; ++n) {
            if (held[(size_t)n].load(std::memory_order_relaxed)) {
                if (activeNotes.isNotEmpty()) activeNotes += "  ";
                activeNotes += noteName(n);
            }
        }
        if (activeNotes.isNotEmpty()) noteLabel.setText("Notas detectadas: " + activeNotes, juce::dontSendNotification);
        else noteLabel.setText(input != nullptr ? "Conectado · toca una tecla" : "Toca una tecla del WK-200", juce::dontSendNotification);
        auto* audio = deviceManager.getCurrentAudioDevice();
        audioStatus.setText(audio != nullptr ? "Salida de audio: " + audio->getName() : "Salida de audio: sin dispositivo activo · pulsa Audio...", juce::dontSendNotification);
    }
    static juce::String noteName(int n) {
        static const char* names[] = {"Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"};
        return juce::String(names[n % 12]) + juce::String(n / 12 - 1);
    }
    juce::Label title, subtitle, deviceLabel, audioLabel, noteLabel, audioStatus;
    juce::ComboBox inputs;
    juce::TextButton scan, connect, audioSettings, panic;
    std::unique_ptr<juce::MidiInput> input;
    std::array<std::atomic<bool>,128> held{};
    std::array<double,128> phase{};
    double sampleRate=44100.0;
    static constexpr int midiOffset=0;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(VarrangerPC)
};

class VarrangerPCApplication final : public juce::JUCEApplication {
public:
    const juce::String getApplicationName() override { return "VarrangerPC"; }
    const juce::String getApplicationVersion() override { return "0.1.0"; }
    void initialise(const juce::String&) override { window=std::make_unique<Window>(); }
    void shutdown() override { window.reset(); }
    class Window final : public juce::DocumentWindow {
    public:
        Window() : DocumentWindow("VarrangerPC", juce::Colour(0xff111827), allButtons) { setUsingNativeTitleBar(true); setContentOwned(new VarrangerPC(), true); centreWithSize(getWidth(),getHeight()); setVisible(true); }
        void closeButtonPressed() override { juce::JUCEApplication::getInstance()->systemRequestedQuit(); }
    };
private: std::unique_ptr<Window> window;
};
START_JUCE_APPLICATION(VarrangerPCApplication)
