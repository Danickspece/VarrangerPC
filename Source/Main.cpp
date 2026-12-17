#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <cmath>
#include <vector>

#define TSF_IMPLEMENTATION
#include "tsf.h"
#include "ChordDetector.h"

class VarrangerPC final : public juce::AudioAppComponent, private juce::MidiInputCallback, private juce::Timer {
public:
    VarrangerPC() {
        setSize(820, 620);
        setAudioChannels(0, 2);
        refreshMidiInputs();
        addAndMakeVisible(title); title.setText("VarrangerPC", juce::dontSendNotification); title.setFont(juce::FontOptions(32.0f, juce::Font::bold));
        addAndMakeVisible(subtitle); subtitle.setText("Fase 1 · MIDI y audio", juce::dontSendNotification);
        addAndMakeVisible(inputs);
        addAndMakeVisible(scan); scan.setButtonText("Buscar MIDI"); scan.onClick = [this] { refreshMidiInputs(); };
        addAndMakeVisible(connect); connect.setButtonText("Conectar"); connect.onClick = [this] { toggleInput(); };
        addAndMakeVisible(audioSettings); audioSettings.setButtonText("Audio..."); audioSettings.onClick = [this] { showAudioSettings(); };
        addAndMakeVisible(soundfontButton); soundfontButton.setButtonText("Cargar SoundFont (.sf2)"); soundfontButton.onClick = [this] { loadSoundfont(); };
        addAndMakeVisible(deviceLabel); deviceLabel.setText("Entrada MIDI", juce::dontSendNotification);
        addAndMakeVisible(audioLabel); audioLabel.setText("Audio: selecciona M-Track Solo en Windows como dispositivo de salida. Tono de prueba generado localmente.", juce::dontSendNotification);
        addAndMakeVisible(noteLabel); noteLabel.setText("Toca una tecla del WK-200", juce::dontSendNotification);
        addAndMakeVisible(chordStatus); chordStatus.setText("Acorde detectado: —", juce::dontSendNotification);
        addAndMakeVisible(panic); panic.setButtonText("Pánico / Silenciar"); panic.onClick = [this] { requestPanic(); noteLabel.setText("Silenciado", juce::dontSendNotification); };
        addAndMakeVisible(audioStatus);
        addAndMakeVisible(soundfontStatus); soundfontStatus.setText("Instrumento de prueba · sin SoundFont cargado", juce::dontSendNotification);
        startTimerHz(20);
    }
    ~VarrangerPC() override {
        stopTimer();
        if (input) input->stop();
        shutdownAudio();
        if (activeSynth != nullptr) tsf_close(activeSynth);
        if (auto* pending = pendingSynth.exchange(nullptr)) tsf_close(pending);
        if (auto* retired = retiredSynth.exchange(nullptr)) tsf_close(retired);
    }

    void prepareToPlay(int samplesPerBlockExpected, double sr) override {
        sampleRate.store(sr, std::memory_order_release);
        phase.fill(0.0);
        soundfontBuffer.resize((size_t)juce::jmax(1, samplesPerBlockExpected) * 2);
        if (activeSynth != nullptr) tsf_set_output(activeSynth, TSF_STEREO_INTERLEAVED, (int)sr, -6.0f);
    }
    void getNextAudioBlock(const juce::AudioSourceChannelInfo& info) override {
        auto* buffer = info.buffer;
        if (auto* replacement = pendingSynth.exchange(nullptr, std::memory_order_acq_rel)) {
            if (activeSynth != nullptr) {
                tsf_note_off_all(activeSynth);
                retiredSynth.store(activeSynth, std::memory_order_release);
            }
            activeSynth = replacement;
            tsf_set_output(activeSynth, TSF_STEREO_INTERLEAVED, (int)sampleRate.load(std::memory_order_acquire), -6.0f);
        }
        if (activeSynth != nullptr) {
            if (panicRequested.exchange(false, std::memory_order_acq_rel))
                for (int ch = 0; ch < 16; ++ch) tsf_channel_note_off_all(activeSynth, ch);
            buffer->clear(info.startSample, info.numSamples);
            processQueuedMidi();
            int offset = 0;
            while (offset < info.numSamples) {
                const int count = juce::jmin(info.numSamples - offset, (int)(soundfontBuffer.size() / 2));
                tsf_render_float(activeSynth, soundfontBuffer.data(), count, 0);
                for (int i = 0; i < count; ++i) {
                    for (int ch = 0; ch < buffer->getNumChannels(); ++ch) {
                        const float s = soundfontBuffer[(size_t)i * 2 + (ch == 0 ? 0 : 1)];
                        buffer->addSample(ch, info.startSample + offset + i, s);
                    }
                }
                offset += count;
            }
            return;
        }
        midiRead.store(midiWrite.load(std::memory_order_acquire), std::memory_order_release);
        for (int i=0; i<info.numSamples; ++i) {
            double sample = 0.0;
            for (int n=0; n<128; ++n) if (held[(size_t)n].load(std::memory_order_relaxed)) {
                const double hz = 440.0 * std::pow(2.0, (n - 69) / 12.0);
                phase[(size_t)n] += hz / sampleRate.load(std::memory_order_relaxed);
                if (phase[(size_t)n] >= 1.0) phase[(size_t)n] -= 1.0;
                sample += std::sin(phase[(size_t)n] * juce::MathConstants<double>::twoPi);
            }
            const float out = juce::jlimit(-0.95f, 0.95f, static_cast<float>(sample * 0.08));
            for (int c=0; c<buffer->getNumChannels(); ++c) buffer->setSample(c, info.startSample+i, out);
        }
    }
    void releaseResources() override {}
    void paint(juce::Graphics& g) override { g.fillAll(juce::Colour(0xff111827)); g.setColour(juce::Colour(0xff263449)); g.fillRoundedRectangle(getLocalBounds().reduced(24).toFloat(), 16.0f); }
    void resized() override {
        auto r=getLocalBounds().reduced(48); title.setBounds(r.removeFromTop(54)); subtitle.setBounds(r.removeFromTop(36)); r.removeFromTop(20);
        deviceLabel.setBounds(r.removeFromTop(28)); auto row=r.removeFromTop(42); inputs.setBounds(row.removeFromLeft(340)); scan.setBounds(row.removeFromLeft(105).reduced(4)); connect.setBounds(row.removeFromLeft(115).reduced(4)); audioSettings.setBounds(row.removeFromLeft(105).reduced(4));
        r.removeFromTop(14); auto sfRow=r.removeFromTop(38); soundfontButton.setBounds(sfRow.removeFromLeft(200)); soundfontStatus.setBounds(sfRow);
        r.removeFromTop(10); noteLabel.setBounds(r.removeFromTop(45)); chordStatus.setBounds(r.removeFromTop(36)); audioStatus.setBounds(r.removeFromTop(30)); audioLabel.setBounds(r.removeFromTop(50)); panic.setBounds(r.removeFromTop(46).removeFromLeft(220));
    }
private:
    void refreshMidiInputs() {
        auto devices=juce::MidiInput::getAvailableDevices(); inputs.clear(juce::dontSendNotification);
        for (int i=0;i<devices.size();++i) inputs.addItem(devices[i].name, i+1);
        if (!devices.isEmpty()) inputs.setSelectedItemIndex(0); else noteLabel.setText("No se encontraron entradas MIDI", juce::dontSendNotification);
    }
    void toggleInput() {
        if (input) { input->stop(); input.reset(); requestPanic(); connect.setButtonText("Conectar"); noteLabel.setText("Desconectado", juce::dontSendNotification); return; }
        auto devices=juce::MidiInput::getAvailableDevices(); const int i=inputs.getSelectedItemIndex();
        if (i<0 || i>=devices.size()) { noteLabel.setText("Conecta el WK-200 y pulsa Buscar MIDI", juce::dontSendNotification); return; }
        input=juce::MidiInput::openDevice(devices[i].identifier, this);
        if (input) { input->start(); connect.setButtonText("Desconectar"); noteLabel.setText("Conectado · toca el teclado", juce::dontSendNotification); }
        else noteLabel.setText("Windows no pudo abrir la entrada MIDI", juce::dontSendNotification);
    }
    void handleIncomingMidiMessage(juce::MidiInput*, const juce::MidiMessage& m) override {
        if (m.isNoteOn()) { const int n=m.getNoteNumber()-midiOffset; if(n>=0&&n<128) held[(size_t)n].store(true, std::memory_order_relaxed); }
        if (m.isNoteOff()) { const int n=m.getNoteNumber()-midiOffset; if(n>=0&&n<128) held[(size_t)n].store(false, std::memory_order_relaxed); }
        const auto* raw = m.getRawData();
        if (m.getRawDataSize() >= 1 && m.getRawDataSize() <= 3 && (raw[0] & 0x80) != 0) {
            const auto write = midiWrite.load(std::memory_order_relaxed);
            const auto read = midiRead.load(std::memory_order_acquire);
            if (write - read < midiQueue.size()) {
                midiQueue[write % midiQueue.size()] = {raw[0], m.getRawDataSize() > 1 ? raw[1] : (juce::uint8)0,
                    m.getRawDataSize() > 2 ? raw[2] : (juce::uint8)0};
                midiWrite.store(write + 1, std::memory_order_release);
            }
        }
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
    void loadSoundfont() {
        if (soundfontChooser != nullptr) return;
        if (retiredSynth.load(std::memory_order_acquire) != nullptr) {
            soundfontStatus.setText("Espera a que termine de reemplazarse el SoundFont actual", juce::dontSendNotification);
            return;
        }
        soundfontButton.setEnabled(false);
        soundfontStatus.setText("Selecciona el archivo SoundFont...", juce::dontSendNotification);
        soundfontChooser = std::make_unique<juce::FileChooser>("Selecciona un SoundFont", juce::File{}, "*.sf2");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        soundfontChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis == nullptr) return;
                safeThis->loadSoundfontFile(chooser.getResult());
                juce::MessageManager::callAsync([safeThis] {
                    if (safeThis != nullptr) {
                        safeThis->soundfontChooser.reset();
                        safeThis->soundfontButton.setEnabled(true);
                    }
                });
            });
    }
    void loadSoundfontFile(const juce::File& file) {
        if (file == juce::File{}) {
            soundfontStatus.setText("Carga de SoundFont cancelada", juce::dontSendNotification);
            return;
        }
        juce::FileInputStream stream(file);
        if (!stream.openedOk() || stream.getTotalLength() <= 0 || stream.getTotalLength() > 0x7fffffff) {
            soundfontStatus.setText("No se pudo leer el archivo SoundFont", juce::dontSendNotification);
            return;
        }
        juce::MemoryBlock bytes;
        stream.readIntoMemoryBlock(bytes);
        auto* loaded = tsf_load_memory(bytes.getData(), (int)bytes.getSize());
        if (loaded == nullptr || tsf_set_max_voices(loaded, 128) == 0) {
            if (loaded != nullptr) tsf_close(loaded);
            soundfontStatus.setText("SoundFont inválido o memoria insuficiente", juce::dontSendNotification);
            return;
        }
        const auto sr = (int)sampleRate.load(std::memory_order_acquire);
        tsf_set_output(loaded, TSF_STEREO_INTERLEAVED, sr, -6.0f);
        for (int ch = 0; ch < 16; ++ch) tsf_channel_set_presetnumber(loaded, ch, 0, ch == 9);
        if (auto* superseded = pendingSynth.exchange(loaded, std::memory_order_acq_rel)) tsf_close(superseded);
        loadedSoundfontName = file.getFileName();
        soundfontStatus.setText("Cargado: " + loadedSoundfontName, juce::dontSendNotification);
    }
    void processQueuedMidi() {
        auto read = midiRead.load(std::memory_order_relaxed);
        const auto write = midiWrite.load(std::memory_order_acquire);
        while (read != write) {
            const auto e = midiQueue[read % midiQueue.size()];
            const int channel = e.status & 0x0f;
            const int type = e.status & 0xf0;
            if (type == 0x90 && e.data2 != 0) tsf_channel_note_on(activeSynth, channel, e.data1, e.data2 / 127.0f);
            else if (type == 0x80 || (type == 0x90 && e.data2 == 0)) tsf_channel_note_off(activeSynth, channel, e.data1);
            else if (type == 0xc0) tsf_channel_set_presetnumber(activeSynth, channel, e.data1, channel == 9);
            else if (type == 0xb0 && e.data1 == 7) tsf_channel_set_volume(activeSynth, channel, e.data2 / 127.0f);
            else if (type == 0xb0 && e.data1 == 10) tsf_channel_set_pan(activeSynth, channel, (e.data2 - 64) / 64.0f);
            else if (type == 0xb0 && e.data1 == 64) tsf_channel_set_sustain(activeSynth, channel, e.data2 >= 64);
            else if (type == 0xb0 && (e.data1 == 120 || e.data1 == 123)) tsf_channel_note_off_all(activeSynth, channel);
            else if (type == 0xe0) tsf_channel_set_pitchwheel(activeSynth, channel, e.data1 | (e.data2 << 7));
            ++read;
        }
        midiRead.store(read, std::memory_order_release);
    }
    void requestPanic() {
        for (auto& n : held) n.store(false, std::memory_order_relaxed);
        panicRequested.store(true, std::memory_order_release);
    }
    void timerCallback() override {
        juce::String activeNotes;
        std::vector<int> heldNotes;
        for (int n = 0; n < 128; ++n) {
            if (held[(size_t)n].load(std::memory_order_relaxed)) {
                heldNotes.push_back(n);
                if (activeNotes.isNotEmpty()) activeNotes += "  ";
                activeNotes += noteName(n);
            }
        }
        if (activeNotes.isNotEmpty()) noteLabel.setText("Notas detectadas: " + activeNotes, juce::dontSendNotification);
        else noteLabel.setText(input != nullptr ? "Conectado · toca una tecla" : "Toca una tecla del WK-200", juce::dontSendNotification);
        const auto chord = Varranger::detectChord(heldNotes);
        chordStatus.setText(chord ? "Acorde detectado: " + juce::String(chord.name) : "Acorde detectado: —", juce::dontSendNotification);
        auto* audio = deviceManager.getCurrentAudioDevice();
        audioStatus.setText(audio != nullptr ? "Salida de audio: " + audio->getName() : "Salida de audio: sin dispositivo activo · pulsa Audio...", juce::dontSendNotification);
        if (auto* retired = retiredSynth.exchange(nullptr, std::memory_order_acq_rel)) tsf_close(retired);
    }
    static juce::String noteName(int n) {
        static const char* names[] = {"Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"};
        return juce::String(names[n % 12]) + juce::String(n / 12 - 1);
    }
    struct MidiEvent { juce::uint8 status, data1, data2; };
    static constexpr size_t midiQueueCapacity = 1024;
    juce::Label title, subtitle, deviceLabel, audioLabel, noteLabel, chordStatus, audioStatus, soundfontStatus;
    juce::ComboBox inputs;
    juce::TextButton scan, connect, audioSettings, soundfontButton, panic;
    std::unique_ptr<juce::MidiInput> input;
    std::array<std::atomic<bool>,128> held{};
    std::array<MidiEvent, midiQueueCapacity> midiQueue{};
    std::atomic<uint32_t> midiWrite{0}, midiRead{0};
    std::atomic<bool> panicRequested{false};
    std::array<double,128> phase{};
    std::vector<float> soundfontBuffer;
    std::atomic<tsf*> pendingSynth{nullptr}, retiredSynth{nullptr};
    tsf* activeSynth = nullptr; // owned by the audio thread after activation
    std::atomic<double> sampleRate{44100.0};
    std::unique_ptr<juce::FileChooser> soundfontChooser;
    juce::String loadedSoundfontName;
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
