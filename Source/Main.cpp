#include <juce_audio_utils/juce_audio_utils.h>
#include <array>
#include <atomic>
#include <algorithm>
#include <cmath>
#include <memory>
#include <vector>

#define TSF_IMPLEMENTATION
#include "tsf.h"
#include "ChordDetector.h"
#include "StyleEngine.h"
#include "YamahaStyleReader.h"
#include "StemAnalyzer.h"

class VarrangerPC final : public juce::AudioAppComponent, private juce::MidiInputCallback, private juce::Timer {
public:
    VarrangerPC() {
        setSize(1000, 860);
        setAudioChannels(0, 2);
        refreshMidiInputs();
        addAndMakeVisible(title); title.setText("VarrangerPC", juce::dontSendNotification); title.setFont(juce::FontOptions(32.0f, juce::Font::bold));
        addAndMakeVisible(subtitle); subtitle.setText("MIDI · SoundFont · acompañamiento inicial", juce::dontSendNotification);
        addAndMakeVisible(inputs);
        addAndMakeVisible(scan); scan.setButtonText("Buscar MIDI"); scan.onClick = [this] { refreshMidiInputs(); };
        addAndMakeVisible(connect); connect.setButtonText("Conectar"); connect.onClick = [this] { toggleInput(); };
        addAndMakeVisible(audioSettings); audioSettings.setButtonText("Audio..."); audioSettings.onClick = [this] { showAudioSettings(); };
        addAndMakeVisible(soundfontButton); soundfontButton.setButtonText("Cargar SoundFont (.sf2)"); soundfontButton.onClick = [this] { loadSoundfont(); };
        addAndMakeVisible(styleFileButton); styleFileButton.setButtonText("Abrir estilo Yamaha (.sty)"); styleFileButton.onClick = [this] { loadYamahaStyle(); };
        addAndMakeVisible(styleFileStatus); styleFileStatus.setText("Estilo integrado de práctica", juce::dontSendNotification);
        addAndMakeVisible(deviceLabel); deviceLabel.setText("Entrada MIDI", juce::dontSendNotification);
        addAndMakeVisible(audioLabel); audioLabel.setText("Audio: selecciona M-Track Solo en Windows como dispositivo de salida. Tono de prueba generado localmente.", juce::dontSendNotification);
        addAndMakeVisible(noteLabel); noteLabel.setText("Toca una tecla del WK-200", juce::dontSendNotification);
        addAndMakeVisible(chordStatus); chordStatus.setText("Acorde detectado: —", juce::dontSendNotification);
        addAndMakeVisible(styleStatus); styleStatus.setText("Acompañamiento detenido", juce::dontSendNotification);
        addAndMakeVisible(styleStart); styleStart.setButtonText("Iniciar estilo"); styleStart.onClick = [this] {
            const bool start = !stylePlaying.load(std::memory_order_relaxed);
            if (start && loadedSoundfontName.isEmpty()) {
                styleStatus.setText("Carga un SoundFont para escuchar el acompañamiento", juce::dontSendNotification);
                return;
            }
            pendingStyleSection.store(-1, std::memory_order_release);
            if (!start) styleStopPending.store(true, std::memory_order_release);
            stylePlaying.store(start, std::memory_order_release);
            styleStart.setButtonText(start ? "Detener estilo" : "Iniciar estilo");
            styleStatus.setText(start ? sectionDescription(styleSection.load()) + " · " + meter.getText()
                                      : "Acompañamiento detenido", juce::dontSendNotification);
        };
        for (int i = 0; i < variationButtons.size(); ++i) {
            addAndMakeVisible(variationButtons[(size_t)i]);
            variationButtons[(size_t)i].setButtonText(juce::String("Main ") + juce::String::charToString((juce::juce_wchar)('A' + i)));
            variationButtons[(size_t)i].setClickingTogglesState(true);
            variationButtons[(size_t)i].setRadioGroupId(1024);
            variationButtons[(size_t)i].onClick = [this, i] { requestSection(i); };
        }
        variationButtons[0].setToggleState(true, juce::dontSendNotification);
        addAndMakeVisible(fillButton); fillButton.setButtonText("Fill");
        fillButton.onClick = [this] { requestSection(Varranger::fillA + juce::jlimit(0, 3, mainVariation.load())); };
        addAndMakeVisible(breakButton); breakButton.setButtonText("Break");
        breakButton.onClick = [this] { requestSection(Varranger::breakSection); };
        for (int i = 0; i < introButtons.size(); ++i) {
            addAndMakeVisible(introButtons[(size_t)i]);
            introButtons[(size_t)i].setButtonText(juce::String("Intro ") + juce::String(i + 1));
            introButtons[(size_t)i].onClick = [this, i] { startInSection(Varranger::intro1 + i); };
        }
        for (int i = 0; i < endingButtons.size(); ++i) {
            addAndMakeVisible(endingButtons[(size_t)i]);
            endingButtons[(size_t)i].setButtonText(juce::String("Ending ") + juce::String(i + 1));
            endingButtons[(size_t)i].onClick = [this, i] { startInSection(Varranger::ending1 + i); };
        }
        addAndMakeVisible(tempo); tempo.setRange(40.0, 240.0, 1.0); tempo.setValue(100.0);
        tempo.setTextBoxStyle(juce::Slider::TextBoxRight, false, 70, 28); tempo.setTextValueSuffix(" BPM");
        tempo.onValueChange = [this] { styleBpm.store(tempo.getValue(), std::memory_order_release); };
        addAndMakeVisible(meter); meter.addItem("3/4", 3); meter.addItem("4/4", 4); meter.setSelectedId(4);
        meter.onChange = [this] {
            styleBeatsPerBar.store(meter.getSelectedId(), std::memory_order_release);
            styleStatus.setText(sectionDescription(styleSection.load()) + " · " + meter.getText(), juce::dontSendNotification);
        };
        addAndMakeVisible(styleMixerTitle); styleMixerTitle.setText("MEZCLADOR DE ESTILO", juce::dontSendNotification);
        for (int i = 0; i < stylePartNames.size(); ++i) {
            addAndMakeVisible(stylePartNames[(size_t)i]);
            stylePartNames[(size_t)i].setText(juce::String(stylePartLabels[i]), juce::dontSendNotification);
            addAndMakeVisible(stylePartGain[(size_t)i]);
            stylePartGain[(size_t)i].setSliderStyle(juce::Slider::LinearVertical);
            stylePartGain[(size_t)i].setRange(0.0, 100.0, 1.0);
            stylePartGain[(size_t)i].setValue(80.0);
            stylePartGainValue[(size_t)i].store(0.8f, std::memory_order_relaxed);
            stylePartGain[(size_t)i].setTextBoxStyle(juce::Slider::TextBoxBelow, false, 54, 20);
            stylePartGain[(size_t)i].setTextValueSuffix(" %");
            stylePartGain[(size_t)i].onValueChange = [this, i] {
                stylePartGainValue[(size_t)i].store((float)(stylePartGain[(size_t)i].getValue() / 100.0), std::memory_order_release);
            };
            addAndMakeVisible(stylePartMute[(size_t)i]);
            stylePartMute[(size_t)i].setButtonText("M"); stylePartMute[(size_t)i].setClickingTogglesState(true);
            stylePartMute[(size_t)i].onClick = [this, i] {
                stylePartMuted[(size_t)i].store(stylePartMute[(size_t)i].getToggleState(), std::memory_order_release);
            };
            addAndMakeVisible(stylePartSolo[(size_t)i]);
            stylePartSolo[(size_t)i].setButtonText("S"); stylePartSolo[(size_t)i].setClickingTogglesState(true);
            stylePartSolo[(size_t)i].onClick = [this, i] {
                stylePartSoloed[(size_t)i].store(stylePartSolo[(size_t)i].getToggleState(), std::memory_order_release);
            };
        }
        addAndMakeVisible(songName); songName.setTextToShowWhenEmpty("Nombre de la canción", juce::Colour(0xff9ca3af));
        addAndMakeVisible(songSave); songSave.setButtonText("Guardar canción"); songSave.onClick = [this] { saveSongbookEntry(); };
        addAndMakeVisible(songLoad); songLoad.setButtonText("Abrir canción"); songLoad.onClick = [this] { loadSongbookEntry(); };
        addAndMakeVisible(stemImport); stemImport.setButtonText("Añadir stem"); stemImport.onClick = [this] { chooseDrumStem(); };
        addAndMakeVisible(stemExport); stemExport.setButtonText("Exportar MIDI de batería"); stemExport.onClick = [this] { exportStemMidi(); };
        stemExport.setEnabled(false);
        addAndMakeVisible(stemType); stemType.addItem("Batería", 1); stemType.addItem("Bajo", 2); stemType.addItem("Guitarra", 3);
        stemType.addItem("Piano", 4); stemType.addItem("Otros", 5); stemType.addItem("Voz (excluir)", 6); stemType.setSelectedId(1);
        addAndMakeVisible(stemStatus); stemStatus.setText("Stems: importa un stem de batería ya separado (WAV o MP3)", juce::dontSendNotification);
        addAndMakeVisible(panic); panic.setButtonText("Pánico / Silenciar"); panic.onClick = [this] { requestPanic(); noteLabel.setText("Silenciado", juce::dontSendNotification); };
        addAndMakeVisible(audioStatus);
        addAndMakeVisible(soundfontStatus); soundfontStatus.setText("Sin SoundFont", juce::dontSendNotification);
        startTimerHz(20);
    }
    ~VarrangerPC() override {
        stopTimer();
        if (input) input->stop();
        shutdownAudio();
        if (activeSynth != nullptr) tsf_close(activeSynth);
        if (auto* pending = pendingSynth.exchange(nullptr)) tsf_close(pending);
        if (auto* retired = retiredSynth.exchange(nullptr)) tsf_close(retired);
        delete activeStyle;
        delete pendingStyle.exchange(nullptr);
        delete retiredStyle.exchange(nullptr);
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
            renderStyleTicks(info.numSamples);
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
        auto r=getLocalBounds().reduced(24); title.setBounds(r.removeFromTop(54)); subtitle.setBounds(r.removeFromTop(36)); r.removeFromTop(20);
        deviceLabel.setBounds(r.removeFromTop(28)); auto row=r.removeFromTop(42); inputs.setBounds(row.removeFromLeft(340)); scan.setBounds(row.removeFromLeft(105).reduced(4)); connect.setBounds(row.removeFromLeft(115).reduced(4)); audioSettings.setBounds(row.removeFromLeft(105).reduced(4));
        r.removeFromTop(14); auto sfRow=r.removeFromTop(38); soundfontButton.setBounds(sfRow.removeFromLeft(185)); styleFileButton.setBounds(sfRow.removeFromLeft(190));
        soundfontStatus.setBounds(sfRow.removeFromLeft(145)); styleFileStatus.setBounds(sfRow);
        r.removeFromTop(10); noteLabel.setBounds(r.removeFromTop(42)); chordStatus.setBounds(r.removeFromTop(34));
        auto styleRow = r.removeFromTop(42);
        styleStart.setBounds(styleRow.removeFromLeft(145).reduced(3));
        tempo.setBounds(styleRow.removeFromLeft(250).reduced(4)); meter.setBounds(styleRow.removeFromLeft(90).reduced(4));
        auto variationRow = r.removeFromTop(36);
        for (int i = 0; i < variationButtons.size(); ++i)
            variationButtons[(size_t)i].setBounds(variationRow.removeFromLeft(72).reduced(3));
        fillButton.setBounds(variationRow.removeFromLeft(62).reduced(3));
        breakButton.setBounds(variationRow.removeFromLeft(70).reduced(3));
        for (int i = 0; i < introButtons.size(); ++i)
            introButtons[(size_t)i].setBounds(variationRow.removeFromLeft(82).reduced(3));
        for (int i = 0; i < endingButtons.size(); ++i)
            endingButtons[(size_t)i].setBounds(variationRow.removeFromLeft(88).reduced(3));
        styleStatus.setBounds(r.removeFromTop(24)); styleMixerTitle.setBounds(r.removeFromTop(26));
        auto mixer = r.removeFromTop(140);
        for (int i = 0; i < stylePartNames.size(); ++i) {
            auto col = mixer.removeFromLeft(mixer.getWidth() / (stylePartNames.size() - i));
            stylePartNames[(size_t)i].setBounds(col.removeFromTop(22));
            stylePartGain[(size_t)i].setBounds(col.removeFromTop(92).reduced(6, 0));
            auto buttons = col.removeFromTop(26);
            stylePartMute[(size_t)i].setBounds(buttons.removeFromLeft(buttons.getWidth() / 2).reduced(2));
            stylePartSolo[(size_t)i].setBounds(buttons.reduced(2));
        }
        auto songRow = r.removeFromTop(38);
        songName.setBounds(songRow.removeFromLeft(330));
        songSave.setBounds(songRow.removeFromLeft(155).reduced(3));
        songLoad.setBounds(songRow.removeFromLeft(145).reduced(3));
        auto stemRow = r.removeFromTop(38);
        stemImport.setBounds(stemRow.removeFromLeft(190).reduced(3));
        stemExport.setBounds(stemRow.removeFromLeft(210).reduced(3));
        stemType.setBounds(stemRow.removeFromLeft(150).reduced(3));
        stemStatus.setBounds(r.removeFromTop(25));
        audioStatus.setBounds(r.removeFromTop(30)); audioLabel.setBounds(r.removeFromTop(44)); panic.setBounds(r.removeFromTop(46).removeFromLeft(220));
    }
private:
    static juce::String sectionDescription(int section) {
        if (section >= 0 && section <= 3) return juce::String("Main ") + juce::String::charToString((juce::juce_wchar)('A' + section));
        if (section >= Varranger::intro1 && section <= Varranger::intro3) return juce::String("Intro ") + juce::String(section - Varranger::intro1 + 1);
        if (section >= Varranger::ending1 && section <= Varranger::ending3) return juce::String("Ending ") + juce::String(section - Varranger::ending1 + 1);
        if (section >= Varranger::fillA && section <= Varranger::fillD) return juce::String("Fill a Main ") + juce::String::charToString((juce::juce_wchar)('A' + section - Varranger::fillA));
        return section == Varranger::breakSection ? "Break" : "Estilo";
    }
    void selectMainVariation(int variation) {
        variation = juce::jlimit(0, 3, variation);
        mainVariation.store(variation, std::memory_order_release);
        for (int i = 0; i < variationButtons.size(); ++i)
            variationButtons[(size_t)i].setToggleState(i == variation, juce::dontSendNotification);
    }
    bool importedStyleAllowsSection(int section) {
        if (loadedStyleFormat == Varranger::YamahaStyleFormat::Unknown) return true;
        if (section > 1) {
            styleStatus.setText("Los estilos .sty solo tienen Main A/B disponibles en esta versión", juce::dontSendNotification);
            return false;
        }
        if (section == 1 && !loadedStyleHasMainB.load(std::memory_order_acquire)) {
            styleStatus.setText("Este estilo no contiene Main B", juce::dontSendNotification);
            return false;
        }
        return true;
    }
    void requestSection(int section) {
        if (!importedStyleAllowsSection(section)) {
            selectMainVariation(mainVariation.load(std::memory_order_acquire));
            return;
        }
        if (section >= 0 && section <= 3) selectMainVariation(section);
        if (loadedStyleFormat != Varranger::YamahaStyleFormat::Unknown) {
            if (stylePlaying.load(std::memory_order_acquire)) {
                pendingStyleSection.store(section, std::memory_order_release);
                styleStatus.setText(sectionDescription(section) + " (al próximo compás)", juce::dontSendNotification);
            } else {
                styleSection.store(section, std::memory_order_release);
                styleStatus.setText(sectionDescription(section) + " · " + meter.getText(), juce::dontSendNotification);
            }
        } else if (stylePlaying.load(std::memory_order_acquire)) {
            pendingStyleSection.store(section, std::memory_order_release);
            styleStatus.setText(sectionDescription(section) + " (al próximo compás)", juce::dontSendNotification);
        } else {
            styleSection.store(section, std::memory_order_release);
            styleStatus.setText(sectionDescription(section) + " · " + meter.getText(), juce::dontSendNotification);
        }
    }
    void startInSection(int section) {
        if (!importedStyleAllowsSection(section)) return;
        if (section >= Varranger::intro1 && section <= Varranger::intro3)
            selectMainVariation(Varranger::variationA);
        if (loadedSoundfontName.isEmpty()) {
            styleStatus.setText("Carga un SoundFont para escuchar el acompañamiento", juce::dontSendNotification);
            return;
        }
        if (stylePlaying.load(std::memory_order_acquire)) {
            pendingStyleSection.store(section, std::memory_order_release);
        } else {
            styleSection.store(section, std::memory_order_release);
            pendingStyleSection.store(-1, std::memory_order_release);
            stylePlaying.store(true, std::memory_order_release);
        }
        styleStart.setButtonText("Detener estilo");
        styleStatus.setText(sectionDescription(section) + " · " + meter.getText(), juce::dontSendNotification);
    }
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
    void loadYamahaStyle() {
        if (styleChooser != nullptr) return;
        styleFileButton.setEnabled(false);
        styleFileStatus.setText("Selecciona un archivo de estilo...", juce::dontSendNotification);
        styleChooser = std::make_unique<juce::FileChooser>("Selecciona un estilo Yamaha", juce::File{}, "*.sty;*.prs;*.bcs;*.sst");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        styleChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis == nullptr) return;
                safeThis->loadYamahaStyleFile(chooser.getResult());
                juce::MessageManager::callAsync([safeThis] {
                    if (safeThis != nullptr) {
                        safeThis->styleChooser.reset();
                        safeThis->styleFileButton.setEnabled(true);
                    }
                });
            });
    }
    void loadYamahaStyleFile(const juce::File& file) {
        if (file == juce::File{}) {
            styleFileStatus.setText("Carga de estilo cancelada", juce::dontSendNotification);
            return;
        }
        if (stylePlaying.load(std::memory_order_acquire)) {
            styleFileStatus.setText("Detén el acompañamiento antes de cambiar de estilo", juce::dontSendNotification);
            return;
        }
        juce::FileInputStream stream(file);
        if (!stream.openedOk() || stream.getTotalLength() < 0 || stream.getTotalLength() > 64 * 1024 * 1024) {
            styleFileStatus.setText("No se pudo leer el archivo o supera 64 MB", juce::dontSendNotification);
            return;
        }
        juce::MemoryBlock bytes;
        stream.readIntoMemoryBlock(bytes);
        const auto info = Varranger::inspectYamahaStyle(
            static_cast<const std::uint8_t*>(bytes.getData()), bytes.getSize());
        if (!info) {
            styleFileStatus.setText(juce::String(info.error), juce::dontSendNotification);
            return;
        }
        std::uint32_t sectionStart = 0, sectionEnd = 0;
        if (!Varranger::findYamahaStyleSection(info, "Main A", sectionStart, sectionEnd)) {
            styleFileStatus.setText("Estilo válido, pero no contiene Main A reproducible", juce::dontSendNotification);
            return;
        }
        const bool hasMainB = Varranger::findYamahaStyleSection(info, "Main B", sectionStart, sectionEnd);
        loadedStyleHasMainB.store(hasMainB, std::memory_order_release);
        importedStyleActive.store(true, std::memory_order_release);
        selectMainVariation(Varranger::variationA);
        styleSection.store(Varranger::variationA, std::memory_order_release);
        pendingStyleSection.store(-1, std::memory_order_release);
        loadedStyleName = file.getFileNameWithoutExtension();
        loadedStylePath = file;
        loadedStyleFormat = info.format;
        const auto formatName = info.format == Varranger::YamahaStyleFormat::SFF1 ? "SFF1" : "SFF2";
        styleFileStatus.setText(juce::String(loadedStyleName + " · " + formatName + " · ")
            + juce::String((int)info.markers.size()) + " marcas", juce::dontSendNotification);
        styleStatus.setText(hasMainB ? "Estilo importado; Main A/B; reglas CASM pendientes"
                                     : "Estilo importado; Main A; reglas CASM pendientes", juce::dontSendNotification);
        auto* copy = new Varranger::YamahaStyleInfo(info);
        if (auto* superseded = pendingStyle.exchange(copy, std::memory_order_acq_rel)) delete superseded;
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
        loadedSoundfontPath = file;
        soundfontStatus.setText("Cargado: " + loadedSoundfontName, juce::dontSendNotification);
    }
    void saveSongbookEntry() {
        if (songChooser != nullptr) return;
        songSave.setEnabled(false);
        songChooser = std::make_unique<juce::FileChooser>("Guardar canción de VarrangerPC",
            juce::File::getSpecialLocation(juce::File::userDocumentsDirectory).getChildFile(songName.getText().isEmpty()
                ? "Nueva canción.vpcsong" : songName.getText() + ".vpcsong"), "*.vpcsong");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        songChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis != nullptr) {
                    const auto file = chooser.getResult();
                    if (file != juce::File{}) safeThis->writeSongbookEntry(file);
                    safeThis->songChooser.reset();
                    safeThis->songSave.setEnabled(true);
                }
            });
    }
    void writeSongbookEntry(const juce::File& file) {
        juce::XmlElement entry("VarrangerPCSong");
        entry.setAttribute("version", 1);
        entry.setAttribute("name", songName.getText().isEmpty() ? file.getFileNameWithoutExtension() : songName.getText());
        entry.setAttribute("tempo", styleBpm.load(std::memory_order_acquire));
        entry.setAttribute("meter", styleBeatsPerBar.load(std::memory_order_acquire));
        entry.setAttribute("variation", mainVariation.load(std::memory_order_acquire));
        entry.setAttribute("stylePath", loadedStylePath.getFullPathName());
        entry.setAttribute("soundfontPath", loadedSoundfontPath.getFullPathName());
        auto* mix = entry.createNewChildElement("StyleMix");
        for (int i = 0; i < stylePartCount; ++i) {
            auto* part = mix->createNewChildElement("Part");
            part->setAttribute("index", i);
            part->setAttribute("gain", (double)stylePartGainValue[(size_t)i].load(std::memory_order_acquire));
            part->setAttribute("mute", stylePartMuted[(size_t)i].load(std::memory_order_acquire));
            part->setAttribute("solo", stylePartSoloed[(size_t)i].load(std::memory_order_acquire));
        }
        if (!file.replaceWithText(entry.toString()))
            styleStatus.setText("No se pudo guardar la canción", juce::dontSendNotification);
        else
            styleStatus.setText("Canción guardada: " + file.getFileName(), juce::dontSendNotification);
    }
    void loadSongbookEntry() {
        if (songChooser != nullptr) return;
        songLoad.setEnabled(false);
        songChooser = std::make_unique<juce::FileChooser>("Abrir canción de VarrangerPC", juce::File{}, "*.vpcsong");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        songChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis != nullptr) {
                    const auto file = chooser.getResult();
                    if (file != juce::File{}) safeThis->readSongbookEntry(file);
                    safeThis->songChooser.reset();
                    safeThis->songLoad.setEnabled(true);
                }
            });
    }
    void readSongbookEntry(const juce::File& file) {
        auto xml = juce::XmlDocument::parse(file);
        if (xml == nullptr || !xml->hasTagName("VarrangerPCSong")) {
            styleStatus.setText("Archivo de canción no válido", juce::dontSendNotification);
            return;
        }
        stylePlaying.store(false, std::memory_order_release);
        styleStopPending.store(true, std::memory_order_release);
        styleStart.setButtonText("Iniciar estilo");
        songName.setText(xml->getStringAttribute("name"), juce::dontSendNotification);
        tempo.setValue(xml->getDoubleAttribute("tempo", 100.0), juce::sendNotificationSync);
        const int beats = xml->getIntAttribute("meter", 4);
        meter.setSelectedId(beats == 3 ? 3 : 4, juce::sendNotificationSync);
        const int selectedVariation = juce::jlimit(0, 3, xml->getIntAttribute("variation", 0));
        selectMainVariation(selectedVariation);
        styleSection.store(selectedVariation, std::memory_order_release);
        if (auto* mix = xml->getChildByName("StyleMix")) {
            for (auto* part = mix->getFirstChildElement(); part != nullptr; part = part->getNextElement()) {
                const int index = part->getIntAttribute("index", -1);
                if (index < 0 || index >= stylePartCount) continue;
                const double gain = juce::jlimit(0.0, 1.0, part->getDoubleAttribute("gain", 0.8));
                stylePartGain[(size_t)index].setValue(gain * 100.0, juce::sendNotificationSync);
                const bool muted = part->getBoolAttribute("mute", false);
                const bool soloed = part->getBoolAttribute("solo", false);
                stylePartMute[(size_t)index].setToggleState(muted, juce::dontSendNotification);
                stylePartSolo[(size_t)index].setToggleState(soloed, juce::dontSendNotification);
                stylePartMuted[(size_t)index].store(muted, std::memory_order_release);
                stylePartSoloed[(size_t)index].store(soloed, std::memory_order_release);
            }
        }
        const auto stylePath = juce::File(xml->getStringAttribute("stylePath"));
        if (stylePath.existsAsFile()) loadYamahaStyleFile(stylePath);
        else if (stylePath != juce::File{}) styleFileStatus.setText("No se encontró el archivo de estilo guardado", juce::dontSendNotification);
        const auto sfPath = juce::File(xml->getStringAttribute("soundfontPath"));
        if (sfPath.existsAsFile()) loadSoundfontFile(sfPath);
        else if (sfPath != juce::File{}) soundfontStatus.setText("No se encontró el SoundFont guardado", juce::dontSendNotification);
        styleStatus.setText("Ajustes de canción cargados: " + songName.getText(), juce::dontSendNotification);
    }
    void chooseDrumStem() {
        if (stemChooser != nullptr) return;
        stemImport.setEnabled(false);
        stemChooser = std::make_unique<juce::FileChooser>("Importa un stem ya separado", juce::File{}, "*.wav;*.mp3");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        stemChooser->launchAsync(juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis != nullptr) {
                    const auto file = chooser.getResult();
                    if (file != juce::File{}) safeThis->analyzeDrumStemFile(file);
                    safeThis->stemChooser.reset();
                    safeThis->stemImport.setEnabled(true);
                }
            });
    }
    void analyzeDrumStemFile(const juce::File& file) {
        const int type = stemType.getSelectedId();
        auto duplicate = std::find_if(stemSources.begin(), stemSources.end(), [&file](const StemSource& s) { return s.path == file; });
        if (duplicate == stemSources.end()) stemSources.push_back({file, type});
        else duplicate->category = type;
        if (type == 6) {
            if (stemSourcePath == file) { stemAnalysis = {}; stemExport.setEnabled(false); }
            stemStatus.setText("Voz importada y excluida del acompañamiento · "
                + juce::String((int)stemSources.size()) + " stems", juce::dontSendNotification);
            return;
        }
        if (type != 1) {
            stemStatus.setText(file.getFileName() + " · stem importado para análisis posterior · "
                + juce::String((int)stemSources.size()) + " stems", juce::dontSendNotification);
            return;
        }
        stemAnalysis = {};
        stemExport.setEnabled(false);
        juce::AudioFormatManager formats;
        formats.registerBasicFormats();
        auto reader = std::unique_ptr<juce::AudioFormatReader>(formats.createReaderFor(file));
        if (reader == nullptr) {
            stemStatus.setText("No se pudo decodificar. Prueba un WAV PCM sin comprimir.", juce::dontSendNotification);
            return;
        }
        if (reader->sampleRate < 8000.0 || reader->sampleRate > 192000.0 || reader->lengthInSamples <= 0) {
            stemStatus.setText("Frecuencia o duración de audio no válida", juce::dontSendNotification);
            return;
        }
        const juce::int64 maxSamples = (juce::int64)(reader->sampleRate * 300.0);
        const int samples = (int)juce::jmin<juce::int64>(reader->lengthInSamples, maxSamples);
        juce::AudioBuffer<float> pcm(1, samples);
        if (!reader->read(&pcm, 0, samples, 0, true, true)) {
            stemStatus.setText("No se pudo leer el audio del stem", juce::dontSendNotification);
            return;
        }
        std::vector<float> mono((size_t)samples);
        std::copy(pcm.getReadPointer(0), pcm.getReadPointer(0) + samples, mono.begin());
        stemAnalysis = Varranger::analyzeDrumStem(mono, reader->sampleRate);
        if (!stemAnalysis.ok) {
            stemStatus.setText("No se detectaron golpes claros. Revisa que sea un stem de batería separado.", juce::dontSendNotification);
            stemExport.setEnabled(false);
            return;
        }
        stemSourcePath = file;
        stemExport.setEnabled(true);
        stemStatus.setText(file.getFileName() + " · " + juce::String(stemAnalysis.tempoBpm, 0)
            + " BPM estimados · " + juce::String((int)stemAnalysis.drumHits.size())
            + " golpes heurísticos · GM canal 10 · " + juce::String((int)stemSources.size()) + " stems · experimental", juce::dontSendNotification);
    }
    void exportStemMidi() {
        if (!stemAnalysis.ok || midiChooser != nullptr) return;
        midiChooser = std::make_unique<juce::FileChooser>("Exportar transcripción MIDI",
            stemSourcePath.getSiblingFile(stemSourcePath.getFileNameWithoutExtension() + "_drums.mid"), "*.mid");
        juce::Component::SafePointer<VarrangerPC> safeThis(this);
        midiChooser->launchAsync(juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles
                                 | juce::FileBrowserComponent::warnAboutOverwriting,
            [safeThis](const juce::FileChooser& chooser) {
                if (safeThis != nullptr) {
                    const auto file = chooser.getResult();
                    if (file != juce::File{}) safeThis->writeStemMidi(file);
                    safeThis->midiChooser.reset();
                }
            });
    }
    void writeStemMidi(const juce::File& file) {
        juce::MidiMessageSequence sequence;
        const auto micros = (int)std::lround(60000000.0 / stemAnalysis.tempoBpm);
        sequence.addEvent(juce::MidiMessage::tempoMetaEvent(micros), 0.0);
        for (const auto& hit : stemAnalysis.drumHits) {
            sequence.addEvent(juce::MidiMessage::noteOn(10, hit.note, hit.velocity), (double)hit.tick);
            sequence.addEvent(juce::MidiMessage::noteOff(10, hit.note), (double)(hit.tick + 60));
        }
        sequence.updateMatchedPairs();
        juce::MidiFile midi;
        midi.setTicksPerQuarterNote(480);
        midi.addTrack(sequence);
        auto output = file.createOutputStream();
        if (output == nullptr || !output->openedOk()) {
            stemStatus.setText("No se pudo crear el archivo MIDI", juce::dontSendNotification);
            return;
        }
        output->setPosition(0); output->truncate();
        if (midi.writeTo(*output)) stemStatus.setText("MIDI exportado: " + file.getFileName(), juce::dontSendNotification);
        else stemStatus.setText("Falló la escritura del archivo MIDI", juce::dontSendNotification);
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
        if (stylePlaying.exchange(false, std::memory_order_acq_rel)) {
            styleStopPending.store(true, std::memory_order_release);
            styleStart.setButtonText("Iniciar estilo");
            styleStatus.setText("Acompañamiento detenido por pánico", juce::dontSendNotification);
        }
        panicRequested.store(true, std::memory_order_release);
    }
    void timerCallback() override {
        const bool playing = stylePlaying.load(std::memory_order_acquire);
        const auto transportText = playing ? juce::String("Detener estilo") : juce::String("Iniciar estilo");
        if (styleStart.getButtonText() != transportText) styleStart.setButtonText(transportText);
        if (endingCompleted.exchange(false, std::memory_order_acq_rel))
            styleStatus.setText("Ending completado · acompañamiento detenido", juce::dontSendNotification);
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
        if (chord) {
            styleRoot.store(chord.rootPitchClass, std::memory_order_release);
            const bool diminishedOrAugmented = chord.name.find("dim") != std::string::npos
                || chord.name.find("aug") != std::string::npos;
            const bool minor = !diminishedOrAugmented
                && (chord.name.find(" m") != std::string::npos
                    || chord.name.find("m7") != std::string::npos
                    || chord.name.find("m7b5") != std::string::npos);
            styleMinor.store(minor, std::memory_order_release);
        }
        auto* audio = deviceManager.getCurrentAudioDevice();
        audioStatus.setText(audio != nullptr ? "Salida de audio: " + audio->getName() : "Salida de audio: sin dispositivo activo · pulsa Audio...", juce::dontSendNotification);
        if (auto* retired = retiredSynth.exchange(nullptr, std::memory_order_acq_rel)) tsf_close(retired);
        if (auto* retired = retiredStyle.exchange(nullptr, std::memory_order_acq_rel)) delete retired;
    }
    void renderStyleTicks(int samplesInBlock) {
        if (auto* replacement = pendingStyle.exchange(nullptr, std::memory_order_acq_rel)) {
            if (activeStyle != nullptr) retiredStyle.store(activeStyle, std::memory_order_release);
            activeStyle = replacement;
            audioStyleSection = -1;
        }
        if (!stylePlaying.load(std::memory_order_acquire)) {
            if (styleStopPending.exchange(false, std::memory_order_acq_rel)) {
                if (lastBassNote >= 0) tsf_channel_note_off(activeSynth, 10, lastBassNote);
                for (const int note : lastChordNotes) if (note >= 0) tsf_channel_note_off(activeSynth, 11, note);
                lastBassNote = -1;
                lastChordNotes = {{-1, -1, -1}};
            }
            styleSamplesUntilTick = 0;
            styleWasPlaying = false;
            return;
        }
        if (!styleWasPlaying) {
            styleSamplesUntilTick = 0;
            styleTickInBar = 0;
            styleCursorTick = 0;
            prepareSectionExit(styleSection.load(std::memory_order_acquire));
            styleWasPlaying = true;
        }
        styleSamplesUntilTick -= samplesInBlock;
        const double sr = sampleRate.load(std::memory_order_relaxed);
        const double bpm = styleBpm.load(std::memory_order_relaxed);
        const int samplesPerEighth = juce::jmax(1, (int)std::llround(sr * 30.0 / bpm));
        const int beats = styleBeatsPerBar.load(std::memory_order_relaxed);
        while (styleSamplesUntilTick <= 0) {
            playStyleTick(styleTickInBar, beats);
            styleTickInBar = (styleTickInBar + 1) % (beats * 2);
            if (styleTickInBar == 0) applySectionAtBarBoundary();
            if (!stylePlaying.load(std::memory_order_acquire)) break;
            styleSamplesUntilTick += samplesPerEighth;
        }
    }
    void applySectionAtBarBoundary() {
        if (sectionAfterBar >= 0) {
            styleSection.store(sectionAfterBar, std::memory_order_release);
            sectionAfterBar = -1;
        }
        if (stopAfterBar) {
            stopAfterBar = false;
            stylePlaying.store(false, std::memory_order_release);
            styleStopPending.store(true, std::memory_order_release);
            endingCompleted.store(true, std::memory_order_release);
        }
        const int requested = pendingStyleSection.exchange(-1, std::memory_order_acq_rel);
        if (requested < 0 || !stylePlaying.load(std::memory_order_acquire)) return;

        const int current = styleSection.load(std::memory_order_relaxed);
        if (requested >= 0 && requested <= 3 && current >= 0 && current <= 3 && requested != current) {
            if (importedStyleActive.load(std::memory_order_acquire)) {
                styleSection.store(requested, std::memory_order_release);
                return;
            }
            sectionAfterBar = requested;
            styleSection.store(Varranger::fillA + requested, std::memory_order_release);
        } else {
            styleSection.store(requested, std::memory_order_release);
            prepareSectionExit(requested);
        }
    }
    void prepareSectionExit(int section) {
        const auto exit = Varranger::sectionExitAfterBar(section, mainVariation.load(std::memory_order_acquire));
        sectionAfterBar = exit.nextSection;
        stopAfterBar = exit.stop;
    }
    void playStyleTick(int tick, int beatsPerBar) {
        if (activeStyle != nullptr) {
            playImportedStyleTick();
            return;
        }
        const int section = styleSection.load(std::memory_order_relaxed);
        auto pattern = Varranger::basicStyleTick(tick, beatsPerBar, section);
        if (activeSynth == nullptr) return;

        const float drumGain = getStylePartGain(9);
        if (pattern.kick && stylePartIsAudible(9)) tsf_channel_note_on(activeSynth, 9, 36, 0.88f * drumGain);
        if (pattern.snare && stylePartIsAudible(9)) tsf_channel_note_on(activeSynth, 9, 38, 0.78f * drumGain);
        if (pattern.hiHat && stylePartIsAudible(9)) tsf_channel_note_on(activeSynth, 9, (tick % 4 == 0 ? 42 : 44), 0.45f * drumGain);

        if (pattern.bass) {
            if (lastBassNote >= 0) tsf_channel_note_off(activeSynth, 10, lastBassNote);
            const int root = styleRoot.load(std::memory_order_relaxed);
            lastBassNote = root >= 0 ? 36 + root : 36;
            if (section == 1 && tick == 8) lastBassNote += 7;
            if (stylePartIsAudible(10)) tsf_channel_note_on(activeSynth, 10, lastBassNote, 0.72f * getStylePartGain(10));
        }
        if (pattern.chord) {
            for (const int note : lastChordNotes) if (note >= 0) tsf_channel_note_off(activeSynth, 11, note);
            const int root = styleRoot.load(std::memory_order_relaxed);
            if (root >= 0) {
                const auto voicing = Varranger::chordVoicing(root, styleMinor.load(std::memory_order_relaxed), section);
                for (size_t i = 0; i < voicing.size(); ++i) {
                    lastChordNotes[i] = 60 + voicing[i];
                    if (stylePartIsAudible(11)) tsf_channel_note_on(activeSynth, 11, lastChordNotes[i], (i == 0 ? 0.40f : 0.32f) * getStylePartGain(11));
                }
            }
        }
    }
    void beginImportedSection(int section) {
        audioStyleSection = section;
        const std::string markerName = section == 0 ? "Main A" : "Main B";
        if (!Varranger::findYamahaStyleSection(*activeStyle, markerName, styleSectionStart, styleSectionEnd)) {
            styleSectionStart = styleSectionEnd = 0;
            importedEventIndex = activeStyle->events.size();
            return;
        }
        styleCursorTick = 0;
        importedEventIndex = (size_t)(std::lower_bound(activeStyle->events.begin(), activeStyle->events.end(),
            styleSectionStart, [](const Varranger::StyleMidiEvent& event, std::uint32_t target) { return event.tick < target; })
            - activeStyle->events.begin());
    }
    void playImportedStyleTick() {
        const int section = styleSection.load(std::memory_order_relaxed);
        if (audioStyleSection != section) beginImportedSection(section);
        if (styleSectionEnd <= styleSectionStart || importedEventIndex >= activeStyle->events.size()) return;
        const std::uint32_t songTick = styleSectionStart + styleCursorTick;
        while (importedEventIndex < activeStyle->events.size()
               && activeStyle->events[importedEventIndex].tick <= songTick
               && activeStyle->events[importedEventIndex].tick < styleSectionEnd) {
            const auto& event = activeStyle->events[importedEventIndex++];
            const int channel = event.status & 0x0f;
            const int type = event.status & 0xf0;
            const bool isNoteOn = type == 0x90 && event.data2 != 0;
            if (isNoteOn && !stylePartIsAudible(channel)) continue;
            const int shift = channel == 9 ? 0 : styleRoot.load(std::memory_order_relaxed);
            if (type == 0x90 && event.data2 != 0) {
                const int applied = shift < 0 ? 0 : shift;
                styleNoteShift[(size_t)channel][event.data1] = applied;
                const int note = juce::jlimit(0, 127, (int)event.data1 + applied);
                tsf_channel_note_on(activeSynth, channel, note, event.data2 / 127.0f * getStylePartGain(channel));
            } else if (type == 0x80 || (type == 0x90 && event.data2 == 0)) {
                const int note = juce::jlimit(0, 127, (int)event.data1 + styleNoteShift[(size_t)channel][event.data1]);
                tsf_channel_note_off(activeSynth, channel, note);
                styleNoteShift[(size_t)channel][event.data1] = 0;
            }
            else if (type == 0xc0) tsf_channel_set_presetnumber(activeSynth, channel, event.data1, channel == 9);
            else if (type == 0xb0 && event.data1 == 7) tsf_channel_set_volume(activeSynth, channel, event.data2 / 127.0f);
            else if (type == 0xb0 && event.data1 == 10) tsf_channel_set_pan(activeSynth, channel, (event.data2 - 64) / 64.0f);
        }
        styleCursorTick += juce::jmax(1, (int)activeStyle->ticksPerQuarter / 2);
        if (styleCursorTick >= styleSectionEnd - styleSectionStart) {
            styleCursorTick = 0;
            importedEventIndex = (size_t)(std::lower_bound(activeStyle->events.begin(), activeStyle->events.end(),
                styleSectionStart, [](const Varranger::StyleMidiEvent& event, std::uint32_t target) { return event.tick < target; })
                - activeStyle->events.begin());
        }
    }
    static int stylePartForChannel(int channel) {
        if (channel == 9) return 0; // Rhythm 1
        if (channel == 8) return 1; // Rhythm 2
        if (channel == 10) return 2; // Bass
        if (channel == 11) return 3; // Chord 1
        if (channel == 12) return 4; // Chord 2
        if (channel == 13) return 5; // Pad
        if (channel == 14) return 6; // Phrase 1
        if (channel == 15) return 7; // Phrase 2
        return channel % 8;
    }
    float getStylePartGain(int channel) const {
        return stylePartGainValue[(size_t)stylePartForChannel(channel)].load(std::memory_order_relaxed);
    }
    bool stylePartIsAudible(int channel) const {
        const int part = stylePartForChannel(channel);
        bool anySolo = false;
        for (const auto& solo : stylePartSoloed) anySolo = anySolo || solo.load(std::memory_order_relaxed);
        if (anySolo) return stylePartSoloed[(size_t)part].load(std::memory_order_relaxed);
        return !stylePartMuted[(size_t)part].load(std::memory_order_relaxed);
    }
    static juce::String noteName(int n) {
        static const char* names[] = {"Do", "Do#", "Re", "Re#", "Mi", "Fa", "Fa#", "Sol", "Sol#", "La", "La#", "Si"};
        return juce::String(names[n % 12]) + juce::String(n / 12 - 1);
    }
    struct MidiEvent { juce::uint8 status, data1, data2; };
    static constexpr size_t midiQueueCapacity = 1024;
    juce::Label title, subtitle, deviceLabel, audioLabel, noteLabel, chordStatus, styleStatus, audioStatus, soundfontStatus, styleFileStatus, styleMixerTitle;
    juce::ComboBox inputs, meter, stemType;
    juce::TextButton scan, connect, audioSettings, soundfontButton, styleFileButton, panic, styleStart, fillButton, breakButton, songSave, songLoad;
    std::array<juce::TextButton, 4> variationButtons;
    std::array<juce::TextButton, 3> introButtons, endingButtons;
    juce::TextButton stemImport, stemExport;
    juce::TextEditor songName;
    juce::Slider tempo;
    static constexpr int stylePartCount = 8;
    static constexpr const char* stylePartLabels[stylePartCount] = {"RHY1", "RHY2", "BASS", "CHD1", "CHD2", "PAD", "PHR1", "PHR2"};
    std::array<juce::Label, stylePartCount> stylePartNames;
    std::array<juce::Slider, stylePartCount> stylePartGain;
    std::array<juce::TextButton, stylePartCount> stylePartMute, stylePartSolo;
    std::array<std::atomic<float>, stylePartCount> stylePartGainValue{};
    std::array<std::atomic<bool>, stylePartCount> stylePartMuted{}, stylePartSoloed{};
    std::unique_ptr<juce::MidiInput> input;
    std::array<std::atomic<bool>,128> held{};
    std::array<MidiEvent, midiQueueCapacity> midiQueue{};
    std::atomic<uint32_t> midiWrite{0}, midiRead{0};
    std::atomic<bool> panicRequested{false};
    std::atomic<bool> stylePlaying{false}, styleMinor{false}, styleStopPending{false};
    std::atomic<double> styleBpm{100.0};
    std::atomic<int> styleBeatsPerBar{4};
    std::atomic<int> styleRoot{-1}, styleSection{0};
    std::atomic<int> mainVariation{Varranger::variationA}, pendingStyleSection{-1};
    std::atomic<bool> endingCompleted{false};
    std::atomic<bool> loadedStyleHasMainB{false};
    std::atomic<bool> importedStyleActive{false};
    int styleSamplesUntilTick = 0, styleTickInBar = 0, lastBassNote = -1;
    bool styleWasPlaying = false;
    int sectionAfterBar = -1;
    bool stopAfterBar = false;
    int audioStyleSection = -1;
    std::uint32_t styleSectionStart = 0, styleSectionEnd = 0, styleCursorTick = 0;
    size_t importedEventIndex = 0;
    std::array<std::array<int, 128>, 16> styleNoteShift{};
    std::array<int, 3> lastChordNotes{{-1, -1, -1}};
    std::array<double,128> phase{};
    std::vector<float> soundfontBuffer;
    std::atomic<tsf*> pendingSynth{nullptr}, retiredSynth{nullptr};
    tsf* activeSynth = nullptr; // owned by the audio thread after activation
    std::atomic<Varranger::YamahaStyleInfo*> pendingStyle{nullptr}, retiredStyle{nullptr};
    Varranger::YamahaStyleInfo* activeStyle = nullptr; // owned by audio thread after activation
    std::atomic<double> sampleRate{44100.0};
    std::unique_ptr<juce::FileChooser> soundfontChooser;
    std::unique_ptr<juce::FileChooser> styleChooser;
    std::unique_ptr<juce::FileChooser> songChooser;
    std::unique_ptr<juce::FileChooser> stemChooser, midiChooser;
    juce::String loadedSoundfontName;
    juce::String loadedStyleName;
    juce::File loadedStylePath, loadedSoundfontPath;
    juce::File stemSourcePath;
    struct StemSource { juce::File path; int category = 1; };
    std::vector<StemSource> stemSources;
    juce::Label stemStatus;
    Varranger::StemAnalysisResult stemAnalysis;
    Varranger::YamahaStyleFormat loadedStyleFormat = Varranger::YamahaStyleFormat::Unknown;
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
