#pragma once

// FH Geode im eigenen Look (unabhängig vom Alu-Schema): das Fenster ist die polierte Schnittfläche einer Geode.
//
//   Hintergrund   Achat: unregelmäßige Bänder um die Höhle, am Rand dunkler Basalt (hell: Milchquarz)
//   Höhle         Kristalle wachsen von der Wand nach innen. Jeder Teilton ist ein Kristall: Winkel = Frequenz
//                 (unten links tief, im Uhrzeigersinn nach unten rechts hoch), Länge = Pegel, Farbe = Ton
//   Mitte         Grundton und Akkord groß (Klick: Auswahl, Mausrad: weiter), darunter die Töne
//   Höhlenrand    zwei Griffe für Low und High
//   Regler        geschliffene Steine, je Abschnitt ein Mineral; der Wert ist eine leuchtende Ader um den Stein
//
// Alles in Entwurfskoordinaten (1100 x 700), frei skalierbar mit festem Seitenverhältnis. Regler: senkrecht ziehen,
// Shift = fein, Doppelklick = Standard, Mausrad.

#include "GeodeProcessor.h"
#include "GeodeFonts.h"
#include "DesignFonts.h"
#include <array>
#include <functional>
#include <map>

namespace geodeui
{
    using juce::Colour;
    using juce::Graphics;
    using juce::Path;
    using juce::Point;
    using juce::Rectangle;
    using juce::String;

    constexpr float designW = 1100.0f, designH = 700.0f;
    constexpr float pi = juce::MathConstants<float>::pi, twoPi = juce::MathConstants<float>::twoPi;

    //==============================================================================
    struct Palette
    {
        bool dark;
        Colour ink, faint, line, socket, socketRim, track, menuBack, menuInk, caveDeep, caveWall, caveInk, caveFaint;
        std::array<Colour, 6> bands;    // vom Höhlenrand nach außen
    };

    inline const Palette& palette (bool dark)
    {
        static const Palette night {
            true, Colour (0xffece6f2), Colour (0xffa79fb4), Colour (0x24ffffff), Colour (0xff0d0a12), Colour (0x30ffffff), Colour (0x22ffffff),
            Colour (0xff1b1523), Colour (0xffece6f2), Colour (0xff07040c), Colour (0xff2a1744), Colour (0xfff6f0ff), Colour (0xffb3a4c9),
            { { Colour (0xffd9cbe8), Colour (0xff6d4a92), Colour (0xff3a2750), Colour (0xff2b2338), Colour (0xff211d29), Colour (0xff17151c) } } };
        static const Palette day {
            false, Colour (0xff2c2338), Colour (0xff6c6079), Colour (0x26301848), Colour (0xff2b2136), Colour (0x90ffffff), Colour (0x2cffffff),
            Colour (0xfffbf8fd), Colour (0xff2c2338), Colour (0xff0c0714), Colour (0xff3a2160), Colour (0xfff6f0ff), Colour (0xffb3a4c9),
            { { Colour (0xffffffff), Colour (0xffa27cc9), Colour (0xffd6c4e6), Colour (0xffe9e0ef), Colour (0xffefeaf1), Colour (0xffdcd6e0) } } };
        return dark ? night : day;
    }

    /** Minerale der Abschnitte und zugleich die Farben der Töne. */
    namespace mineral
    {
        inline const Colour amethyst { 0xffb57bff }, fluorite { 0xff4fe0c0 }, rose { 0xffff7fb0 }, citrine { 0xffffb84d }, aqua { 0xff69b7ff }, quartz { 0xffe6dcf5 };
    }

    inline Colour toneColour (int i)
    {
        static const Colour c[] = { mineral::amethyst, mineral::fluorite, mineral::rose, mineral::citrine, mineral::aqua,
                                    Colour (0xffff8a6b), Colour (0xffb6e35a), Colour (0xffe58bff) };
        return c[i & 7];
    }

    //==============================================================================
    class Fonts : public juce::DeletedAtShutdown
    {
    public:
        ~Fonts() override { instance = nullptr; }
        static Fonts& get()
        {
            if (instance == nullptr) instance = new Fonts();
            return *instance;
        }
        juce::Font carved (float px, float tracking = 0.0f) const { return juce::Font (juce::FontOptions (marcellus).withPointHeight (px).withKerningFactor (tracking)); }
        juce::Font sans (float px, bool bold = false, float tracking = 0.0f) const
        {
            return juce::Font (juce::FontOptions (bold ? semi : regular).withPointHeight (px).withKerningFactor (tracking));
        }

    private:
        Fonts()
        {
            marcellus = juce::Typeface::createSystemTypefaceFor (GeodeFonts::MarcellusRegular_ttf, (size_t) GeodeFonts::MarcellusRegular_ttfSize);
            const auto base = juce::Typeface::createSystemTypefaceFor (DesignFonts::SourceSans3VFUpright_ttf, (size_t) DesignFonts::SourceSans3VFUpright_ttfSize);
            const auto weight = [&base] (float w)
            {
                const juce::FontVariableSetting s { "wght", w };
                auto t = base->cloneWithVariableSettings (juce::Span<const juce::FontVariableSetting> (&s, 1));
                return t != nullptr ? t : base;
            };
            regular = weight (450.0f);
            semi = weight (620.0f);
        }
        static inline Fonts* instance = nullptr;
        juce::Typeface::Ptr marcellus, regular, semi;
    };

    //==============================================================================
    // Stein: Rauschen und Umriss der Höhle

    inline float lattice (int x, int y)
    {
        auto h = (juce::uint32) x * 374761393u + (juce::uint32) y * 668265263u;
        h = (h ^ (h >> 13)) * 1274126177u;
        return (float) ((h ^ (h >> 16)) & 0xffff) / 65535.0f;
    }

    inline float noise (float x, float y)
    {
        const float fx = std::floor (x), fy = std::floor (y);
        const int ix = (int) fx, iy = (int) fy;
        float u = x - fx, v = y - fy;
        u = u * u * (3.0f - 2.0f * u);
        v = v * v * (3.0f - 2.0f * v);
        const float a = lattice (ix, iy), b = lattice (ix + 1, iy), c = lattice (ix, iy + 1), d = lattice (ix + 1, iy + 1);
        return (a + (b - a) * u) * (1.0f - v) + (c + (d - c) * u) * v;
    }

    inline float fbm (float x, float y) { return 0.55f * noise (x, y) + 0.29f * noise (x * 2.1f + 7.0f, y * 2.1f) + 0.16f * noise (x * 4.3f, y * 4.3f + 3.0f); }

    constexpr float caveX = 550.0f, caveY = 276.0f, caveRx = 262.0f, caveRy = 188.0f;

    /** Radiusfaktor des Höhlenrands beim Winkel a (0 = oben, im Uhrzeigersinn). */
    inline float edge (float a)
    {
        return 1.0f + 0.030f * std::sin (3.0f * a + 0.8f) + 0.022f * std::sin (5.0f * a + 2.1f) + 0.014f * std::sin (9.0f * a + 4.0f) + 0.007f * std::sin (17.0f * a);
    }

    inline Point<float> onWall (float a, float scale = 1.0f)
    {
        const float r = edge (a) * scale;
        return { caveX + caveRx * r * std::sin (a), caveY - caveRy * r * std::cos (a) };
    }

    inline Path cavePath (float scale = 1.0f)
    {
        Path p;
        for (int i = 0; i < 240; ++i)
        {
            const auto q = onWall (twoPi * (float) i / 240.0f, scale);
            if (i == 0) p.startNewSubPath (q); else p.lineTo (q);
        }
        p.closeSubPath();
        return p;
    }

    /** Frequenz -> Winkel: von unten links (30 Hz) über oben nach unten rechts (20 kHz). */
    constexpr float sweep = 2.62f, minHz = 30.0f, maxHz = 20000.0f;
    inline float angleFor (double hz) { return -sweep + 2.0f * sweep * (float) (std::log (juce::jlimit ((double) minHz, (double) maxHz, hz) / minHz) / std::log (maxHz / minHz)); }
    inline float hzForAngle (float a) { return minHz * std::pow (maxHz / minHz, juce::jlimit (0.0f, 1.0f, (a + sweep) / (2.0f * sweep))); }

    /** Kristall von der Wand Richtung Mitte: sechskantiger Schaft mit schräger Spitze, Licht von oben links. */
    inline void drawCrystal (Graphics& g, float angle, float length, float width, Colour c, float alpha, float bias, bool glow)
    {
        const auto base = onWall (angle, 1.015f);
        auto dir = Point<float> (caveX, caveY) - base;
        dir = dir / juce::jmax (1.0f, dir.getDistanceFromOrigin());
        const Point<float> n (-dir.y, dir.x);
        const float tip = juce::jmin (length * 0.45f, width * 2.0f);
        const auto shoulder = base + dir * (length - tip), end = base + dir * length + n * (width * 0.25f * bias);
        const float ridge = 0.22f * bias;

        const auto quad = [] (std::initializer_list<Point<float>> pts)
        {
            Path p;
            bool first = true;
            for (auto& q : pts) { if (first) p.startNewSubPath (q); else p.lineTo (q); first = false; }
            p.closeSubPath();
            return p;
        };
        const auto bl = base - n * width, br = base + n * width, bm = base + n * (width * ridge);
        const auto sl = shoulder - n * (width * 0.86f), sr = shoulder + n * (width * 0.86f), sm = shoulder + n * (width * ridge) + dir * (tip * 0.15f);
        // Licht: Flanke, deren Normale nach oben links zeigt, ist hell
        const float lit = 0.5f + 0.5f * (n.x * 0.55f + n.y * 0.83f);
        const auto left = c.interpolatedWith (juce::Colours::white, 0.12f + 0.48f * lit), right = c.interpolatedWith (juce::Colours::white, 0.60f - 0.48f * lit);
        const auto whole = quad ({ bl, sl, end, sr, br });

        if (glow)
        {
            // Schein: größerer Umriss statt weicher Striche (schnell)
            for (float grow : { 5.0f, 2.5f })
            {
                g.setColour (c.withAlpha (0.14f * alpha));
                g.fillPath (quad ({ base - n * (width + grow), shoulder - n * (width * 0.86f + grow), end + dir * (grow * 1.4f),
                                    shoulder + n * (width * 0.86f + grow), base + n * (width + grow) }));
            }
        }
        const auto fill = [&] (const Path& p, Colour top, float dim)
        {
            g.setGradientFill (juce::ColourGradient (c.darker (1.5f).withAlpha (alpha * 0.92f), base, top.withMultipliedBrightness (dim).withAlpha (alpha), end, false));
            g.fillPath (p);
        };
        fill (quad ({ bl, sl, sm, bm }), left, 0.92f);
        fill (quad ({ bm, sm, sr, br }), right, 0.80f);
        fill (quad ({ sl, end, sm }), left, 1.0f);
        fill (quad ({ sm, end, sr }), right, 0.95f);
        g.setColour (juce::Colours::white.withAlpha (0.40f * alpha));
        g.drawLine ({ bm + (sm - bm) * 0.35f, sm }, 0.7f);
        g.drawLine ({ sm, end }, 0.7f);
    }

    /** Schnittfläche mit Höhle und kleinen Kristallen an der Wand, einmal je Größe und Modus. */
    inline juce::Image renderStone (float scale, const Palette& pal)
    {
        const int w = juce::roundToInt (designW * scale), h = juce::roundToInt (designH * scale);
        juce::Image img (juce::Image::RGB, w, h, false);
        {
            juce::Image::BitmapData px (img, juce::Image::BitmapData::writeOnly);
            struct Rgb { float r, g, b; };
            std::array<Rgb, 6> band;
            for (size_t i = 0; i < 6; ++i) band[i] = { pal.bands[i].getFloatRed(), pal.bands[i].getFloatGreen(), pal.bands[i].getFloatBlue() };
            static constexpr float stop[6] = { 0.0f, 0.045f, 0.13f, 0.30f, 0.62f, 1.25f };

            for (int y = 0; y < h; ++y)
                for (int x = 0; x < w; ++x)
                {
                    const float X = (float) x / scale, Y = (float) y / scale;
                    const float dx = (X - caveX) / caveRx, dy = (Y - caveY) / caveRy;
                    const float r = std::sqrt (dx * dx + dy * dy), a = std::atan2 (dx, -dy);
                    float t = juce::jmax (0.0f, r / edge (a) - 1.0f);
                    // weiter außen lösen sich die Bänder vom Umriss der Höhle
                    const float warp = fbm (X * 0.009f + 3.0f, Y * 0.009f) - 0.5f;
                    t = juce::jmax (0.0f, t + warp * juce::jmin (0.55f, t * 1.3f));

                    int k = 0;
                    while (k < 4 && t > stop[k + 1]) ++k;
                    const float f = juce::jlimit (0.0f, 1.0f, (t - stop[k]) / (stop[k + 1] - stop[k]));
                    Rgb c { band[(size_t) k].r + (band[(size_t) k + 1].r - band[(size_t) k].r) * f,
                            band[(size_t) k].g + (band[(size_t) k + 1].g - band[(size_t) k].g) * f,
                            band[(size_t) k].b + (band[(size_t) k + 1].b - band[(size_t) k].b) * f };

                    // Achatbänder: scharfe Linien, die nach außen ausklingen
                    const float lines = std::pow (0.5f + 0.5f * std::sin (t * 95.0f + 2.5f * warp), 3.0f) * 0.6f
                                      + (0.5f + 0.5f * std::sin (t * 31.0f + 1.0f)) * 0.4f - 0.42f;
                    const float grain = lattice (x, y) - 0.5f;
                    const float cloud = fbm (X * 0.02f, Y * 0.02f + 40.0f) - 0.5f;
                    const float amount = (pal.dark ? 0.13f : 0.10f) * std::exp (-2.2f * t) + (pal.dark ? 0.020f : 0.028f);
                    const float light = 1.0f + (pal.dark ? 2.2f : 1.0f) * amount * lines + 0.10f * cloud + (pal.dark ? 0.05f : 0.018f) * grain
                                      + 0.10f * (1.0f - Y / designH) - 0.05f;
                    px.setPixelColour (x, y, Colour::fromFloatRGBA (juce::jlimit (0.0f, 1.0f, c.r * light), juce::jlimit (0.0f, 1.0f, c.g * light),
                                                                     juce::jlimit (0.0f, 1.0f, c.b * light), 1.0f));
                }
        }

        Graphics g (img);
        g.addTransform (juce::AffineTransform::scale (scale));
        const auto cave = cavePath();
        {
            Graphics::ScopedSaveState s (g);
            g.reduceClipRegion (cave);
            juce::ColourGradient grad (pal.caveDeep, caveX, caveY, pal.caveWall, caveX, caveY - caveRx * 1.05f, true);
            grad.addColour (0.55, pal.caveDeep.interpolatedWith (pal.caveWall, 0.25f));
            g.setGradientFill (grad);
            g.fillPath (cave);
            // Kristallrasen in drei Lagen, die vorderen kürzer und heller
            juce::Random rng (11);
            for (int layer = 0; layer < 3; ++layer)
            {
                const int count = 120 + 40 * layer;
                for (int i = 0; i < count; ++i)
                {
                    const float a = twoPi * ((float) i + rng.nextFloat()) / (float) count;
                    const float len = (layer == 0 ? 44.0f : layer == 1 ? 28.0f : 15.0f) * (0.55f + 0.8f * rng.nextFloat());
                    const float wd = (layer == 0 ? 7.0f : layer == 1 ? 6.0f : 4.5f) * (0.7f + 0.6f * rng.nextFloat());
                    const auto tint = Colour (0xff6a1fe0).interpolatedWith (Colour (0xffa86bff), rng.nextFloat()).withMultipliedBrightness (0.55f + 0.22f * (float) layer);
                    drawCrystal (g, a, len, wd, tint, 0.92f, rng.nextBool() ? 1.0f : -1.0f, false);
                }
            }
            // Schatten der Kante oben
            for (int i = 0; i < 6; ++i)
            {
                g.setColour (juce::Colours::black.withAlpha (0.10f));
                g.strokePath (cave, juce::PathStrokeType (3.0f + 4.0f * (float) i), juce::AffineTransform::translation (0.0f, 2.0f));
            }
        }
        g.setColour (juce::Colours::white.withAlpha (pal.dark ? 0.55f : 0.95f));
        g.strokePath (cave, juce::PathStrokeType (1.6f));
        return img;
    }

    //==============================================================================
    class MenuLook : public juce::LookAndFeel_V4
    {
    public:
        void setPalette (const Palette& p)
        {
            setColour (juce::PopupMenu::backgroundColourId, p.menuBack);
            setColour (juce::PopupMenu::textColourId, p.menuInk);
            setColour (juce::PopupMenu::headerTextColourId, p.faint);
            setColour (juce::PopupMenu::highlightedBackgroundColourId, Colour (0xff7a4bc2));
            setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
            setColour (juce::TooltipWindow::backgroundColourId, p.menuBack);
            setColour (juce::TooltipWindow::textColourId, p.menuInk);
            setColour (juce::TooltipWindow::outlineColourId, p.line);
            setColour (juce::AlertWindow::backgroundColourId, p.menuBack);
            setColour (juce::AlertWindow::textColourId, p.menuInk);
            setColour (juce::AlertWindow::outlineColourId, p.line);
            setColour (juce::TextButton::buttonColourId, Colour (0xff7a4bc2));
            setColour (juce::TextButton::textColourOffId, juce::Colours::white);
        }
        juce::Font getPopupMenuFont() override         { return Fonts::get().sans (15.0f); }
        juce::Font getAlertWindowTitleFont() override  { return Fonts::get().carved (20.0f); }
        juce::Font getAlertWindowMessageFont() override { return Fonts::get().sans (15.0f); }
        juce::Font getAlertWindowFont() override       { return Fonts::get().sans (14.0f); }
        juce::Font getTextButtonFont (juce::TextButton&, int) override { return Fonts::get().sans (14.0f, true); }
    };

    //==============================================================================
    class Editor : public juce::AudioProcessorEditor,
                   public juce::TooltipClient,
                   private juce::Timer
    {
    public:
        explicit Editor (GeodeProcessor& p) : juce::AudioProcessorEditor (p), proc (p), presetMenu (p.presets(), *this)
        {
            const auto add = [this] (const char* id, float x, float y, float r, Colour c)
            {
                knobs.push_back ({ id, { x, y }, r, c, proc.params.getParameter (id) });
            };
            // links: Ton, rechts: Bewegung, unten: Arp, Obertöne, Filter, Ausgang
            add ("octave", 84, 170, 27, mineral::amethyst);        add ("spread", 190, 170, 27, mineral::amethyst);
            add ("attack", 84, 310, 27, mineral::amethyst);        add ("decay", 190, 310, 27, mineral::amethyst);
            add ("motionDepth", 910, 170, 27, mineral::rose);      add ("motionRate", 1016, 170, 27, mineral::rose);
            add ("motionShape", 910, 310, 27, mineral::rose);      add ("motionUnison", 1016, 310, 27, mineral::rose);
            add ("arpTime", 212, 594, 22, mineral::citrine);
            add ("spacing", 318, 594, 22, mineral::fluorite);      add ("drift", 396, 594, 22, mineral::fluorite);  add ("shift", 474, 594, 22, mineral::fluorite);
            add ("low", 580, 594, 22, mineral::aqua);  add ("high", 656, 594, 22, mineral::aqua);  add ("q", 732, 594, 22, mineral::aqua);
            add ("tilt", 808, 594, 22, mineral::aqua); add ("scoop", 884, 594, 22, mineral::aqua);
            add ("output", 966, 594, 18, mineral::quartz);         add ("mix", 1042, 590, 29, mineral::quartz);
            arpSyncParam = proc.params.getParameter ("arpSync");

            for (auto* c : { "root", "chord", "low", "high" }) named[c] = proc.params.getParameter (c);
            setLookAndFeel (&look);
            tooltips.setLookAndFeel (&look);
            applyMode();
            setOpaque (true);
            setResizable (true, false);
            if (auto* c = getConstrainer()) c->setFixedAspectRatio (designW / designH);
            setResizeLimits (770, 490, 2200, 1400);
            setSize ((int) designW, (int) designH);
            timerCallback();
            startTimerHz (30);
        }

        ~Editor() override
        {
            stopTimer();
            tooltips.setLookAndFeel (nullptr);
            setLookAndFeel (nullptr);
        }

        //==============================================================================
        void paint (Graphics& g) override
        {
            // Hintergrund in echter Pixelgröße (auch bei Windows-Skalierung), höchstens doppelt
            const float scale = juce::jlimit (0.5f, 2.0f, (float) getWidth() / designW * g.getInternalContext().getPhysicalPixelScaleFactor());
            if (stone.isNull() || std::abs (scale - stoneScale) > 0.001f)
            {
                stone = renderStone (scale, *pal);
                stoneScale = scale;
            }
            g.drawImage (stone, getLocalBounds().toFloat());

            g.addTransform (juce::AffineTransform::scale ((float) getWidth() / designW, (float) getHeight() / designH));
            const bool caveOnly = g.getClipBounds().getY() > 60 && g.getClipBounds().getBottom() < 500;
            paintCave (g);
            paintSection (g, "section.voice", 137.0f, 112.0f);
            paintSection (g, "section.motion", 963.0f, 112.0f);
            if (! caveOnly)
            {
                paintHeader (g);
                paintSection (g, "section.arp", 142.0f, 534.0f);
                paintSection (g, "section.spacing", 396.0f, 534.0f);
                paintSection (g, "section.filter", 732.0f, 534.0f);
                paintSection (g, "section.out", 1006.0f, 534.0f);
                paintArp (g);
                for (float x : { 265.0f, 527.0f, 928.0f })
                {
                    g.setColour (pal->line);
                    g.fillRect (x, 540.0f, 1.0f, 122.0f);
                }
            }
            for (auto& k : knobs) paintKnob (g, k);
        }

        //==============================================================================
        String getTooltip() override
        {
            switch (hover.kind)
            {
                case Hit::knob:   return pb::tr ("tip." + String (knobId (hover.index)));
                case Hit::root:   return pb::tr ("tip.root");
                case Hit::chord:  return pb::tr ("tip.chord");
                case Hit::low:    return pb::tr ("tip.low");
                case Hit::high:   return pb::tr ("tip.high");
                case Hit::arp:    return pb::tr ("tip.arp");
                case Hit::sync:   return pb::tr ("kit.sync.tip");
                case Hit::midi:   return pb::tr ("tip.midi");
                case Hit::follow: return pb::tr ("tip.follow");
                case Hit::bypass: return pb::tr ("kit.bypass.tip");
                case Hit::none: case Hit::preset: case Hit::prev: case Hit::next: break;
            }
            return {};
        }

        void mouseMove (const juce::MouseEvent& e) override
        {
            const auto h = hit (toDesign (e.position));
            if (h.kind == hover.kind && h.index == hover.index) return;
            hover = h;
            setMouseCursor (h.kind == Hit::none ? juce::MouseCursor::NormalCursor
                            : h.kind == Hit::knob ? juce::MouseCursor::UpDownResizeCursor
                            : h.kind == Hit::low || h.kind == Hit::high ? juce::MouseCursor::DraggingHandCursor
                                                                       : juce::MouseCursor::PointingHandCursor);
            repaint();
        }
        void mouseExit (const juce::MouseEvent&) override { hover = {}; repaint(); }

        void mouseDown (const juce::MouseEvent& e) override
        {
            const auto h = hit (toDesign (e.position));
            drag = {};
            switch (h.kind)
            {
                case Hit::knob:
                    if (! isActive (knobs[(size_t) h.index])) return;
                    drag = h;
                    startY = e.position.y;
                    startValue = knobParam (h.index)->getValue();
                    knobParam (h.index)->beginChangeGesture();
                    break;
                case Hit::low:
                case Hit::high:   drag = h; bandParam (h)->beginChangeGesture(); break;
                case Hit::root:   showRootMenu(); break;
                case Hit::chord:  showChordMenu(); break;
                case Hit::arp:    setIndex ("arp", h.index); break;
                case Hit::sync:   setIndex ("arpSync", synced() ? 0 : lastSync); break;
                case Hit::midi:   setIndex ("midi", proc.param ("midi") > 0.5f ? 0 : 1); break;
                case Hit::follow: setIndex ("follow", proc.param ("follow") > 0.5f ? 0 : 1); break;
                case Hit::prev:   proc.presets().step (-1); break;
                case Hit::next:   proc.presets().step (1); break;
                case Hit::preset:
                    presetMenu.show (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (toLocal (presetBox)).toNearestInt()), {}, &look);
                    break;
                case Hit::bypass:
                    if (auto* b = proc.getBypassParameter())
                    {
                        b->beginChangeGesture();
                        b->setValueNotifyingHost (b->getValue() > 0.5f ? 0.0f : 1.0f);
                        b->endChangeGesture();
                    }
                    break;
                case Hit::none: break;
            }
            repaint();
        }

        void mouseDrag (const juce::MouseEvent& e) override
        {
            if (drag.kind == Hit::knob)
            {
                const float range = (e.mods.isShiftDown() ? 1100.0f : 220.0f) * (float) getHeight() / designH;
                knobParam (drag.index)->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, startValue + (startY - e.position.y) / range));
            }
            else if (drag.kind == Hit::low || drag.kind == Hit::high)
            {
                const auto p = toDesign (e.position);
                const float a = std::atan2 ((p.x - caveX) / caveRx, -(p.y - caveY) / caveRy);
                float hz = hzForAngle (a);
                if (hz <= minHz * 1.02f) hz = 20.0f;
                hz = drag.kind == Hit::low ? juce::jmin (hz, proc.param ("high")) : juce::jmax (hz, proc.param ("low"));
                bandParam (drag)->setValueNotifyingHost (bandParam (drag)->convertTo0to1 (hz));
            }
            else return;
            repaint();
        }

        void mouseUp (const juce::MouseEvent&) override
        {
            if (drag.kind == Hit::knob) knobParam (drag.index)->endChangeGesture();
            else if (drag.kind == Hit::low || drag.kind == Hit::high) bandParam (drag)->endChangeGesture();
            drag = {};
            repaint();
        }

        void mouseDoubleClick (const juce::MouseEvent& e) override
        {
            const auto h = hit (toDesign (e.position));
            auto* p = h.kind == Hit::knob ? knobParam (h.index) : h.kind == Hit::low || h.kind == Hit::high ? bandParam (h) : nullptr;
            if (p == nullptr || (h.kind == Hit::knob && ! isActive (knobs[(size_t) h.index]))) return;
            setNormalised (*p, p->getDefaultValue());
        }

        void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
        {
            const auto h = hit (toDesign (e.position));
            const float delta = w.isReversed ? -w.deltaY : w.deltaY;
            auto* p = h.kind == Hit::knob && isActive (knobs[(size_t) h.index]) ? knobParam (h.index)
                    : h.kind == Hit::low || h.kind == Hit::high ? bandParam (h)
                    : h.kind == Hit::root ? named["root"] : h.kind == Hit::chord ? named["chord"] : nullptr;
            if (p == nullptr || juce::approximatelyEqual (delta, 0.0f)) return;
            if (p->isDiscrete())
            {
                const int steps = p->getNumSteps(), now = juce::roundToInt (p->convertFrom0to1 (p->getValue()));
                setNormalised (*p, p->convertTo0to1 ((float) juce::jlimit (0, steps - 1, now + (delta > 0 ? 1 : -1) * (h.kind == Hit::knob ? 1 : -1))));
            }
            else
                setNormalised (*p, juce::jlimit (0.0f, 1.0f, p->getValue() + delta * (e.mods.isShiftDown() ? 0.02f : 0.1f)));
        }

    private:
        struct Knob
        {
            const char* id;
            Point<float> c;
            float r;
            Colour colour;
            juce::RangedAudioParameter* param;
        };

        struct Hit
        {
            enum Kind { none, knob, root, chord, low, high, arp, sync, midi, follow, preset, prev, next, bypass };
            Kind kind = none;
            int index = 0;
        };

        //==============================================================================
        Point<float> toDesign (Point<float> p) const { return { p.x * designW / (float) getWidth(), p.y * designH / (float) getHeight() }; }
        Rectangle<float> toLocal (Rectangle<float> r) const
        {
            const float s = (float) getWidth() / designW;
            return r * s;
        }

        bool synced() const { return proc.param ("arpSync") > 0.5f; }
        /** Der Arp-Regler ist im Takt der Notenwert, sonst die Zeit. */
        juce::RangedAudioParameter* knobParam (int i) const
        {
            auto& k = knobs[(size_t) i];
            return synced() && juce::StringRef (k.id) == juce::StringRef ("arpTime") ? arpSyncParam : k.param;
        }
        const char* knobId (int i) const { return knobParam (i) == arpSyncParam ? "arpSync" : knobs[(size_t) i].id; }
        juce::RangedAudioParameter* bandParam (Hit h) { return named[h.kind == Hit::low ? "low" : "high"]; }

        bool isActive (const Knob& k) const
        {
            const String id (k.id);
            if (id == "arpTime") return proc.param ("arp") > 0.5f;
            if (id == "motionRate" || id == "motionShape" || id == "motionUnison") return proc.param ("motionDepth") > 0.0f;
            return true;
        }

        void setNormalised (juce::RangedAudioParameter& p, float v)
        {
            p.beginChangeGesture();
            p.setValueNotifyingHost (v);
            p.endChangeGesture();
            repaint();
        }
        void setIndex (const char* id, int index)
        {
            if (auto* p = proc.params.getParameter (id)) setNormalised (*p, p->convertTo0to1 ((float) index));
        }

        Hit hit (Point<float> p) const
        {
            for (size_t i = 0; i < knobs.size(); ++i)
                if (Rectangle<float> (knobs[i].c.x - 36.0f, knobs[i].c.y - knobs[i].r - 8.0f, 72.0f, knobs[i].r * 2.0f + 54.0f).contains (p))
                    return { Hit::knob, (int) i };
            if (rootBox.contains (p) && proc.param ("midi") < 0.5f)  return { Hit::root, 0 };
            if (chordBox.contains (p) && proc.param ("midi") < 0.5f) return { Hit::chord, 0 };
            const auto lo = onWall (angleFor (proc.param ("low"))), hi = onWall (angleFor (proc.param ("high")));
            const float dl = p.getDistanceFrom (lo), dh = p.getDistanceFrom (hi);
            if (juce::jmin (dl, dh) < 16.0f) return { dl < dh ? Hit::low : Hit::high, 0 };
            for (int i = 0; i < 4; ++i)
                if (arpBox (i).contains (p)) return { Hit::arp, i };
            if (syncBox.contains (p) && proc.param ("arp") > 0.5f)   return { Hit::sync, 0 };
            if (midiBox.contains (p))                                return { Hit::midi, 0 };
            if (followBox.contains (p))                              return { Hit::follow, 0 };
            if (prevBox.contains (p))                                return { Hit::prev, 0 };
            if (nextBox.contains (p))                                return { Hit::next, 0 };
            if (presetBox.contains (p))                              return { Hit::preset, 0 };
            if (bypassBox.contains (p))                              return { Hit::bypass, 0 };
            return {};
        }

        //==============================================================================
        void showRootMenu()
        {
            juce::PopupMenu m;
            const int now = juce::roundToInt (proc.param ("root"));
            for (int i = 0; i < 12; ++i) m.addItem (i + 1, pb::noteName (i), true, i == now);
            open (m, rootBox, "root");
        }

        void showChordMenu()
        {
            juce::PopupMenu m;
            const auto names = GeodeDsp::chordKeys();
            const int now = juce::roundToInt (proc.param ("chord"));
            const auto group = [&] (const char* title, int first, int last)
            {
                m.addSectionHeader (pb::tr (title));
                for (int i = first; i <= last; ++i) m.addItem (i + 1, pb::tr (names[i]), true, i == now);
            };
            group ("chord.single", 0, 1);
            group ("chord.triads", 2, 7);
            m.addColumnBreak();
            group ("chord.sevenths", 8, 12);
            m.addColumnBreak();
            group ("chord.scales", 13, 20);
            open (m, chordBox, "chord");
        }

        void open (juce::PopupMenu& m, Rectangle<float> area, const char* id)
        {
            m.setLookAndFeel (&look);
            juce::Component::SafePointer<Editor> safe (this);
            m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withTargetScreenArea (localAreaToGlobal (toLocal (area)).toNearestInt()),
                             [safe, id] (int r) { if (safe != nullptr && r > 0) safe->setIndex (id, r - 1); });
        }

        //==============================================================================
        void applyMode()
        {
            dark = ds::isDark();
            pal = &palette (dark);
            look.setPalette (*pal);
            stone = {};
        }

        void timerCallback() override
        {
            if (dark != ds::isDark()) { applyMode(); repaint(); }

            const auto& v = proc.view();
            bool moving = false;
            for (size_t p = 0; p < shown.size(); ++p)
            {
                const float now = v.level[p].load();
                shown[p] = now > shown[p] ? now : juce::jmax (now, shown[p] * 0.86f);
                moving = moving || shown[p] > 0.0f;
                if (shown[p] < 1.0e-5f) shown[p] = 0.0f;
            }
            if (synced()) lastSync = juce::roundToInt (proc.param ("arpSync"));

            // Parameter, Preset-Name oder Sprache anders: alles neu, sonst nur die Höhle
            juce::int64 state = proc.presets().getCurrentDisplayName().hashCode64() + (proc.presets().isModified() ? 1 : 0)
                              + (pb::i18n::current() == pb::Language::german ? 2 : 0);
            for (auto* p : proc.getParameters()) state = state * 1000003 + juce::roundToInt (p->getValue() * 1.0e6f);
            for (auto& n : v.note) state = state * 31 + n.load();
            if (state != lastState) { lastState = state; repaint(); }
            else if (moving || drag.kind != Hit::none) repaint (toLocal ({ 270.0f, 72.0f, 560.0f, 412.0f }).getSmallestIntegerContainer());
        }

        //==============================================================================
        static float textWidth (const juce::Font& f, const String& t) { return juce::GlyphArrangement::getStringWidth (f, t); }

        void text (Graphics& g, const String& t, const juce::Font& f, Colour c, float cx, float cy, float w = 200.0f) const
        {
            g.setFont (f);
            g.setColour (c);
            g.drawText (t, Rectangle<float> (cx - w * 0.5f, cy - 14.0f, w, 28.0f), juce::Justification::centred, false);
        }

        void paintSection (Graphics& g, const char* key, float cx, float y) const
        {
            text (g, pb::tr (key), Fonts::get().carved (17.0f, 0.02f), pal->ink, cx, y);
        }

        void paintPill (Graphics& g, Rectangle<float> r, const String& label, bool on, bool hot, Colour c) const
        {
            g.setColour (on ? c.withAlpha (dark ? 0.24f : 0.9f) : pal->socket.withAlpha (dark ? (hot ? 0.85f : 0.6f) : (hot ? 0.16f : 0.08f)));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (on ? c : pal->line);
            g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
            text (g, label, Fonts::get().sans (13.0f, true), on ? (dark ? c.brighter (0.6f) : Colour (0xff1c1226)) : pal->ink, r.getCentreX(), r.getCentreY(), r.getWidth());
        }

        void paintHeader (Graphics& g)
        {
            g.setFont (Fonts::get().carved (30.0f, 0.01f));
            g.setColour (pal->ink);
            g.drawText ("Geode", Rectangle<float> (32.0f, 14.0f, 160.0f, 36.0f), juce::Justification::centredLeft, false);
            g.setFont (Fonts::get().sans (12.5f));
            g.setColour (pal->faint);
            g.drawText ("Faderhaus", Rectangle<float> (136.0f, 21.0f, 100.0f, 28.0f), juce::Justification::centredLeft, false);

            // Preset-Feld
            g.setColour (dark ? pal->socket.withAlpha (0.78f) : juce::Colours::white.withAlpha (hover.kind == Hit::preset ? 0.95f : 0.75f));
            g.fillRoundedRectangle (presetBox, 8.0f);
            g.setColour (hover.kind == Hit::preset ? mineral::amethyst.withAlpha (0.7f) : pal->line);
            g.drawRoundedRectangle (presetBox.reduced (0.5f), 8.0f, 1.0f);
            text (g, proc.presets().getCurrentDisplayName() + (proc.presets().isModified() ? " *" : ""), Fonts::get().sans (15.0f, true), pal->ink, presetBox.getCentreX(), presetBox.getCentreY(), presetBox.getWidth() - 20.0f);
            for (int side = 0; side < 2; ++side)
            {
                const auto b = side == 0 ? prevBox : nextBox;
                const float x = b.getCentreX(), y = b.getCentreY(), d = side == 0 ? -4.0f : 4.0f;
                Path p;
                p.startNewSubPath (x - d * 0.6f, y - 6.0f);
                p.lineTo (x + d * 0.6f, y);
                p.lineTo (x - d * 0.6f, y + 6.0f);
                g.setColour (hover.kind == (side == 0 ? Hit::prev : Hit::next) ? pal->ink : pal->faint);
                g.strokePath (p, juce::PathStrokeType (1.8f, juce::PathStrokeType::mitered, juce::PathStrokeType::rounded));
            }

            paintPill (g, midiBox, pb::tr ("param.midi"), proc.param ("midi") > 0.5f, hover.kind == Hit::midi, mineral::amethyst);
            paintPill (g, followBox, pb::tr ("param.follow"), proc.param ("follow") > 0.5f, hover.kind == Hit::follow, mineral::fluorite);

            // Bypass: Einschaltzeichen
            const bool on = proc.getBypassParameter() == nullptr || proc.getBypassParameter()->getValue() < 0.5f;
            const auto c = bypassBox.getCentre();
            Path arc;
            arc.addCentredArc (c.x, c.y, 8.0f, 8.0f, 0.0f, 0.65f, twoPi - 0.65f, true);
            arc.startNewSubPath (c.x, c.y - 10.0f);
            arc.lineTo (c.x, c.y - 2.0f);
            g.setColour (on ? (dark ? mineral::amethyst : Colour (0xff7a4bc2)) : pal->faint.withAlpha (0.6f));
            g.strokePath (arc, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        //==============================================================================
        static float lengthFor (float amp)
        {
            const float db = juce::Decibels::gainToDecibels (amp, -100.0f);
            return 128.0f * juce::jlimit (0.0f, 1.0f, (db + 56.0f) / 52.0f);
        }

        /** Keime: wo die Teiltöne liegen, auch ohne Signal. Länge folgt Filter und Tilt. Ändert sich nur mit den
            Reglern, deshalb ein Bild. */
        const juce::Image& germImage (const GeodeDsp::Settings& s, const std::vector<std::pair<int, int>>& tones)
        {
            juce::String key;
            key << s.spacing << "/" << s.shiftHz << "/" << s.lowHz << "/" << s.highHz << "/" << s.q << "/" << s.tilt << "/" << stoneScale;
            for (auto& tone : tones) key << "/" << tone.first << ":" << tone.second;
            if (key == germKey && germs.isValid()) return germs;
            germKey = key;
            germs = juce::Image (juce::Image::ARGB, juce::roundToInt (germArea.getWidth() * stoneScale), juce::roundToInt (germArea.getHeight() * stoneScale), true);
            Graphics g (germs);
            g.addTransform (juce::AffineTransform::translation (-germArea.getX(), -germArea.getY()).scaled (stoneScale));
            for (auto [i, note] : tones)
                for (int k = GeodeDsp::numPartials; --k >= 0;)
                {
                    const double f = GeodeDsp::noteToHz (note) * std::pow (k + 1.0, 1.0 + 0.6 * s.spacing), hz = f + s.shiftHz;
                    if (hz < minHz || hz > maxHz) continue;
                    const float len = 0.62f * lengthFor (0.35f * GeodeDsp::filterGain (f, s) / std::sqrt ((float) k + 1.0f));
                    if (len > 8.0f) drawCrystal (g, angleFor (hz), len, juce::jmax (3.2f, 7.5f - 0.32f * (float) k), toneColour (i).withMultipliedSaturation (0.8f), 0.50f, (k & 1) != 0 ? 1.0f : -1.0f, false);
                }
            return germs;
        }

        void paintCave (Graphics& g)
        {
            const auto s = proc.settings();
            const auto& v = proc.view();

            std::vector<std::pair<int, int>> tones;   // Platz, Note
            if (s.midi)
            {
                for (int i = 0; i < GeodeDsp::maxNotes; ++i)
                    if (const int n = v.note[(size_t) i].load(); n >= 0) tones.push_back ({ i, n });
            }
            else
            {
                int i = 0;
                for (int n : GeodeDsp::voicing (s)) tones.push_back ({ i++, n });
            }

            {
                Graphics::ScopedSaveState clip (g);
                g.reduceClipRegion (cave);

                g.drawImage (germImage (s, tones), Rectangle<float> (germArea));
                // Kristalle: klingende Teiltöne
                for (int k = GeodeDsp::numPartials; --k >= 0;)
                    for (int i = 0; i < GeodeDsp::maxNotes; ++i)
                    {
                        const auto p = (size_t) (i * GeodeDsp::numPartials + k);
                        const float hz = v.hz[p].load() + s.shiftHz, len = lengthFor (2.5f * shown[p]);
                        if (len > 8.0f && hz >= minHz && hz <= maxHz)
                            drawCrystal (g, angleFor (hz), len, juce::jmax (3.6f, 8.5f - 0.34f * (float) k), toneColour (i), 1.0f, (k & 1) != 0 ? 1.0f : -1.0f, true);
                    }

                // ruhiger dunkler Grund hinter der Schrift
                juce::ColourGradient hush (pal->caveDeep.withAlpha (0.94f), caveX, caveY, pal->caveDeep.withAlpha (0.0f), caveX + 150.0f, caveY, true);
                hush.addColour (0.62, pal->caveDeep.withAlpha (0.80f));
                g.setGradientFill (hush);
                g.addTransform (juce::AffineTransform::scale (1.0f, 0.62f, caveX, caveY));
                g.fillEllipse (Rectangle<float> (300.0f, 300.0f).withCentre ({ caveX, caveY }));
            }

            // Skala und Bereich Low..High auf dem Rand
            for (auto [hz, label] : { std::pair<int, const char*> { 100, "100" }, { 1000, "1k" }, { 10000, "10k" } })
            {
                const float a = angleFor (hz);
                g.setColour (dark ? juce::Colours::white.withAlpha (0.6f) : pal->ink.withAlpha (0.55f));
                g.drawLine ({ onWall (a, 1.005f), onWall (a, 1.035f) }, 1.4f);
                text (g, label, Fonts::get().sans (12.0f, true), pal->ink, onWall (a, 1.095f).x, onWall (a, 1.095f).y, 40.0f);
            }
            const float al = angleFor (s.lowHz), ah = angleFor (s.highHz);
            Path band;
            for (int i = 0; i <= 160; ++i)
            {
                const auto q = onWall (al + (ah - al) * (float) i / 160.0f);
                if (i == 0) band.startNewSubPath (q); else band.lineTo (q);
            }
            g.setColour (mineral::aqua.withAlpha (0.22f));
            g.strokePath (band, juce::PathStrokeType (7.0f));
            g.setColour (mineral::aqua);
            g.strokePath (band, juce::PathStrokeType (1.8f));
            for (int side = 0; side < 2; ++side)
            {
                const auto kind = side == 0 ? Hit::low : Hit::high;
                const bool hot = hover.kind == kind || drag.kind == kind;
                paintGem (g, onWall (side == 0 ? al : ah), hot ? 11.0f : 9.0f, mineral::aqua, side == 0 ? al : ah, 1.0f, 6);
            }

            paintChordName (g, s, tones);
        }

        void paintChordName (Graphics& g, const GeodeDsp::Settings& s, const std::vector<std::pair<int, int>>& tones)
        {
            const auto big = Fonts::get().carved (38.0f);
            const float cy = caveY - 10.0f;
            if (s.midi)
                text (g, "MIDI", big, pal->caveInk, caveX, cy);
            else
            {
                const auto root = pb::noteName (s.root), chord = pb::tr (GeodeDsp::chordKeys()[s.chord]);
                auto f = big;
                float wr = textWidth (f, root), wc = textWidth (f, chord);
                constexpr float gap = 13.0f, maxW = 236.0f;
                if (wr + gap + wc > maxW)
                {
                    f = Fonts::get().carved (38.0f * (maxW - gap) / (wr + wc));
                    wr = textWidth (f, root);
                    wc = textWidth (f, chord);
                }
                const float x = caveX - (wr + gap + wc) * 0.5f;
                rootBox = { x - 6.0f, cy - 24.0f, wr + 12.0f, 48.0f };
                chordBox = { x + wr + gap - 6.0f, cy - 24.0f, wc + 12.0f, 48.0f };
                text (g, root, f, toneColour (0).brighter (0.35f), rootBox.getCentreX(), cy, wr + 20.0f);
                text (g, chord, f, pal->caveInk, chordBox.getCentreX(), cy, wc + 20.0f);
                for (int i = 0; i < 2; ++i)
                    if (hover.kind == (i == 0 ? Hit::root : Hit::chord))
                    {
                        const auto b = (i == 0 ? rootBox : chordBox).reduced (6.0f, 0.0f);
                        g.setColour (pal->caveInk.withAlpha (0.6f));
                        g.fillRect (b.getX(), b.getBottom() - 6.0f, b.getWidth(), 1.0f);
                    }
            }

            // Töne in ihrer Kristallfarbe
            const auto f = Fonts::get().sans (15.0f, true);
            if (tones.empty())
            {
                text (g, pb::tr ("label.playMidi"), Fonts::get().sans (14.0f), pal->caveFaint, caveX, caveY + 30.0f);
                return;
            }
            const float space = tones.size() > 5 ? 7.0f : 12.0f;
            float w = -space;
            for (auto& tone : tones) w += textWidth (f, pb::noteText (tone.second)) + space;
            float x = caveX - w * 0.5f;
            for (auto [i, note] : tones)
            {
                const auto t = pb::noteText (note);
                const float tw = textWidth (f, t), gate = proc.view().gate[(size_t) i].load();
                text (g, t, f, toneColour (i).withAlpha (s.arp != GeodeDsp::arpOff ? 0.5f + 0.5f * gate : 1.0f), x + tw * 0.5f, caveY + 30.0f, tw + 10.0f);
                x += tw + space;
            }
        }

        //==============================================================================
        /** Geschliffener Stein von oben: Tafel und Facetten, die sich mit dem Wert drehen; das Licht bleibt oben links. */
        void paintGem (Graphics& g, Point<float> c, float r, Colour colour, float rotation, float alpha, int sides = 9) const
        {
            if (alpha < 1.0f)
            {
                g.beginTransparencyLayer (alpha);
                paintGem (g, c, r, colour, rotation, 1.0f, sides);
                g.endTransparencyLayer();
                return;
            }
            const auto at = [&] (float radius, float a) { return Point<float> (c.x + radius * std::sin (a), c.y - radius * std::cos (a)); };
            g.setColour (juce::Colours::black.withAlpha (0.35f * alpha));
            g.fillEllipse (Rectangle<float> (r * 2.1f, r * 2.1f).withCentre ({ c.x, c.y + r * 0.10f }));
            const float step = twoPi / (float) sides, inner = r * 0.56f;
            for (int i = 0; i < sides; ++i)
            {
                const float a0 = rotation + ((float) i - 0.5f) * step, a1 = a0 + step, mid = a0 + step * 0.5f;
                const auto facet = [&] (Point<float> p, Point<float> q, Point<float> s, float facing, float bias)
                {
                    const float lit = 0.5f + 0.5f * std::cos (facing + 0.7f);
                    const auto shade = colour.interpolatedWith (juce::Colours::black, juce::jlimit (0.0f, 1.0f, 0.68f - 0.60f * lit + bias))
                                             .interpolatedWith (juce::Colours::white, 0.42f * lit * lit * lit);
                    Path t;
                    t.addTriangle (p, q, s);
                    g.setColour (shade.withMultipliedAlpha (alpha));
                    g.fillPath (t);
                    g.strokePath (t, juce::PathStrokeType (0.6f));
                };
                facet (at (r, a0), at (r, a1), at (inner, mid), mid, 0.0f);
                facet (at (inner, mid), at (r, a1), at (inner, mid + step), mid + step * 0.5f, 0.10f);
            }
            Path table;
            for (int i = 0; i < sides; ++i)
            {
                const auto p = at (inner, rotation + (float) i * step);
                if (i == 0) table.startNewSubPath (p); else table.lineTo (p);
            }
            table.closeSubPath();
            g.setGradientFill (juce::ColourGradient (colour.interpolatedWith (juce::Colours::white, 0.40f).withMultipliedAlpha (alpha), c.x - inner * 0.7f, c.y - inner,
                                                      colour.interpolatedWith (juce::Colours::black, 0.38f).withMultipliedAlpha (alpha), c.x + inner * 0.7f, c.y + inner, false));
            g.fillPath (table);
            g.setColour (juce::Colours::white.withAlpha (0.30f * alpha));
            g.strokePath (table, juce::PathStrokeType (0.7f));
        }

        void paintKnob (Graphics& g, const Knob& k)
        {
            const int index = (int) (&k - knobs.data());
            auto* param = knobParam (index);
            const bool active = isActive (k), hot = active && ((hover.kind == Hit::knob && hover.index == index) || (drag.kind == Hit::knob && drag.index == index));
            const float alpha = active ? 1.0f : 0.38f;
            const float v = param->getValue();
            constexpr float span = 2.36f;
            const float a = -span + 2.0f * span * v, ring = k.r + 6.0f;

            // Fassung und Ader
            g.setColour (pal->socket.withAlpha ((dark ? 0.85f : 0.9f) * (active ? 1.0f : 0.45f)));
            g.fillEllipse (Rectangle<float> (ring * 2.0f + 7.0f, ring * 2.0f + 7.0f).withCentre (k.c));
            g.setColour (pal->socketRim.withMultipliedAlpha (alpha));
            g.drawEllipse (Rectangle<float> (ring * 2.0f + 7.0f, ring * 2.0f + 7.0f).withCentre (k.c), 1.0f);
            Path track;
            track.addCentredArc (k.c.x, k.c.y, ring, ring, 0.0f, -span, span, true);
            g.setColour (pal->track);
            g.strokePath (track, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            const auto& range = param->getNormalisableRange();
            const bool bipolar = range.start < 0.0f && range.end > 0.0f;
            const float from = bipolar ? -span + 2.0f * span * param->convertTo0to1 (0.0f) : juce::StringRef (k.id) == juce::StringRef ("octave") ? 0.0f : -span;
            if (active && std::abs (a - from) > 0.01f)
            {
                Path vein;
                vein.addCentredArc (k.c.x, k.c.y, ring, ring, 0.0f, juce::jmin (from, a), juce::jmax (from, a), true);
                g.setColour (k.colour.withAlpha (0.28f));
                g.strokePath (vein, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (k.colour.brighter (0.25f));
                g.strokePath (vein, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }

            paintGem (g, k.c, k.r, active ? (hot ? k.colour.brighter (0.25f) : k.colour) : k.colour.withMultipliedSaturation (0.45f), a, alpha);

            // Zeiger: Kerbe von der Tafel zum Rand
            const auto at = [&] (float radius) { return Point<float> (k.c.x + radius * std::sin (a), k.c.y - radius * std::cos (a)); };
            g.setColour (Colour (0xff120a1c).withAlpha (0.75f * alpha));
            g.drawLine ({ at (k.r * 0.38f), at (k.r * 0.96f) }, 4.6f);
            g.setColour (juce::Colours::white.withAlpha (alpha));
            g.drawLine ({ at (k.r * 0.42f), at (k.r * 0.93f) }, 2.2f);

            const float y = k.c.y + ring + 17.0f;
            text (g, pb::tr ("param." + String (knobParam (index) == arpSyncParam ? "arpSync" : k.id)), Fonts::get().sans (13.0f), active ? pal->faint : pal->faint.withAlpha (0.55f), k.c.x, y, 84.0f);
            text (g, valueText (*param), Fonts::get().sans (14.0f, true), active ? pal->ink : pal->ink.withAlpha (0.45f), k.c.x, y + 17.0f, 84.0f);
        }

        static String valueText (juce::RangedAudioParameter& p)
        {
            auto t = pb::tr (p.getCurrentValueAsText());
            const auto unit = p.getLabel();
            if (unit.isNotEmpty() && ! t.endsWith (unit) && ! t.containsAnyOf ("kms")) t << " " << unit;
            return t;
        }

        void paintArp (Graphics& g) const
        {
            static constexpr const char* names[] = { "choice.arp.off", "choice.arp.up", "choice.arp.random", "choice.arp.chord" };
            const int now = juce::roundToInt (proc.param ("arp"));
            for (int i = 0; i < 4; ++i)
                paintPill (g, arpBox (i), pb::tr (names[i]), i == now, hover.kind == Hit::arp && hover.index == i, mineral::citrine);
            if (now > 0)
                paintPill (g, syncBox, pb::tr ("kit.sync"), synced(), hover.kind == Hit::sync, mineral::citrine);
        }

        static Rectangle<float> arpBox (int i) { return { 36.0f + (float) (i % 2) * 66.0f, 566.0f + (float) (i / 2) * 32.0f, 62.0f, 28.0f }; }

        const Rectangle<float> presetBox { 420.0f, 16.0f, 260.0f, 32.0f }, prevBox { 390.0f, 16.0f, 26.0f, 32.0f }, nextBox { 684.0f, 16.0f, 26.0f, 32.0f },
                               midiBox { 848.0f, 18.0f, 62.0f, 28.0f }, followBox { 918.0f, 18.0f, 84.0f, 28.0f }, bypassBox { 1024.0f, 16.0f, 32.0f, 32.0f },
                               syncBox { 36.0f, 632.0f, 128.0f, 26.0f };

        GeodeProcessor& proc;
        MenuLook look;
        juce::TooltipWindow tooltips { this, 500 };
        pb::PresetMenu presetMenu;
        std::vector<Knob> knobs;
        std::map<String, juce::RangedAudioParameter*> named;
        juce::RangedAudioParameter* arpSyncParam = nullptr;
        const Path cave = cavePath();
        const Palette* pal = nullptr;
        const Rectangle<float> germArea { 270.0f, 70.0f, 560.0f, 412.0f };
        juce::Image stone, germs;
        String germKey;
        float stoneScale = 0.0f;
        bool dark = true;
        std::array<float, GeodeDsp::total> shown {};
        Rectangle<float> rootBox, chordBox;
        Hit hover, drag;
        float startY = 0.0f, startValue = 0.0f;
        int lastSync = 8;
        juce::int64 lastState = 0;

        JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (Editor)
    };
}
