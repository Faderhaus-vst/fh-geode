#pragma once

#include <juce_audio_basics/juce_audio_basics.h>
#include <array>
#include <atomic>
#include <vector>

/** DSP von FH Geode: stimmt beliebiges Material auf einen Akkord oder eine Skala. Latenz 0.

    Bis zu 8 Töne mit je 16 Teiltönen. Jeder Teilton ist ein komplexer Einpol-Resonator (ein mit der Tonfrequenz
    drehender, abklingender Zeiger). Das hält die Teile einfach:
      - Attack: zweiter, schneller abklingender Zeiger gleicher Frequenz wird abgezogen (Hüllkurve e^-t/d - e^-t/a)
      - Shift: die Summe der Zeiger ist ein analytisches Signal, eine Drehung verschiebt alle Frequenzen in Hz
      - Spacing: Teilton k liegt bei f0 * k^(1 + 0,6 * spacing); 0 % = harmonisch
      - Drift: jeder Teilton wandert langsam um seine Tonhöhe, links und rechts verschieden
      - Motion: Lautstärke-Bewegung je Teilton, Unison legt alle auf denselben Puls
      - Filter: Low/High/Q/Tilt wirken als Gewicht der Teiltöne; Scoop senkt die Akkordtöne im trockenen Signal ab
    Ein langsamer Pegelausgleich hält das Effektsignal etwa so laut wie den Eingang, ein Schutzbegrenzer unter 0 dBFS. */
class GeodeDsp
{
public:
    static constexpr int maxNotes = 8, numPartials = 16, total = maxNotes * numPartials, chunk = 32;
    static constexpr int numChords = 21;
    enum ArpMode { arpOff, arpUp, arpRandom, arpChord };

    struct Settings
    {
        int root = 0;              // 0..11 (C = 0)
        int chord = 2;             // 0..numChords-1
        int octave = 0;            // -2..2 (0 = Grundton in Oktave 3)
        float spread = 0.3f;       // 0..1: Töne über Oktaven und im Stereobild verteilen
        float attackMs = 1.0f;     // 1..2000
        float decayMs = 800.0f;    // 20..10000 (T60 des Grundtons)
        int arp = arpOff;
        double arpSeconds = 0.25;  // Schrittlänge
        double arpBeats = 0.0;     // > 0: im Takt (Viertel), arpSeconds muss dann dazu passen
        float spacing = 0.0f;      // -1..1
        float drift = 0.1f;        // 0..1
        float shiftHz = 0.0f;      // -500..500
        float motionRate = 2.0f;   // 0,05..20 Hz
        float motionDepth = 0.0f, motionShape = 0.3f, motionUnison = 0.0f;   // 0..1
        float lowHz = 20.0f, highHz = 20000.0f, q = 0.7f;
        float tilt = 0.0f;         // -6..6 dB/Okt um 1 kHz
        float scoop = 0.0f;        // 0..1
        float mix = 0.5f;          // 0..1
        float outputDb = 0.0f;
        bool midi = false;         // Töne kommen von gehaltenen MIDI-Noten
        // Transport (nur Arp im Takt)
        bool playing = false;
        double ppq = 0.0, bpm = 120.0;
    };

    struct NoteEvent { int sample; int note; bool on; };   // note < 0: alle Noten aus

    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void reset();
    void process (juce::AudioBuffer<float>&, const Settings&, const NoteEvent* events = nullptr, int numEvents = 0);

    static juce::StringArray chordKeys();
    static const std::vector<int>& chordIntervals (int chord);
    static double noteToHz (double note) { return 440.0 * std::pow (2.0, (note - 69.0) / 12.0); }
    static float limit (float x) noexcept;
    /** Gewicht eines Teiltons durch Low/High/Q/Tilt. */
    static float filterGain (double hz, const Settings&) noexcept;
    /** MIDI-Noten des Akkords mit Oktave und Spread, je Ton. */
    static std::vector<int> voicing (const Settings&);

    // Für die Anzeige (vom Audio-Thread geschrieben)
    struct View
    {
        std::array<std::atomic<float>, total> hz {}, level {};
        std::array<std::atomic<int>, maxNotes> note {};      // MIDI-Note oder -1
        std::array<std::atomic<float>, maxNotes> gate {};
    };
    const View& view() const noexcept { return viewData; }

private:
    struct Note
    {
        double pitch = 60.0, target = 60.0;
        int midi = -1;             // gehaltene bzw. gestimmte Note
        bool on = false;           // bekommt Eingangssignal
        float gate = 0.0f, pan = 0.0f, energy = 0.0f;
    };
    struct Notch { double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0; double s1[2] {}, s2[2] {}; double hz = 0; float depth = -1; };

    void updateNotes (const Settings&);
    void handleEvent (const NoteEvent&, const Settings&);
    void updateArp (const Settings&, int numSamples, double ppq);
    void updatePartials (const Settings&, int numSamples);
    void processChunk (const float* const* in, float* const* wet, int numCh, int n);
    void processScoop (float* const* dry, int numCh, int n, float amount);

    double fs = 44100.0;
    int channels = 2;
    bool fresh = true, lastMidi = false;
    Note notes[maxNotes];
    int arpStep = -1, arpNote = -1;
    double arpPhase = 0.0, gatePos = 0.0;

    // je Kanal und Teilton (Struktur aus Feldern, je 8 Bahnen)
    struct alignas (32) Bank
    {
        float cr[total] {}, ci[total] {}, ar[total] {}, ai[total] {};
        float zr[total] {}, zi[total] {}, yr[total] {}, yi[total] {};
        float w[total] {}, dw[total] {};
    };
    Bank bank[2];
    alignas (32) float in[total] {}, din[total] {};

    float phaseA[total] {}, rateA[total] {}, driftPhase[2][total] {}, driftRate[total] {};
    double motionPhase = 0.0, shiftPhase = 0.0;

    float re[2][chunk] {}, im[2][chunk] {};
    Notch notches[maxNotes * 4];
    bool scooping = false;

    float levelIn = 0.0f, levelWet = 0.0f, levelFast = 0.0f, levelGain = 0.5f;
    juce::SmoothedValue<float> mix { 0.5f }, scoop { 0.0f }, shift { 0.0f }, spacing { 0.0f }, drift { 0.0f };
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Multiplicative> output { 1.0f }, decay { 0.8f }, attack { 0.001f };
    juce::AudioBuffer<float> wetBuffer;
    View viewData;
};
