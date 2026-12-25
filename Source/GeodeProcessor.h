#pragma once

#include "PbPlugin.h"
#include "FhKeyLink.h"
#include "GeodeDsp.h"

/** FH Geode: stimmt beliebiges Material auf einen Akkord oder eine Skala (Resonatoren mit Arp, Spacing, Motion,
    Filter). Töne aus Grundton + Akkord, von gehaltenen MIDI-Noten oder vom FH Key Finder. Latenz 0. */
class GeodeProcessor : public pb::Processor, private juce::Timer
{
public:
    GeodeProcessor() : pb::Processor (createLayout())
    {
        startTimerHz (10);
    }
    ~GeodeProcessor() override { stopTimer(); }

    static constexpr double beats[] = { 0.0, 4.0, 2.0, 1.0, 2.0 / 3.0, 0.75, 0.5, 1.0 / 3.0, 0.25, 0.125 };

    // Reihenfolge und IDs nie ändern (gespeicherte Projekte); neue Parameter nur hinten anhängen.
    static pb::Layout createLayout()
    {
        pb::Layout l;
        l.add (pb::choiceParam ("root", "param.root", { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" }, 0));
        l.add (pb::choiceParam ("chord", "param.chord", GeodeDsp::chordKeys(), 3));
        l.add (pb::choiceParam ("octave", "param.octave", { "-2", "-1", "0", "+1", "+2" }, 2));
        l.add (pb::percentParam ("spread", "param.spread", 0.3f));
        l.add (pb::msParam ("attack", "param.attack", 1.0f, 2000.0f, 1.0f));
        l.add (pb::msParam ("decay", "param.decay", 20.0f, 10000.0f, 800.0f));
        l.add (pb::choiceParam ("arp", "param.arp", { "choice.arp.off", "choice.arp.up", "choice.arp.random", "choice.arp.chord" }, 0));
        l.add (pb::msParam ("arpTime", "param.arpTime", 30.0f, 2000.0f, 250.0f));
        l.add (pb::choiceParam ("arpSync", "param.arpSync", { "kit.free", "1/1", "1/2", "1/4", "1/4T", "1/8.", "1/8", "1/8T", "1/16", "1/32" }, 8));
        l.add (pb::floatParam ("spacing", "param.spacing", -100.0f, 100.0f, 0.0f, "%", 0.0f, 0));
        l.add (pb::percentParam ("drift", "param.drift", 0.1f));
        l.add (pb::floatParam ("shift", "param.shift", -500.0f, 500.0f, 0.0f, "Hz", 0.0f, 0));
        l.add (pb::floatParam ("motionRate", "param.motionRate", 0.05f, 20.0f, 2.0f, "Hz", 2.0f, 2));
        l.add (pb::percentParam ("motionDepth", "param.motionDepth", 0.0f));
        l.add (pb::percentParam ("motionShape", "param.motionShape", 0.3f));
        l.add (pb::percentParam ("motionUnison", "param.motionUnison", 0.0f));
        l.add (pb::hzParam ("low", "param.low", 20.0f, 20000.0f, 20.0f));
        l.add (pb::hzParam ("high", "param.high", 20.0f, 20000.0f, 20000.0f));
        l.add (pb::floatParam ("q", "param.q", 0.5f, 8.0f, 0.7f, "", 2.0f, 1));
        l.add (pb::floatParam ("tilt", "param.tilt", -6.0f, 6.0f, 0.0f, "dB", 0.0f, 1));
        l.add (pb::percentParam ("scoop", "param.scoop", 0.0f));
        l.add (pb::percentParam ("mix", "param.mix", 0.5f));
        l.add (pb::dbParam ("output", "param.output", -24.0f, 12.0f, 0.0f));
        l.add (pb::choiceParam ("midi", "param.midi", { "kit.off", "kit.on" }, 0));
        l.add (pb::choiceParam ("follow", "param.follow", { "kit.off", "kit.on" }, 0));
        return l;
    }

    juce::StringArray getEditorParameters() const override { return {}; }   // eigener Editor (GeodeEditor.h)
    juce::Colour getPluginColour() const override          { return juce::Colour (0xffb57bff); }
    juce::AudioProcessorEditor* createEditor() override;

    // Werks-Presets: nur Abweichungen vom Standard. Akkord 2 Dur, 3 Moll, 9 Moll 7, 11 Dur 9, 12 Moll 9, 14 Moll-Skala,
    // 18/19 Pentatonik; Oktave 0..4 (2 = 0); Takt 6 = 1/8, 8 = 1/16.
    std::vector<pb::Preset> getFactoryPresets() const override
    {
        return {
            { "cat.drums",   "preset.tunedDrums",  { { "chord", 1 }, { "decay", 250 }, { "mix", 35 }, { "drift", 0 } } },
            { "cat.drums",   "preset.chordHats",   { { "chord", 12 }, { "octave", 4 }, { "decay", 350 }, { "low", 500 }, { "mix", 45 } } },
            { "cat.drums",   "preset.arpPerc",     { { "chord", 19 }, { "octave", 3 }, { "decay", 300 }, { "arp", 1 }, { "arpSync", 8 }, { "mix", 60 } } },
            { "cat.vocal",   "preset.vocalHalo",   { { "chord", 12 }, { "octave", 3 }, { "spread", 70 }, { "attack", 150 }, { "decay", 2500 }, { "low", 300 }, { "mix", 30 }, { "drift", 35 } } },
            { "cat.vocal",   "preset.robotChoir",  { { "chord", 2 }, { "decay", 180 }, { "tilt", 1.5 }, { "mix", 85 }, { "drift", 5 } } },
            { "cat.texture", "preset.crystalPad",  { { "chord", 11 }, { "octave", 3 }, { "spread", 100 }, { "attack", 600 }, { "decay", 6000 }, { "drift", 45 }, { "motionDepth", 60 }, { "motionRate", 0.4 }, { "mix", 80 } } },
            { "cat.texture", "preset.rainOnGlass", { { "chord", 18 }, { "octave", 4 }, { "spread", 80 }, { "decay", 900 }, { "motionDepth", 100 }, { "motionRate", 3 }, { "motionShape", 80 }, { "mix", 70 } } },
            { "cat.texture", "preset.noiseToChord", { { "chord", 9 }, { "decay", 5000 }, { "spread", 60 }, { "mix", 100 } } },
            { "cat.rhythm",  "preset.pulse",       { { "chord", 3 }, { "decay", 700 }, { "arp", 3 }, { "arpSync", 6 }, { "mix", 65 } } },
            { "cat.rhythm",  "preset.randomArp",   { { "chord", 14 }, { "octave", 3 }, { "spread", 50 }, { "decay", 600 }, { "arp", 2 }, { "arpSync", 8 }, { "mix", 70 } } },
            { "cat.special", "preset.metal",       { { "chord", 3 }, { "spacing", 45 }, { "decay", 1500 }, { "drift", 20 }, { "mix", 60 } } },
            { "cat.special", "preset.bentGlass",   { { "chord", 9 }, { "octave", 3 }, { "spacing", -35 }, { "shift", 37 }, { "decay", 1800 }, { "motionDepth", 40 }, { "mix", 65 } } },
            { "cat.special", "preset.growlChord",  { { "chord", 3 }, { "octave", 1 }, { "decay", 120 }, { "q", 3 }, { "high", 4000 }, { "scoop", 60 }, { "mix", 55 } } },
        };
    }

    bool acceptsMidi() const override             { return true; }
    double getTailLengthSeconds() const override  { return 10.0; }

    void prepareDsp (double sr, int maxBlock, int numChannels) override { dsp.prepare (sr, maxBlock, numChannels); }
    void resetDsp() override                                            { dsp.reset(); }

    void processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi) override
    {
        numEvents = 0;
        for (const auto m : midi)
        {
            if (numEvents >= maxEvents) break;
            const auto msg = m.getMessage();
            if (msg.isNoteOn())             events[numEvents++] = { m.samplePosition, msg.getNoteNumber(), true };
            else if (msg.isNoteOff())       events[numEvents++] = { m.samplePosition, msg.getNoteNumber(), false };
            else if (msg.isAllNotesOff() || msg.isAllSoundOff()) events[numEvents++] = { m.samplePosition, -1, false };
        }
        pb::Processor::processBlock (buffer, midi);
    }
    using juce::AudioProcessor::processBlock;

    void processDsp (juce::AudioBuffer<float>& buffer) override
    {
        auto s = settings();
        if (auto* head = getPlayHead())
            if (const auto pos = head->getPosition())
            {
                s.bpm = juce::jlimit (20.0, 999.0, pos->getBpm().orFallback (120.0));
                s.playing = pos->getIsPlaying() && pos->getPpqPosition().hasValue();
                s.ppq = pos->getPpqPosition().orFallback (0.0);
            }
        if (s.arpBeats > 0.0)
            s.arpSeconds = s.arpBeats * 60.0 / s.bpm;
        dsp.process (buffer, s, events, numEvents);
        numEvents = 0;
    }

    GeodeDsp::Settings settings() const
    {
        const auto idx = [this] (const char* id) { return juce::roundToInt (param (id)); };
        GeodeDsp::Settings s;
        s.root = idx ("root");  s.chord = idx ("chord");  s.octave = idx ("octave") - 2;
        s.spread = param ("spread");  s.attackMs = param ("attack");  s.decayMs = param ("decay");
        s.arp = idx ("arp");
        s.arpBeats = beats[juce::jlimit (0, 9, idx ("arpSync"))];
        s.arpSeconds = param ("arpTime") * 0.001;
        s.spacing = param ("spacing") * 0.01f;  s.drift = param ("drift");  s.shiftHz = param ("shift");
        s.motionRate = param ("motionRate");    s.motionDepth = param ("motionDepth");
        s.motionShape = param ("motionShape");  s.motionUnison = param ("motionUnison");
        s.lowHz = param ("low");  s.highHz = param ("high");  s.q = param ("q");  s.tilt = param ("tilt");
        s.scoop = param ("scoop");  s.mix = param ("mix");  s.outputDb = param ("output");
        s.midi = param ("midi") > 0.5f;
        return s;
    }

    const GeodeDsp::View& view() const { return dsp.view(); }

private:
    /** Folgen: eine neue Tonart vom FH Key Finder (oder einem anderen Faderhaus-Plugin) übernehmen. Ist ein Akkord
        gewählt, kommt der passende Dreiklang, bei einer Skala die Skala. */
    void timerCallback() override
    {
        fh::keylink::KeyState k;
        if (! link.poll (k) || param ("follow") < 0.5f) return;
        const auto set = [this] (const char* id, int index)
        {
            if (auto* p = params.getParameter (id))
            {
                p->beginChangeGesture();
                p->setValueNotifyingHost (p->convertTo0to1 ((float) index));
                p->endChangeGesture();
            }
        };
        set ("root", (int) k.key);
        // Index = fh::keylink::Scale; Mixolydisch gibt es hier nicht: Dur. Geodetisch: nur der Grundton
        static constexpr int scales[] = { -1, 13, 14, 15, 18, 19, 20, 16, 17, 13 };
        static constexpr bool minor[]  = { false, false, true, true, false, true, true, true, true, false };
        if (k.scale == 0 || k.scale >= fh::keylink::numScales) return;
        const bool isScale = juce::roundToInt (param ("chord")) >= 13;
        set ("chord", isScale ? scales[k.scale] : minor[k.scale] ? 3 : 2);
    }

    static constexpr int maxEvents = 128;
    GeodeDsp dsp;
    GeodeDsp::NoteEvent events[maxEvents] {};
    int numEvents = 0;
    fh::keylink::Follower link;
};

