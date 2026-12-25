#include "GeodeDsp.h"

using namespace juce;

namespace
{
    constexpr double twoPi = MathConstants<double>::twoPi;
    constexpr double t60ToTau = 1.0 / 6.907755;   // T60 -> Zeitkonstante
    constexpr int lanes = 8;

    struct Chord { const char* key; std::vector<int> intervals; };

    // Reihenfolge nie ändern (gespeichert wird der Index), neue nur hinten anhängen
    const std::vector<Chord>& chords()
    {
        static const std::vector<Chord> list {
            { "chord.root",      { 0 } },
            { "chord.fifth",     { 0, 7 } },
            { "chord.major",     { 0, 4, 7 } },
            { "chord.minor",     { 0, 3, 7 } },
            { "Sus2",            { 0, 2, 7 } },
            { "Sus4",            { 0, 5, 7 } },
            { "chord.dim",       { 0, 3, 6 } },
            { "chord.aug",       { 0, 4, 8 } },
            { "chord.major7",    { 0, 4, 7, 11 } },
            { "chord.minor7",    { 0, 3, 7, 10 } },
            { "chord.dom7",      { 0, 4, 7, 10 } },
            { "chord.major9",    { 0, 4, 7, 11, 14 } },
            { "chord.minor9",    { 0, 3, 7, 10, 14 } },
            { "scale.major",     { 0, 2, 4, 5, 7, 9, 11 } },
            { "scale.minor",     { 0, 2, 3, 5, 7, 8, 10 } },
            { "scale.harmonic",  { 0, 2, 3, 5, 7, 8, 11 } },
            { "scale.dorian",    { 0, 2, 3, 5, 7, 9, 10 } },
            { "scale.phrygian",  { 0, 1, 3, 5, 7, 8, 10 } },
            { "scale.pentMajor", { 0, 2, 4, 7, 9 } },
            { "scale.pentMinor", { 0, 3, 5, 7, 10 } },
            { "scale.blues",     { 0, 3, 5, 6, 7, 10 } },
        };
        return list;
    }

    uint32 hash (uint32 x) noexcept
    {
        x ^= x >> 16; x *= 0x7feb352du; x ^= x >> 15; x *= 0x846ca68bu; x ^= x >> 16;
        return x;
    }
    float hash01 (uint32 x) noexcept { return (float) (hash (x) & 0xffffff) / 16777216.0f; }
}

StringArray GeodeDsp::chordKeys()
{
    StringArray keys;
    for (auto& c : chords()) keys.add (c.key);
    return keys;
}

const std::vector<int>& GeodeDsp::chordIntervals (int chord)
{
    return chords()[(size_t) jlimit (0, numChords - 1, chord)].intervals;
}

std::vector<int> GeodeDsp::voicing (const Settings& s)
{
    static constexpr float order[maxNotes] = { 0.0f, 0.5f, 1.0f, 0.25f, 0.75f, 0.5f, 1.0f, 0.25f };
    std::vector<int> out;
    int i = 0;
    for (int interval : chordIntervals (s.chord))
    {
        out.push_back (48 + s.root + 12 * s.octave + interval + 12 * roundToInt (2.0f * s.spread * order[i]));
        ++i;
    }
    return out;
}

float GeodeDsp::limit (float x) noexcept
{
    const float a = std::abs (x);
    if (a <= 0.8f) return x;
    const float over = (a - 0.8f) * 5.0f;
    return std::copysign (0.8f + 0.2f * over / (1.0f + over), x);
}

float GeodeDsp::filterGain (double hz, const Settings& s) noexcept
{
    double g = 1.0;
    const double iq2 = 1.0 / ((double) s.q * s.q);
    if (s.lowHz > 20.5f)
    {
        const double x2 = square (hz / s.lowHz);
        g *= x2 / std::sqrt (square (1.0 - x2) + x2 * iq2);
    }
    if (s.highHz < 19900.0f)
    {
        const double x2 = square (hz / s.highHz);
        g *= 1.0 / std::sqrt (square (1.0 - x2) + x2 * iq2);
    }
    if (s.tilt != 0.0f)
        g *= jmin (16.0, std::pow (hz / 1000.0, s.tilt / 6.0206));
    return (float) g;
}

//==============================================================================
void GeodeDsp::prepare (double sampleRate, int maxBlockSize, int numChannels)
{
    fs = sampleRate;
    channels = jlimit (1, 2, numChannels);
    wetBuffer.setSize (2, jmax (1, maxBlockSize));
    for (auto* v : { &mix, &scoop, &shift, &spacing, &drift }) v->reset (fs / chunk, 0.03);
    mix.reset (fs, 0.03);
    output.reset (fs, 0.03);
    decay.reset (fs / chunk, 0.05);
    attack.reset (fs / chunk, 0.05);
    reset();
}

void GeodeDsp::reset()
{
    for (auto& b : bank) b = Bank {};
    zeromem (in, sizeof (in));
    zeromem (din, sizeof (din));
    for (auto& n : notes) n = Note {};
    for (auto& n : notches) n = Notch {};
    for (int p = 0; p < total; ++p)
    {
        phaseA[p] = hash01 ((uint32) p + 1);
        rateA[p] = 0.35f * (hash01 ((uint32) p + 1000) - 0.5f);
        driftPhase[0][p] = hash01 ((uint32) p + 2000);
        driftPhase[1][p] = hash01 ((uint32) p + 3000);
        driftRate[p] = 0.06f + 0.25f * hash01 ((uint32) p + 4000);
    }
    motionPhase = shiftPhase = arpPhase = gatePos = 0.0;
    arpStep = arpNote = -1;
    levelIn = levelWet = levelFast = 0.0f;
    levelGain = 0.5f;
    scooping = false;
    fresh = true;
}

//==============================================================================
void GeodeDsp::updateNotes (const Settings& s)
{
    if (s.midi != lastMidi)
    {
        lastMidi = s.midi;
        for (auto& n : notes) n.on = false;
    }

    if (! s.midi)
    {
        const auto v = voicing (s);
        for (int i = 0; i < maxNotes; ++i)
        {
            auto& n = notes[i];
            n.on = i < (int) v.size();
            if (n.on)
            {
                n.midi = v[(size_t) i];
                n.target = n.midi;
            }
        }
    }
    else
        for (auto& n : notes)
            if (n.midi >= 0)
                n.target = n.midi + 12 * s.octave;

    for (int i = 0; i < maxNotes; ++i)
    {
        auto& n = notes[i];
        n.pan = i == 0 ? 0.0f : 0.8f * s.spread * ((i & 1) != 0 ? -1.0f : 1.0f) * (i < 3 ? 1.0f : 0.6f);
        if (fresh || (n.gate <= 0.0f && n.energy < 1.0e-9f))
            n.pitch = n.target;                                // klingt nichts: direkt stimmen
        else
            n.pitch += (n.target - n.pitch) * (1.0 - std::exp (-chunk / (0.02 * fs)));
    }
}

void GeodeDsp::handleEvent (const NoteEvent& e, const Settings& s)
{
    if (! s.midi) return;
    if (e.note < 0)
    {
        for (auto& n : notes) n.on = false;
        return;
    }
    if (! e.on)
    {
        for (auto& n : notes) if (n.midi == e.note) n.on = false;
        return;
    }
    // Gleiche Note weiterverwenden, sonst die leiseste freie Stimme, sonst die erste
    Note* best = nullptr;
    for (auto& n : notes) if (n.midi == e.note) best = &n;
    if (best == nullptr)
        for (auto& n : notes)
            if (! n.on && (best == nullptr || n.energy < best->energy)) best = &n;
    if (best == nullptr) best = &notes[0];
    best->midi = e.note;
    best->target = e.note + 12 * s.octave;
    best->on = true;
}

void GeodeDsp::updateArp (const Settings& s, int numSamples, double ppq)
{
    bool gates[maxNotes];
    for (int i = 0; i < maxNotes; ++i) gates[i] = notes[i].on;

    if (s.arp != arpOff)
    {
        const double seconds = jlimit (0.02, 20.0, s.arpSeconds);
        int step;
        if (s.arpBeats > 0.0 && s.playing)
        {
            const double pos = ppq / s.arpBeats;
            step = (int) ((int64) std::floor (pos) & 0x3fffffff);
            arpPhase = pos - std::floor (pos);
        }
        else
        {
            step = jmax (0, arpStep);
            if (arpPhase >= 1.0)
            {
                arpPhase -= std::floor (arpPhase);
                step = (step + 1) & 0x3fffffff;
            }
        }

        if (step != arpStep || arpNote < 0 || (s.arp != arpChord && ! notes[arpNote].on))
        {
            // klingende Töne nach Tonhöhe
            int order[maxNotes], count = 0;
            for (int i = 0; i < maxNotes; ++i)
                if (notes[i].on) order[count++] = i;
for (int i = 1; i < count; ++i)
                for (int j = i; j > 0 && notes[order[j]].target < notes[order[j - 1]].target; --j)
                    std::swap (order[j], order[j - 1]);
            const int previous = arpNote;
            if (count > 0)
            {
                int pick = s.arp == arpRandom ? (int) (hash ((uint32) step + 77u) % (uint32) count) : step % count;
                if (s.arp == arpRandom && count > 1 && order[pick] == previous) pick = (pick + 1) % count;
                arpNote = order[pick];
            }
            else
                arpNote = -1;
            arpStep = step;
        }

        const bool open = arpPhase < 0.5;
        for (int i = 0; i < maxNotes; ++i)
            gates[i] = gates[i] && open && (s.arp == arpChord || i == arpNote);
        if (! (s.arpBeats > 0.0 && s.playing))
            arpPhase += numSamples / (seconds * fs);
    }
    else
        arpStep = arpNote = -1;

    const float step = numSamples / (float) (0.003 * fs);      // 3 ms Flanke
    for (int i = 0; i < maxNotes; ++i)
    {
        auto& g = notes[i].gate;
        g = gates[i] ? jmin (1.0f, g + step) : jmax (0.0f, g - step);
        if (fresh) g = gates[i] ? 1.0f : 0.0f;
        viewData.gate[(size_t) i].store (g, std::memory_order_relaxed);
        viewData.note[(size_t) i].store (notes[i].on ? roundToInt (notes[i].target) : -1, std::memory_order_relaxed);
    }
}

void GeodeDsp::updatePartials (const Settings& s, int numSamples)
{
    const double tau = decay.getNextValue() * t60ToTau;
    const double att = attack.getNextValue() * 0.9;             // Scheitel der Hüllkurve etwa bei Attack
    const float spc = spacing.getNextValue(), drf = drift.getNextValue();
    const double dt = numSamples / fs;
    const float perSample = 1.0f / (float) numSamples;

    motionPhase += s.motionRate * dt;
    motionPhase -= std::floor (motionPhase);
    const float sharp = 1.0f + 14.0f * s.motionShape * s.motionShape;

    int active = 0;
    for (auto& n : notes) active += n.on ? 1 : 0;
    const float noteGain = 1.0f / std::sqrt ((float) jmax (1, active));

    for (int i = 0; i < maxNotes; ++i)
    {
        auto& n = notes[i];
        const bool sounding = n.gate > 0.0f || n.energy > 1.0e-12f;
        const double f0 = noteToHz (n.pitch);
        const float panL = std::sqrt (jmax (0.0f, 1.0f - n.pan)), panR = std::sqrt (jmax (0.0f, 1.0f + n.pan));

        for (int k = 0; k < numPartials; ++k)
        {
            const int p = i * numPartials + k;
            if (! sounding)
            {
                for (auto& b : bank) { b.w[p] = b.dw[p] = 0.0f; b.zr[p] = b.zi[p] = b.yr[p] = b.yi[p] = 0.0f; }
                in[p] = din[p] = 0.0f;
                viewData.level[(size_t) p].store (0.0f, std::memory_order_relaxed);
                continue;
            }

            const double order = k + 1.0;
            const double hz = f0 * std::pow (order, 1.0 + 0.6 * spc);

            // Obertöne klingen kürzer; Attack darf das Ausklingen nicht überholen
            const double a = jmin (att, 4.0);
            const double d = jmax (tau / std::sqrt (order), a * 1.25);
            const double rd = std::exp (-1.0 / (d * fs)), ra = std::exp (-1.0 / (a * fs));
            // Rauschen kommt mit Pegel 1 heraus: Energie der Impulsantwort
            const double energy = fs * 0.5 * (d * 0.5 + a * 0.5 - 2.0 * a * d / (a + d));
            const float gin = (float) (1.0 / std::sqrt (jmax (0.5, energy))) * n.gate;
            din[p] = (gin - in[p]) * perSample;

            // Bewegung
            float m = 1.0f;
            phaseA[p] += (float) (rateA[p] * s.motionRate * dt);
            phaseA[p] -= std::floor (phaseA[p]);
            if (s.motionDepth > 0.0f)
            {
                const float ph = (float) motionPhase + (1.0f - s.motionUnison) * phaseA[p];
                const float c = 0.5f + 0.5f * std::cos ((float) twoPi * ph);
                m = 1.0f - s.motionDepth + s.motionDepth * std::pow (c, sharp);
            }
            const bool audible = hz < jmin (20000.0, 0.45 * fs) && hz > 16.0;
            const float weight = audible ? noteGain * m * 0.6f * (float) (1.0 / std::sqrt (order)) * filterGain (hz, s) : 0.0f;

            for (int ch = 0; ch < channels; ++ch)
            {
                auto& b = bank[ch];
                auto& dp = driftPhase[ch][p];
                dp += (float) (driftRate[p] * dt);
                dp -= std::floor (dp);
                const double semis = drf * 0.7 * std::sin (twoPi * dp);
                const double f = drf > 0.0f ? hz * std::exp2 (semis / 12.0) : hz;
                const double w = twoPi * jmin (f, 0.49 * fs) / fs;
                const float c = (float) std::cos (w), si = (float) std::sin (w);
                b.cr[p] = (float) rd * c;  b.ci[p] = (float) rd * si;
                b.ar[p] = (float) ra * c;  b.ai[p] = (float) ra * si;
                const float target = weight * (channels == 1 ? 1.0f : ch == 0 ? panL : panR);
                b.dw[p] = (target - b.w[p]) * perSample;
                if (fresh) { b.w[p] = target; b.dw[p] = 0.0f; }
            }
            viewData.hz[(size_t) p].store ((float) hz, std::memory_order_relaxed);
        }
    }
}

void GeodeDsp::processChunk (const float* const* input, float* const* wet, int numCh, int n)
{
    for (int ch = 0; ch < numCh; ++ch)
    {
        zeromem (re[ch], sizeof (re[ch]));
        zeromem (im[ch], sizeof (im[ch]));
    }

    float env[total] {};
    for (int base = 0; base < total; base += lanes)
    {
        const auto& note = notes[base / numPartials];
        if (note.gate <= 0.0f && note.energy <= 1.0e-12f && in[base] == 0.0f)
            continue;

        for (int ch = 0; ch < numCh; ++ch)
        {
            auto& b = bank[ch];
            float cr[lanes], ci[lanes], ar[lanes], ai[lanes], zr[lanes], zi[lanes], yr[lanes], yi[lanes], w[lanes], dw[lanes], g[lanes], dg[lanes];
            for (int l = 0; l < lanes; ++l)
            {
                const int p = base + l;
                cr[l] = b.cr[p]; ci[l] = b.ci[p]; ar[l] = b.ar[p]; ai[l] = b.ai[p];
                zr[l] = b.zr[p]; zi[l] = b.zi[p]; yr[l] = b.yr[p]; yi[l] = b.yi[p];
                w[l] = b.w[p];   dw[l] = b.dw[p]; g[l] = in[p];    dg[l] = din[p];
            }
            const float* x = input[ch];
            for (int s = 0; s < n; ++s)
            {
                float or_[lanes], oi_[lanes];
                const float xs = x[s];
                for (int l = 0; l < lanes; ++l)
                {
                    g[l] += dg[l];
                    w[l] += dw[l];
                    const float e = xs * g[l];
                    const float nzr = cr[l] * zr[l] - ci[l] * zi[l] + e;
                    const float nzi = cr[l] * zi[l] + ci[l] * zr[l];
                    const float nyr = ar[l] * yr[l] - ai[l] * yi[l] + e;
                    const float nyi = ar[l] * yi[l] + ai[l] * yr[l];
                    zr[l] = nzr; zi[l] = nzi; yr[l] = nyr; yi[l] = nyi;
                    or_[l] = w[l] * (nzr - nyr);
                    oi_[l] = w[l] * (nzi - nyi);
                }
                re[ch][s] += (or_[0] + or_[1]) + (or_[2] + or_[3]) + ((or_[4] + or_[5]) + (or_[6] + or_[7]));
                im[ch][s] += (oi_[0] + oi_[1]) + (oi_[2] + oi_[3]) + ((oi_[4] + oi_[5]) + (oi_[6] + oi_[7]));
            }
            for (int l = 0; l < lanes; ++l)
            {
                const int p = base + l;
                b.zr[p] = zr[l]; b.zi[p] = zi[l]; b.yr[p] = yr[l]; b.yi[p] = yi[l];
                b.w[p] += b.dw[p] * n;
                env[p] += square (zr[l] - yr[l]) + square (zi[l] - yi[l]);
            }
        }
        for (int l = 0; l < lanes; ++l)
            in[base + l] = jmax (0.0f, in[base + l] + din[base + l] * n);
    }

    for (int i = 0; i < maxNotes; ++i)
    {
        float sum = 0.0f;
        for (int k = 0; k < numPartials; ++k)
        {
            const int p = i * numPartials + k;
            sum += env[p];
            const float amp = std::sqrt (env[p] / (float) numCh) * jmax (bank[0].w[p], bank[numCh - 1].w[p]) * levelGain;
            viewData.level[(size_t) p].store (amp, std::memory_order_relaxed);
        }
        notes[i].energy = sum;
        if (notes[i].gate <= 0.0f && sum <= 1.0e-12f)
            for (int k = 0; k < numPartials; ++k) in[i * numPartials + k] = 0.0f;
    }

    // Frequenzverschiebung: analytische Summe drehen
    const double inc = shift.getNextValue() / fs;
    for (int s = 0; s < n; ++s)
    {
        const float c = (float) std::cos (twoPi * shiftPhase), si = (float) std::sin (twoPi * shiftPhase);
        for (int ch = 0; ch < numCh; ++ch)
            wet[ch][s] = re[ch][s] * c - im[ch][s] * si;
        if (inc != 0.0)
        {
            shiftPhase += inc;
            shiftPhase -= std::floor (shiftPhase);
        }
    }
}

void GeodeDsp::processScoop (float* const* dry, int numCh, int n, float amount)
{
    if (amount <= 0.0001f)
    {
        if (scooping)
            for (auto& f : notches) f = Notch {};
        scooping = false;
        return;
    }
    scooping = true;
    for (int i = 0; i < maxNotes; ++i)
        for (int k = 0; k < 4; ++k)
        {
            auto& f = notches[i * 4 + k];
            // Ton ohne Eingang: Absenkung blendet mit der Flanke aus
            const float depth = amount * (notes[i].on ? 1.0f : 0.0f);
            const float now = f.depth < 0.0f ? 0.0f : f.depth;
            const float next = std::abs (depth - now) < 0.001f ? depth : now + (depth - now) * 0.15f;
            const double hz = (double) viewData.hz[(size_t) (i * numPartials + k)].load (std::memory_order_relaxed);
            if (next <= 0.0f || hz < 16.0 || hz > 0.45 * fs)
            {
                f = Notch {};
                continue;
            }
            if (hz != f.hz || next != f.depth)
            {
                // Glocke bis -24 dB, schmal (Güte 25)
                const double A = std::pow (10.0, -24.0 * next / 40.0), w = twoPi * hz / fs, al = std::sin (w) / 50.0, c = -2.0 * std::cos (w);
                const double a0 = 1.0 / (1.0 + al / A);
                f.b0 = (1.0 + al * A) * a0; f.b1 = c * a0; f.b2 = (1.0 - al * A) * a0;
                f.a1 = c * a0; f.a2 = (1.0 - al / A) * a0;
                f.hz = hz; f.depth = next;
            }
            for (int ch = 0; ch < numCh; ++ch)
            {
                double s1 = f.s1[ch], s2 = f.s2[ch];
                for (int s = 0; s < n; ++s)
                {
                    const double x = dry[ch][s], y = f.b0 * x + s1;
                    s1 = f.b1 * x - f.a1 * y + s2;
                    s2 = f.b2 * x - f.a2 * y;
                    dry[ch][s] = (float) y;
                }
                f.s1[ch] = s1; f.s2[ch] = s2;
            }
        }
}

void GeodeDsp::process (AudioBuffer<float>& buffer, const Settings& s, const NoteEvent* events, int numEvents)
{
    const int numCh = jmin (channels, buffer.getNumChannels()), numSamples = buffer.getNumSamples();
    if (numCh == 0 || numSamples == 0) return;

    mix.setTargetValue (s.mix);
    output.setTargetValue (Decibels::decibelsToGain (s.outputDb));
    scoop.setTargetValue (s.scoop);
    shift.setTargetValue (s.shiftHz);
    spacing.setTargetValue (s.spacing);
    drift.setTargetValue (s.drift);
    decay.setTargetValue (jlimit (0.01f, 20.0f, s.decayMs * 0.001f));
    attack.setTargetValue (jlimit (0.0005f, 5.0f, s.attackMs * 0.001f));
    if (fresh)
    {
        for (auto* v : { &mix, &scoop, &shift, &spacing, &drift }) v->setCurrentAndTargetValue (v->getTargetValue());
        for (auto* v : { &output, &decay, &attack }) v->setCurrentAndTargetValue (v->getTargetValue());
    }

    int nextEvent = 0;
    for (int start = 0; start < numSamples; start += chunk)
    {
        const int n = jmin (chunk, numSamples - start);
        while (nextEvent < numEvents && events[nextEvent].sample < start + n)
            handleEvent (events[nextEvent++], s);

        updateNotes (s);
        updateArp (s, n, s.ppq + start / fs * s.bpm / 60.0);
        updatePartials (s, n);

        float* dry[2] = { buffer.getWritePointer (0, start), numCh > 1 ? buffer.getWritePointer (1, start) : nullptr };
        float wetData[2][chunk];
        float* wet[2] = { wetData[0], wetData[1] };
        processChunk (dry, wet, numCh, n);

        // Pegelausgleich: nur solange Eingang da ist, damit das Ausklingen nicht mitgezogen wird
        float pIn = 0.0f, pWet = 0.0f;
        for (int ch = 0; ch < numCh; ++ch)
            for (int i = 0; i < n; ++i)
            {
                pIn += square (dry[ch][i]);
                pWet += square (wet[ch][i]);
            }
        pIn /= (float) (n * numCh);
        pWet /= (float) (n * numCh);
        const auto coeff = [&] (double seconds) { return (float) (1.0 - std::exp (-n / (seconds * fs))); };
        levelFast += (pIn - levelFast) * coeff (0.03);
        const float slow = coeff (0.4);
        const float startGain = levelGain;
        if (levelFast > 1.0e-7f && levelFast > 0.05f * levelIn)
        {
            levelIn += (pIn - levelIn) * slow;
            levelWet += (pWet - levelWet) * slow;
            const float target = jlimit (0.02f, 4.0f, std::sqrt (levelIn / jmax (1.0e-10f, levelWet)));
            levelGain *= std::pow (target / levelGain, coeff (0.2));
        }

        processScoop (dry, numCh, n, scoop.getNextValue());

        const float dGain = (levelGain - startGain) / (float) n;
        for (int i = 0; i < n; ++i)
        {
            const float m = mix.getNextValue(), o = output.getNextValue(), g = startGain + dGain * (float) (i + 1);
            for (int ch = 0; ch < numCh; ++ch)
                dry[ch][i] = (dry[ch][i] * (1.0f - m) + limit (wet[ch][i] * g) * m) * o;
        }
        fresh = false;
    }
}
