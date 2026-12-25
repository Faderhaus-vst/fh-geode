// Messprogramm für FH Geode - läuft im Release-CI, Release nur wenn alles grün ist.
#include "GeodeDsp.h"
#include "PbTest.h"

using pbtest::fmt;
using S = GeodeDsp::Settings;

namespace
{
    constexpr double sr = 48000.0;

    S wetOnly()
    {
        S s;
        s.mix = 1.0f; s.drift = 0.0f; s.spread = 0.0f; s.chord = 0; s.root = 9; s.octave = 1;   // A4 = 440 Hz... Oktave 3 + 1
        return s;
    }

    void run (GeodeDsp& d, pbtest::Buffer& b, const S& s, int block = 256)
    {
        for (int i = 0; i < b.getNumSamples(); i += block)
        {
            const int n = juce::jmin (block, b.getNumSamples() - i);
            pbtest::Buffer v (b.getArrayOfWritePointers(), b.getNumChannels(), i, n);
            d.process (v, s);
        }
    }

    pbtest::Buffer render (pbtest::Buffer x, const S& s, double rate = sr)
    {
        GeodeDsp d;
        d.prepare (rate, 512, x.getNumChannels());
        run (d, x, s);
        return x;
    }

    /** Pegel in dB nahe hz (größter Wert im Bereich +-2 Hz). */
    float db (const pbtest::Buffer& b, double hz, int start = 0, int length = -1, int ch = 0)
    {
        float m = 0.0f;
        for (double f = hz - 2.0; f <= hz + 2.0; f += 0.5) m = juce::jmax (m, pbtest::magnitudeAt (b, f, sr, ch, start, length));
        return pbtest::toDb (m);
    }
}

int main()
{
    pbtest::Report r ("FH Geode");
    const int sec = (int) sr;

    // Grundlagen
    {
        S s; s.motionDepth = 1.0f; s.scoop = 1.0f; s.shiftHz = 50.0f;
        r.check (pbtest::peak (render (pbtest::silence (0.5, sr), s)) < 1.0e-6f, "Stille bleibt still");
    }
    {
        S s; s.mix = 0.0f;
        const auto x = pbtest::noise (0.5, sr, 0.5f);
        auto y = render (x, s);
        for (int ch = 0; ch < 2; ++ch) y.addFrom (ch, 0, x, ch, 0, x.getNumSamples(), -1.0f);
        r.check (pbtest::peak (y) < 1.0e-6f, "Mix 0 %: Signal unveraendert, Latenz 0");
    }
    for (double rate : { 44100.0, 96000.0, 192000.0 })
    {
        S s; s.chord = 13; s.decayMs = 10000.0f; s.octave = 2; s.spread = 1.0f; s.drift = 1.0f; s.spacing = 1.0f; s.tilt = 6.0f; s.q = 8.0f; s.lowHz = 500.0f; s.highHz = 5000.0f; s.mix = 1.0f;
        const auto y = render (pbtest::noise (3.0, rate, 1.0f), s, rate);
        r.check (pbtest::allFinite (y) && pbtest::peak (y) <= 1.0f, "Extremwerte bei " + juce::String ((int) rate) + " Hz: gueltig, unter 0 dBFS (" + fmt (pbtest::peak (y)) + ")");
    }
    {
        const auto y = render (pbtest::noise (1.0, sr, 0.5f, 1), S {});
        r.check (pbtest::allFinite (y) && pbtest::rms (y) > 0.05f, "Mono laeuft");
    }

    // Stimmung: Rauschen klingt auf den Akkordtönen
    {
        auto s = wetOnly(); s.chord = 3; s.decayMs = 3000.0f;   // A-Moll: A, C, E
        const auto y = render (pbtest::noise (6.0, sr, 0.3f), s);
        const auto notes = GeodeDsp::voicing (s);
        float in = 0.0f, out = -200.0f;
        for (int n : notes) in = juce::jmin (in, db (y, GeodeDsp::noteToHz (n), 2 * sec, 4 * sec));
        for (int n : { notes[0] + 1, notes[0] + 2, notes[1] + 2, notes[2] + 2 }) out = juce::jmax (out, db (y, GeodeDsp::noteToHz (n), 2 * sec, 4 * sec));
        r.check (notes[0] == 69 && notes[1] == 72 && notes[2] == 76, "A-Moll: Noten A4 C5 E5");
        r.check (in > out + 15.0f, "Akkordtoene ueber Nachbartoenen: " + fmt (in - out, 1) + " dB");
    }

    // Abklingen und Attack
    for (float ms : { 300.0f, 2000.0f })
    {
        auto s = wetOnly(); s.decayMs = ms; s.highHz = 450.0f; s.q = 0.7f;
        auto x = pbtest::sine (440.0, 1.0, sr, 0.3f);
        x.setSize (2, 5 * sec, true, true);
        const auto y = render (x, s);
        const int len = (int) (ms * 0.001 * sr / 6), a = sec + len, b = sec + 4 * len;
        const float drop = pbtest::rmsDb (y, a, len / 2) - pbtest::rmsDb (y, b, len / 2);
        r.check (pbtest::near (drop, 30.0f, 2.5f), "Decay " + fmt (ms, 0) + " ms: halbe Zeit = " + fmt (drop, 1) + " dB (soll 30)");
    }
    {
        auto s = wetOnly(); s.attackMs = 500.0f; s.decayMs = 2000.0f; s.highHz = 450.0f;
        const auto y = render (pbtest::impulse (3 * sec), s);
        int best = 0; float m = 0.0f;
        for (int i = 0; i + 480 < 3 * sec; i += 480) if (pbtest::rms (y, i, 480) > m) { m = pbtest::rms (y, i, 480); best = i; }
        const float t = best * 1000.0f / (float) sr;
        r.check (t > 200.0f && t < 700.0f, "Attack 500 ms: Scheitel bei " + fmt (t, 0) + " ms");
        s.attackMs = 1.0f;
        const auto z = render (pbtest::impulse (sec), s);
        r.check (pbtest::rms (z, 0, 960) > 0.5f * pbtest::rms (z, 480, 960), "Attack 1 ms: sofort da");
    }

    // Pegel: verschiedenes Material etwa gleich laut
    {
        auto s = wetOnly(); s.chord = 2; s.decayMs = 1500.0f; s.root = 0; s.octave = 0;
        const auto n = pbtest::noise (5.0, sr, 0.2f);
        const float d1 = pbtest::rmsDb (render (n, s), 3 * sec) - pbtest::rmsDb (n, 3 * sec);
        const auto t = pbtest::sine (GeodeDsp::noteToHz (48), 5.0, sr, 0.2f);
        const float d2 = pbtest::rmsDb (render (t, s), 3 * sec) - pbtest::rmsDb (t, 3 * sec);
        r.check (std::abs (d1) < 2.0f && std::abs (d2) < 2.0f, "Pegel Effekt zu Eingang: Rauschen " + fmt (d1, 1) + " dB, Ton " + fmt (d2, 1) + " dB");
    }

    // Shift und Spacing
    {
        auto s = wetOnly(); s.decayMs = 4000.0f; s.shiftHz = 100.0f; s.highHz = 450.0f;
        const auto y = render (pbtest::sine (440.0, 4.0, sr, 0.3f), s);
        const float up = db (y, 540.0, 2 * sec), orig = db (y, 440.0, 2 * sec), mirror = db (y, 340.0, 2 * sec);
        r.check (up > orig + 30.0f && up > mirror + 30.0f, "Shift +100 Hz: 440 -> 540 Hz, Rest " + fmt (juce::jmax (orig, mirror) - up, 1) + " dB");
    }
    {
        auto s = wetOnly(); s.decayMs = 4000.0f; s.spacing = 0.5f;
        const auto y = render (pbtest::noise (6.0, sr, 0.3f), s);
        const double second = 440.0 * std::pow (2.0, 1.3);
        const float diff = db (y, second, 2 * sec) - db (y, 880.0, 2 * sec);
        r.check (diff > 12.0f, "Spacing +50 %: 2. Teilton bei " + fmt ((float) second, 0) + " Hz statt 880 (" + fmt (diff, 1) + " dB)");
    }

    // Filter und Scoop
    {
        auto s = wetOnly(); s.decayMs = 3000.0f; s.root = 9; s.octave = -1;    // A2 = 110 Hz
        const auto x = pbtest::noise (6.0, sr, 0.3f);
        const auto flat = render (x, s);
        s.lowHz = 440.0f;
        const auto cut = render (x, s);
        const float rel = (db (cut, 110.0, 2 * sec) - db (cut, 1320.0, 2 * sec)) - (db (flat, 110.0, 2 * sec) - db (flat, 1320.0, 2 * sec));
        r.check (rel < -20.0f && rel > -30.0f, "Low 440 Hz: 110 Hz um " + fmt (rel, 1) + " dB leiser (12 dB/Okt)");
    }
    {
        auto s = wetOnly(); s.mix = 0.0f; s.scoop = 1.0f;
        const auto x = pbtest::sine (440.0, 2.0, sr, 0.3f), o = pbtest::sine (550.0, 2.0, sr, 0.3f);
        const float on = pbtest::rmsDb (render (x, s), sec) - pbtest::rmsDb (x, sec), off = pbtest::rmsDb (render (o, s), sec) - pbtest::rmsDb (o, sec);
        r.check (on < -20.0f && off > -2.5f, "Scoop: Akkordton " + fmt (on, 1) + " dB, daneben " + fmt (off, 1) + " dB");
    }

    // Motion
    {
        auto s = wetOnly(); s.decayMs = 3000.0f; s.motionDepth = 1.0f; s.motionShape = 0.5f; s.motionUnison = 1.0f; s.motionRate = 4.0f;
        const auto y = render (pbtest::noise (5.0, sr, 0.3f), s);
        float lo = 10.0f, hi = 0.0f;
        for (int i = 3 * sec; i < 4 * sec; i += 480) { const float v = pbtest::rms (y, i, 480); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
        r.check (hi > 20.0f * lo, "Motion 100 %, Unison: Puls " + fmt (pbtest::toDb (hi / juce::jmax (lo, 1.0e-6f)), 0) + " dB tief");
    }

    // Arp: im Takt, ein Ton nach dem anderen
    {
        auto s = wetOnly(); s.chord = 2; s.root = 0; s.octave = 1; s.decayMs = 80.0f; s.arp = GeodeDsp::arpUp; s.arpBeats = 1.0; s.arpSeconds = 0.5; s.playing = true;
        GeodeDsp d; d.prepare (sr, 512, 2);
        auto y = pbtest::noise (3.0, sr, 0.3f);
        for (int i = 0; i + 256 <= y.getNumSamples(); i += 256)
        {
            pbtest::Buffer v (y.getArrayOfWritePointers(), 2, i, 256);
            s.ppq = i / sr * 2.0;
            d.process (v, s);
        }
        const double f[3] = { GeodeDsp::noteToHz (60), GeodeDsp::noteToHz (64), GeodeDsp::noteToHz (67) };
        bool ok = true;
        for (int step = 0; step < 3; ++step)
        {
            float e[3];
            for (int k = 0; k < 3; ++k) e[k] = db (y, f[k], (int) ((1.5 + step * 0.5) * sr) + 1000, 11000);
            for (int k = 0; k < 3; ++k) ok = ok && (k == step || e[step] > e[k] + 6.0f);
        }
        r.check (ok, "Arp Up im Takt: Schritt 1-2-3 = C E G");
    }

    // MIDI: gehaltene Note bestimmt den Ton, ohne Note klingt nichts nach
    {
        auto s = wetOnly(); s.midi = true; s.octave = 0; s.decayMs = 300.0f;
        GeodeDsp d; d.prepare (sr, 512, 2);
        auto a = pbtest::noise (1.0, sr, 0.3f);
        run (d, a, s);
        r.check (pbtest::peak (a) < 1.0e-5f, "MIDI ohne Note: Effekt still");
        const GeodeDsp::NoteEvent on { 0, 62, true }, offEvent { 0, 62, false };
        auto b = pbtest::noise (0.01, sr, 0.3f); d.process (b, s, &on, 1);
        auto c = pbtest::noise (2.0, sr, 0.3f); run (d, c, s);
        r.check (db (c, GeodeDsp::noteToHz (62), sec) > db (c, GeodeDsp::noteToHz (64), sec) + 12.0f, "MIDI D4: klingt auf D4");
        auto e = pbtest::noise (0.01, sr, 0.3f); d.process (e, s, &offEvent, 1);
        auto f = pbtest::noise (1.0, sr, 0.3f); run (d, f, s);
        r.check (pbtest::peak (f, sec * 3 / 4, sec / 4) < 1.0e-4f, "MIDI Note aus: klingt aus");
    }

    // Keine Knackser beim Umschalten (Sinus tief, alles unter 1 kHz: Sprünge wären groß)
    {
        GeodeDsp d; d.prepare (sr, 512, 2);
        auto s = wetOnly(); s.decayMs = 2000.0f; s.highHz = 400.0f; s.octave = 0;
        auto y = pbtest::sine (220.0, 4.0, sr, 0.3f);
        int block = 0;
        for (int i = 0; i + 256 <= y.getNumSamples(); i += 256, ++block)
        {
            if (block % 60 == 30) { s.chord = (s.chord + 3) % GeodeDsp::numChords; s.root = (s.root + 5) % 12; s.scoop = 1.0f - s.scoop; s.decayMs = s.decayMs > 1000 ? 200.0f : 2000.0f; s.mix = s.mix > 0.7f ? 0.5f : 1.0f; }
            pbtest::Buffer v (y.getArrayOfWritePointers(), 2, i, 256);
            d.process (v, s);
        }
        r.check (pbtest::maxStep (y) < 0.12f, "Umschalten ohne Knackser: groesster Sprung " + fmt (pbtest::maxStep (y), 3));
    }

    // Rechenzeit, schlimmster Fall
    {
        S s; s.chord = 13; s.decayMs = 8000.0f; s.drift = 1.0f; s.motionDepth = 1.0f; s.scoop = 1.0f; s.tilt = 2.0f; s.lowHz = 100.0f; s.highHz = 8000.0f;
        GeodeDsp d; d.prepare (sr, 512, 2);
        auto x = pbtest::noise (5.0, sr, 0.3f);
        const auto t0 = juce::Time::getMillisecondCounterHiRes();
        run (d, x, s);
        const float load = (float) (juce::Time::getMillisecondCounterHiRes() - t0) / 5000.0f * 100.0f;
        r.check (load < 25.0f, "Rechenzeit 7 Toene, alles an: " + fmt (load, 1) + " % eines Kerns");
    }

    return r.finish();
}
