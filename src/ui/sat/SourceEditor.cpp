// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/sat/SourceEditor.h"

#include "PluginProcessor.h"
#include "core/SatModulationStore.h"
#include "core/ValueFormat.h"
#include "dsp/mod/EnvelopeGenerator.h"
#include "ui/sat/ModulationRow.h"
#include "ui/theme/LookAndFeel.h"

namespace pm::ui
{

namespace
{
using namespace sat::mod;
using Curve = dsp::mod::EnvelopeGenerator;

juce::String text (const char* utf8) { return juce::String (juce::CharPointer_UTF8 (utf8)); }

void dontTakeFocus (juce::Component& c)
{
    c.setWantsKeyboardFocus (false);
    c.setMouseClickGrabsKeyboardFocus (false);
}

juce::String msText (float ms) { return format::milliseconds (ms); }
float msFromText (const juce::String& t) { return (float) format::parseMilliseconds (t); }

juce::NormalisableRange<float> timeRange (float start, float end, float centre)
{
    juce::NormalisableRange<float> range (start, end);
    range.setSkewForCentre (centre);
    return range;
}

// Header geometry (design 08: the header is centred 17 px from the top, a separator at 34).
constexpr int headerCentre = 17;
constexpr int separatorY = 34;
constexpr int knobDialCentre = 74; // Attack, Release and Threshold
constexpr int dialHalf = 20;       // half the standard knob's dial
} // namespace

//==============================================================================
struct SourceEditor::ValueSpec
{
    const char* label;
    const char* help;
    juce::NormalisableRange<float> range;
    float defaultValue;
    std::function<float (const Settings&)> get;
    std::function<void (Settings&, float)> set;
    Knob::Formatter toText;
    std::function<float (const juce::String&)> fromText;
};

//==============================================================================
/** Headphones: hear what the source hears. A click leaves it on, holding it is momentary. */
class SourceEditor::ListenButton final : public HoldToggleButton
{
public:
    explicit ListenButton (juce::Colour c) : HoldToggleButton ("Escuchar"), colour (c) { dontTakeFocus (*this); }

    void paintButton (juce::Graphics& g, bool isMouseOver, bool) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto r = getLocalBounds().toFloat().reduced (0.5f);
        const auto on = getToggleState();
        g.setColour (on ? colour : (isMouseOver ? theme.emphasised (c.elevatedHigh, 0.08f) : c.elevatedHigh));
        g.fillRoundedRectangle (r, 5.0f);
        if (! on)
        {
            g.setColour (isMouseOver ? c.borderHover : c.border);
            g.drawRoundedRectangle (r, 5.0f, 1.0f);
        }
        icons::draw (g, icons::Icon::headphones, getLocalBounds().toFloat(), 15.0f, on ? c.onAccent : c.textSecondary, 1.4f);
    }

private:
    juce::Colour colour;
};

//==============================================================================
/** The follower's last 2 s: what it hears (grey) and what it sends (its colour). */
class SourceEditor::FollowerGraph final : public juce::Component, public juce::SettableTooltipClient
{
public:
    FollowerGraph (const Monitor& m, int s, juce::Colour c) : monitor (m), source (s), colour (c)
    {
        setTitle (text ("Gr\xc3\xa1" "fica del seguidor"));
        setTooltip (text ("Lo que escucha el seguidor (gris) y lo que env\xc3\xad" "a a los destinos (color), en los "
                          "\xc3\xbaltimos 2 segundos. De \xe2\x88\x92" "60 dB (0) a 0 dB (1)."));
        setInterceptsMouseClicks (false, false);
    }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (c.window);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (c.borderSubtle);
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

        const auto left = 24.0f, right = (float) getWidth() - 6.0f;
        const auto top = 22.0f, bottom = (float) getHeight() - 6.0f;
        const auto yFor = [=] (float unit) { return bottom - (bottom - top) * juce::jlimit (0.0f, 1.0f, unit); };

        g.setFont (theme.mono (9.0f));
        for (const auto db : { 0, -20, -40, -60 })
        {
            const auto y = yFor (1.0f + (float) db / 60.0f);
            g.setColour (c.grid);
            g.fillRect (left, y - 0.5f, right - left, 1.0f);
            g.setColour (c.axisText);
            g.drawText (db == 0 ? juce::String ("0") : format::unicodeMinus() + juce::String (-db),
                        juce::Rectangle<float> (4.0f, y - 6.0f, 20.0f, 12.0f), juce::Justification::centredLeft, false);
        }

        // History: one point per pixel column at most.
        const auto count = monitor.getHistoryCount();
        const auto running = monitor.sources[(size_t) source].running.load (std::memory_order_relaxed);
        const auto available = running ? (int) juce::jmin ((std::uint32_t) Monitor::historyLength, count) : 0;
        constexpr int points = Monitor::historyLength;
        juce::Path in, out;
        float last = 0.0f;
        for (int i = 0; i < points; ++i)
        {
            const auto back = points - 1 - i;
            auto hear = 0.0f, send = 0.0f;
            if (back < available)
            {
                const auto n = count - 1 - (std::uint32_t) back;
                hear = monitor.historyInputAt (source, n);
                send = monitor.historyOutputAt (source, n);
            }
            const auto x = left + (right - left) * (float) i / (float) (points - 1);
            if (i == 0)
            {
                in.startNewSubPath (x, yFor (hear));
                out.startNewSubPath (x, yFor (send));
            }
            else
            {
                in.lineTo (x, yFor (hear));
                out.lineTo (x, yFor (send));
            }
            last = send;
        }

        const auto closed = [&] (const juce::Path& line)
        {
            auto p = line;
            p.lineTo (right, bottom);
            p.lineTo (left, bottom);
            p.closeSubPath();
            return p;
        };
        g.setColour (c.elevatedHigh);
        g.fillPath (closed (in));
        g.setColour (c.textDim);
        g.strokePath (in, juce::PathStrokeType (1.0f));
        g.setColour (colour.withAlpha (0.06f));
        g.fillPath (closed (out));
        g.setColour (colour);
        g.strokePath (out, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        const juce::Point<float> now { right, yFor (last) };
        g.setColour (colour.withAlpha (0.3f));
        g.fillEllipse (juce::Rectangle<float> (12.0f, 12.0f).withCentre (now));
        g.setColour (colour);
        g.fillEllipse (juce::Rectangle<float> (6.4f, 6.4f).withCentre (now));

        // Legend and current value.
        g.setColour (c.elevatedHigh);
        g.fillRoundedRectangle (left + 2.0f, 8.0f, 10.0f, 8.0f, 2.0f);
        g.setColour (c.textDim);
        g.drawRoundedRectangle (left + 2.0f, 8.0f, 10.0f, 8.0f, 2.0f, 1.0f);
        g.setColour (c.textMuted);
        g.setFont (theme.ui (9.5f));
        g.drawText ("lo que escucha", juce::Rectangle<float> (left + 17.0f, 5.0f, 90.0f, 14.0f), juce::Justification::centredLeft, false);
        g.setColour (colour);
        g.fillRect (left + 100.0f, 11.0f, 12.0f, 2.0f);
        g.setColour (c.textMuted);
        g.drawText (text ("lo que env\xc3\xad" "a a los destinos"), juce::Rectangle<float> (left + 117.0f, 5.0f, 170.0f, 14.0f),
                    juce::Justification::centredLeft, false);
        g.setColour (colour);
        g.setFont (theme.mono (10.0f));
        g.drawText (format::number (last, 2), juce::Rectangle<float> (right - 60.0f, 5.0f, 58.0f, 14.0f), juce::Justification::centredRight,
                    false);
    }

private:
    const Monitor& monitor;
    const int source;
    const juce::Colour colour;
};

//==============================================================================
/**
    The generator's envelope, with handles. The width of each stage grows with the logarithm of
    its time (the whole curve shrinks to fit when it would not); sustain has a fixed width, until
    the input falls below the threshold ("suelta").

    - Point handles: drag sideways to change the time of the stage that ends there; up and down
      (decay, release start and hold points) to change the sustain.
    - Middle dots: drag up and down to bend attack, decay or release. Double click: straight.
*/
class SourceEditor::GeneratorGraph final : public juce::Component, public juce::SettableTooltipClient
{
public:
    static constexpr int none = -1;

    GeneratorGraph (SourceEditor& e, const Monitor& m, juce::Colour c) : editor (e), monitor (m), colour (c)
    {
        setTitle ("Envolvente");
        setTooltip (text ("Envolvente\nArrastra los puntos a los lados para cambiar los tiempos y arriba o abajo para el "
                          "sustain. Los puntos peque\xc3\xb1os curvan cada tramo (doble clic: recto). La l\xc3\xadnea "
                          "\xc2\xab" "suelta\xc2\xbb es cuando la se\xc3\xb1" "al baja del umbral."));
    }

    static constexpr float scale = 13.0f;     // pixels per doubling of (1 + t / 2 ms)
    static constexpr float sustainWidth = 40.0f;

    static float widthFor (float ms) noexcept { return scale * std::log2 (1.0f + juce::jmax (0.0f, ms) / 2.0f); }
    static float msFor (float w) noexcept { return 2.0f * (std::exp2 (juce::jmax (0.0f, w) / scale) - 1.0f); }

    struct Geometry
    {
        float top, bottom, sustain, fit;
        float x0, delay, attack, decay, release, hold, end;
    };

    Geometry geometry (const Generator& gen) const
    {
        Geometry geo {};
        geo.top = 10.0f;
        geo.bottom = (float) getHeight() - 18.0f;
        geo.sustain = geo.bottom - (geo.bottom - geo.top) * juce::jlimit (0.0f, 1.0f, gen.sustain);
        geo.x0 = 24.0f;
        const auto room = (float) getWidth() - 12.0f - geo.x0 - sustainWidth;
        const auto total = widthFor (gen.delayMs) + widthFor (gen.attackMs) + widthFor (gen.decayMs) + widthFor (gen.holdMs)
                           + widthFor (gen.releaseMs);
        geo.fit = total > room ? room / total : 1.0f;
        geo.delay = geo.x0 + geo.fit * widthFor (gen.delayMs);
        geo.attack = geo.delay + geo.fit * widthFor (gen.attackMs);
        geo.decay = geo.attack + geo.fit * widthFor (gen.decayMs);
        geo.release = geo.decay + sustainWidth;
        geo.hold = geo.release + geo.fit * widthFor (gen.holdMs);
        geo.end = geo.hold + geo.fit * widthFor (gen.releaseMs);
        return geo;
    }

    juce::Point<float> handlePosition (const Geometry& geo, const Generator& gen, int handle) const
    {
        const auto mid = [&] (float x0, float x1, float y0, float y1, float slope)
        { return juce::Point<float> ((x0 + x1) * 0.5f, y0 + (y1 - y0) * Curve::curve (0.5f, Curve::maxCurve * slope)); };
        switch (handle)
        {
            case delayEnd:      return { geo.delay, geo.bottom };
            case attackEnd:     return { geo.attack, geo.top };
            case decayEnd:      return { geo.decay, geo.sustain };
            case releaseStart:  return { geo.release, geo.sustain };
            case holdEnd:       return { geo.hold, geo.sustain };
            case releaseEnd:    return { geo.end, geo.bottom };
            case attackSlope:   return mid (geo.delay, geo.attack, geo.bottom, geo.top, gen.attackSlope);
            case decaySlope:    return mid (geo.attack, geo.decay, geo.top, geo.sustain, gen.decaySlope);
            case releaseSlope:  return mid (geo.hold, geo.end, geo.sustain, geo.bottom, gen.releaseSlope);
            default:            return {};
        }
    }

    /** Handle under a point (slope dots first: they are smaller and may sit near a point). */
    int handleAt (juce::Point<float> p) const
    {
        const auto gen = editor.generator();
        const auto geo = geometry (gen);
        auto best = (int) none;
        auto bestDistance = 8.0f;
        for (const auto h : { attackSlope, decaySlope, releaseSlope, delayEnd, attackEnd, decayEnd, releaseStart, holdEnd, releaseEnd })
        {
            const auto d = handlePosition (geo, gen, h).getDistanceFrom (p);
            if (d < bestDistance - (h >= attackSlope ? 1.0f : 0.0f))
            {
                bestDistance = d;
                best = h;
            }
        }
        return best;
    }

    void paint (juce::Graphics& g) override
    {
        const auto& theme = themeOf (*this);
        const auto& c = theme.colours;
        const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
        g.setColour (c.window);
        g.fillRoundedRectangle (bounds, 6.0f);
        g.setColour (c.borderSubtle);
        g.drawRoundedRectangle (bounds, 6.0f, 1.0f);

        const auto gen = editor.generator();
        const auto geo = geometry (gen);
        const auto right = (float) getWidth() - 6.0f;
        g.setColour (c.grid);
        for (const auto y : { geo.top, (geo.top + geo.bottom) * 0.5f, geo.bottom })
            g.fillRect (18.0f, y - 0.5f, right - 18.0f, 1.0f);
        g.setColour (c.axisText);
        g.setFont (theme.mono (9.0f));
        g.drawText ("1", juce::Rectangle<float> (5.0f, geo.top - 6.0f, 12.0f, 12.0f), juce::Justification::centredLeft, false);
        g.drawText ("0", juce::Rectangle<float> (5.0f, geo.bottom - 6.0f, 12.0f, 12.0f), juce::Justification::centredLeft, false);

        // The curve.
        juce::Path p;
        p.startNewSubPath (geo.x0, geo.bottom);
        p.lineTo (geo.delay, geo.bottom);
        const auto segment = [&p] (float x0, float x1, float y0, float y1, float slope)
        {
            const auto steps = juce::jmax (2, (int) ((x1 - x0) / 3.0f));
            for (int i = 1; i <= steps; ++i)
            {
                const auto u = (float) i / (float) steps;
                p.lineTo (x0 + (x1 - x0) * u, y0 + (y1 - y0) * Curve::curve (u, Curve::maxCurve * slope));
            }
        };
        segment (geo.delay, geo.attack, geo.bottom, geo.top, gen.attackSlope);
        segment (geo.attack, geo.decay, geo.top, geo.sustain, gen.decaySlope);
        p.lineTo (geo.hold, geo.sustain);
        segment (geo.hold, geo.end, geo.sustain, geo.bottom, gen.releaseSlope);

        auto fill = p;
        fill.lineTo (geo.x0, geo.bottom);
        fill.closeSubPath();
        g.setColour (colour.withAlpha (0.13f));
        g.fillPath (fill);
        g.setColour (colour);
        g.strokePath (p, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // When the signal falls below the threshold.
        {
            juce::Path dashed;
            const float dashes[] = { 3.0f, 3.0f };
            juce::Path line;
            line.startNewSubPath (geo.release, geo.top - 4.0f);
            line.lineTo (geo.release, geo.bottom);
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, line, dashes, 2);
            g.setColour (c.textDim);
            g.fillPath (dashed);
            g.setColour (c.textMuted);
            g.setFont (theme.ui (9.0f));
            g.drawText ("suelta", juce::Rectangle<float> (geo.release + 4.0f, 0.0f, 40.0f, 12.0f), juce::Justification::centredLeft, false);
        }

        // Stage letters.
        g.setColour (c.textMuted);
        g.setFont (theme.ui (9.0f, Weight::medium));
        const auto letter = [&] (const char* s, float x0, float x1)
        {
            if (x1 - x0 >= 7.0f)
                g.drawText (s, juce::Rectangle<float> (x0, geo.bottom + 3.0f, x1 - x0, 13.0f), juce::Justification::centred, false);
        };
        letter ("D", geo.x0, geo.delay);
        letter ("A", geo.delay, geo.attack);
        letter ("D", geo.attack, geo.decay);
        letter ("S", geo.decay, geo.release);
        letter ("H", geo.release, geo.hold);
        letter ("R", geo.hold, geo.end);

        // Where the envelope is now.
        const auto& live = monitor.sources[(size_t) editor.getSource()];
        if (live.running.load (std::memory_order_relaxed))
        {
            const auto stage = (Curve::Stage) live.stage.load (std::memory_order_relaxed);
            const auto u = juce::jlimit (0.0f, 1.0f, live.progress.load (std::memory_order_relaxed));
            std::optional<juce::Point<float>> now;
            const auto along = [&] (float x0, float x1, float y0, float y1, float slope)
            { return juce::Point<float> (x0 + (x1 - x0) * u, y0 + (y1 - y0) * Curve::curve (u, Curve::maxCurve * slope)); };
            switch (stage)
            {
                case Curve::Stage::delay:   now = juce::Point<float> (geo.x0 + (geo.delay - geo.x0) * u, geo.bottom); break;
                case Curve::Stage::attack:  now = along (geo.delay, geo.attack, geo.bottom, geo.top, gen.attackSlope); break;
                case Curve::Stage::decay:   now = along (geo.attack, geo.decay, geo.top, geo.sustain, gen.decaySlope); break;
                case Curve::Stage::sustain: now = juce::Point<float> ((geo.decay + geo.release) * 0.5f, geo.sustain); break;
                case Curve::Stage::hold:    now = juce::Point<float> (geo.release + (geo.hold - geo.release) * u, geo.sustain); break;
                case Curve::Stage::release: now = along (geo.hold, geo.end, geo.sustain, geo.bottom, gen.releaseSlope); break;
                case Curve::Stage::idle:
                default: break;
            }
            if (now.has_value())
            {
                g.setColour (colour.withAlpha (0.35f));
                g.fillRect (now->x - 0.5f, geo.top, 1.0f, geo.bottom - geo.top);
                g.setColour (colour.withAlpha (0.35f));
                g.fillEllipse (juce::Rectangle<float> (14.0f, 14.0f).withCentre (*now));
                g.setColour (colour);
                g.fillEllipse (juce::Rectangle<float> (6.4f, 6.4f).withCentre (*now));
            }
        }

        // Handles.
        for (const auto h : { attackSlope, decaySlope, releaseSlope })
        {
            const auto r = (h == hovered || h == dragged) ? 4.0f : 3.0f;
            const auto area = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (handlePosition (geo, gen, h));
            g.setColour (c.window);
            g.fillEllipse (area);
            g.setColour (colour);
            g.drawEllipse (area, 1.4f);
        }
        for (const auto h : { delayEnd, attackEnd, decayEnd, releaseStart, holdEnd, releaseEnd })
        {
            const auto r = (h == hovered || h == dragged) ? 5.2f : 4.2f;
            const auto area = juce::Rectangle<float> (2.0f * r, 2.0f * r).withCentre (handlePosition (geo, gen, h));
            g.setColour (c.text);
            g.fillEllipse (area);
            g.setColour (colour);
            g.drawEllipse (area, 1.5f);
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHovered (handleAt (e.position)); }
    void mouseExit (const juce::MouseEvent&) override { setHovered (none); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        dragged = handleAt (e.position);
        downPosition = e.position;
        start = editor.generator();
        startFit = geometry (start).fit;
        repaint();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (dragged == none)
            return;
        const auto fine = e.mods.isCtrlDown() || e.mods.isCommandDown() ? 0.25f : 1.0f;
        const auto dx = (e.position.x - downPosition.x) * fine / juce::jmax (0.05f, startFit);
        const auto dy = (e.position.y - downPosition.y) * fine;
        const auto geo = geometry (start);
        const auto sustainFromDrag = [&] { return juce::jlimit (0.0f, 1.0f, start.sustain - dy / (geo.bottom - geo.top)); };
        const auto time = [&] (float ms, float lowest, float highest) { return juce::jlimit (lowest, highest, msFor (widthFor (ms) + dx)); };
        const auto up = -dy / 60.0f;
        const auto h = dragged;
        auto next = start;
        switch (h)
        {
            case delayEnd:     next.delayMs = time (start.delayMs, 0.0f, maxStageMs); break;
            case attackEnd:    next.attackMs = time (start.attackMs, minStageMs, maxStageMs); break;
            case decayEnd:     next.decayMs = time (start.decayMs, minStageMs, maxStageMs); next.sustain = sustainFromDrag(); break;
            case releaseStart: next.sustain = sustainFromDrag(); break;
            case holdEnd:      next.holdMs = time (start.holdMs, 0.0f, maxStageMs); next.sustain = sustainFromDrag(); break;
            case releaseEnd:   next.releaseMs = time (start.releaseMs, minStageMs, maxGeneratorReleaseMs); break;
            case attackSlope:  next.attackSlope = juce::jlimit (-1.0f, 1.0f, start.attackSlope - up); break;
            case decaySlope:   next.decaySlope = juce::jlimit (-1.0f, 1.0f, start.decaySlope + up); break;
            case releaseSlope: next.releaseSlope = juce::jlimit (-1.0f, 1.0f, start.releaseSlope + up); break;
            default: break;
        }
        // Sideways drags only move times; a point dragged sideways a bit does not touch the sustain.
        if (std::abs (dy) < 3.0f)
            next.sustain = start.sustain;
        setGenerator (next);
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        dragged = none;
        repaint();
    }

    void mouseDoubleClick (const juce::MouseEvent& e) override
    {
        auto next = editor.generator();
        switch (handleAt (e.position))
        {
            case attackSlope:  next.attackSlope = 0.0f; break;
            case decaySlope:   next.decaySlope = 0.0f; break;
            case releaseSlope: next.releaseSlope = 0.0f; break;
            default: return;
        }
        setGenerator (next);
    }

    // For the tests.
    juce::Point<float> getHandlePosition (int handle) const
    {
        const auto gen = editor.generator();
        return handlePosition (geometry (gen), gen, handle);
    }

private:
    void setHovered (int h)
    {
        if (h != hovered)
        {
            hovered = h;
            setMouseCursor (h == none ? juce::MouseCursor::NormalCursor : juce::MouseCursor::PointingHandCursor);
            repaint();
        }
    }

    void setGenerator (const Generator& next)
    {
        const auto index = (size_t) (editor.getSource() - maxFollowers);
        editor.edit ([index, next] (Settings& m)
        {
            const auto exists = m.generators[index].exists;
            const auto inputNow = m.generators[index].input;
            m.generators[index] = next;
            m.generators[index].exists = exists;
            m.generators[index].input = inputNow;
        });
        repaint();
    }

    SourceEditor& editor;
    const Monitor& monitor;
    const juce::Colour colour;
    int hovered = none;
    int dragged = none;
    Generator start;
    float startFit = 1.0f;
    juce::Point<float> downPosition;
};

//==============================================================================
SourceEditor::SourceEditor (PMelodiesProcessor& p, int s, std::function<int()> bands)
    : processor (p),
      store (p.getSatModulation()),
      source (s),
      isGenerator (sat::mod::isGenerator (s)),
      numBands (std::move (bands)),
      mode (isGenerator ? juce::StringArray { "Normal", "Sustain neutro" } : juce::StringArray { "Envolvente", "Transitorio" }),
      close ("Cerrar", icons::Icon::close, 13.0f)
{
    const auto& theme = themeOf (*this);
    const auto colour = theme.modulationColour (source);
    setTitle (modview::sourceName (source));

    input.setTooltip (isGenerator ? text ("Disparo\nLa se\xc3\xb1" "al que lo dispara: la entrada del plugin, el sidechain o "
                                          "una banda (antes de procesarla).")
                                  : text ("Escucha\nLa se\xc3\xb1" "al que sigue: la entrada del plugin, el sidechain o una "
                                          "banda (antes de procesarla)."));
    input.onChange = [this] (int index)
    {
        edit ([this, index] (Settings& m)
        {
            if (isGenerator)
                m.generators[(size_t) (source - maxFollowers)].input = index;
            else
                m.followers[(size_t) source].input = index;
        });
    };

    mode.setCompact (true);
    mode.setTooltip (isGenerator
                         ? text ("Rango\nNormal: env\xc3\xad" "a de 0 a 1. Sustain neutro: resta el sustain, as\xc3\xad que "
                                 "mientras se mantiene no cambia nada; el ataque empuja hacia un lado y el final, hacia el otro.")
                         : text ("Modo\nEnvolvente: sigue el volumen. Transitorio: solo responde a los golpes, no al sonido "
                                 "sostenido."));
    mode.onChange = [this] (int index)
    {
        edit ([this, index] (Settings& m)
        {
            if (isGenerator)
                m.generators[(size_t) (source - maxFollowers)].neutralSustain = index == 1;
            else
                m.followers[(size_t) source].transient = index == 1;
        });
    };

    listen = std::make_unique<ListenButton> (colour);
    listen->setTooltip (text ("Escuchar\nOyes la se\xc3\xb1" "al que recibe esta fuente, en lugar de la salida. Un clic lo deja "
                              "activado; mantenerlo pulsado lo activa solo mientras lo pulsas. Manda sobre el solo de las "
                              "bandas. No se guarda."));
    listen->onChange = [this] (bool on)
    {
        if (on)
            processor.setSaturationListenSource (source);
        else if (processor.getSaturationListenSource() == source)
            processor.setSaturationListenSource (-1);
    };

    close.setTooltip (text ("Cerrar\nCierra el editor. La fuente y sus conexiones siguen funcionando."));
    close.onClick = [this]
    {
        if (onClose)
            onClose();
    };

    for (auto* c : std::initializer_list<juce::Component*> { &input, &mode, listen.get(), &close })
    {
        dontTakeFocus (*c);
        addAndMakeVisible (c);
    }

    auto& monitor = processor.getSaturationMonitor();
    if (! isGenerator)
    {
        graph = std::make_unique<FollowerGraph> (monitor, source, colour);
        const auto f = [this] (const Settings& m) -> const Follower& { return m.followers[(size_t) source]; };
        addKnob ({ "Attack", "Attack\nLo que tarda en subir cuando la se\xc3\xb1" "al sube.",
                   timeRange (minFollowerAttackMs, maxFollowerAttackMs, 10.0f), Follower {}.attackMs,
                   [f] (const Settings& m) { return f (m).attackMs; },
                   [this] (Settings& m, float v) { m.followers[(size_t) source].attackMs = v; }, msText, msFromText },
                 Knob::Style::standard);
        addKnob ({ "Release", "Release\nLo que tarda en bajar cuando la se\xc3\xb1" "al baja.",
                   timeRange (minFollowerReleaseMs, maxFollowerReleaseMs, 150.0f), Follower {}.releaseMs,
                   [f] (const Settings& m) { return f (m).releaseMs; },
                   [this] (Settings& m, float v) { m.followers[(size_t) source].releaseMs = v; }, msText, msFromText },
                 Knob::Style::standard);
    }
    else
    {
        graph = std::make_unique<GeneratorGraph> (*this, monitor, colour);
        const auto g = (size_t) (source - maxFollowers);
        const auto get = [g] (float Generator::*field) { return [g, field] (const Settings& m) { return m.generators[g].*field; }; };
        const auto set = [g] (float Generator::*field) { return [g, field] (Settings& m, float v) { m.generators[g].*field = v; }; };
        const Generator defaults;

        addKnob ({ "Threshold",
                   "Threshold\nNivel que dispara la envolvente. Se vuelve a disparar cuando la se\xc3\xb1" "al baja 3 dB por "
                   "debajo y vuelve a pasarlo. El anillo exterior muestra el nivel que llega.",
                   juce::NormalisableRange<float> (minThresholdDb, maxThresholdDb), defaults.thresholdDb, get (&Generator::thresholdDb),
                   set (&Generator::thresholdDb), [] (float v) { return format::number (v, 1, true) + " dB"; },
                   [] (const juce::String& t) { return (float) format::parseNumber (t); } },
                 Knob::Style::standard);
        threshold = knobs.back().get();

        addKnob ({ "Delay", "Delay\nEspera antes de empezar el ataque.", timeRange (0.0f, maxStageMs, 100.0f), defaults.delayMs,
                   get (&Generator::delayMs), set (&Generator::delayMs), msText, msFromText },
                 Knob::Style::valueOnly);
        addKnob ({ "Attack", "Attack\nLo que tarda en subir de 0 a 1.", timeRange (minStageMs, maxStageMs, 50.0f), defaults.attackMs,
                   get (&Generator::attackMs), set (&Generator::attackMs), msText, msFromText },
                 Knob::Style::valueOnly);
        addKnob ({ "Decay", "Decay\nLo que tarda en bajar de 1 al sustain.", timeRange (minStageMs, maxStageMs, 200.0f), defaults.decayMs,
                   get (&Generator::decayMs), set (&Generator::decayMs), msText, msFromText },
                 Knob::Style::valueOnly);
        addKnob ({ "Sustain", "Sustain\nNivel en el que se queda mientras la se\xc3\xb1" "al sigue por encima del umbral.",
                   juce::NormalisableRange<float> (0.0f, 1.0f), defaults.sustain, get (&Generator::sustain), set (&Generator::sustain),
                   [] (float v) { return format::percent (v * 100.0f); },
                   [] (const juce::String& t) { return (float) format::parseNumber (t) / 100.0f; } },
                 Knob::Style::valueOnly);
        addKnob ({ "Hold", "Hold\nLo que se mantiene en el sustain despu\xc3\xa9s de que la se\xc3\xb1" "al baje del umbral.",
                   timeRange (0.0f, maxStageMs, 100.0f), defaults.holdMs, get (&Generator::holdMs), set (&Generator::holdMs), msText,
                   msFromText },
                 Knob::Style::valueOnly);
        addKnob ({ "Release", "Release\nLo que tarda en volver a 0.", timeRange (minStageMs, maxGeneratorReleaseMs, 300.0f),
                   defaults.releaseMs, get (&Generator::releaseMs), set (&Generator::releaseMs), msText, msFromText },
                 Knob::Style::valueOnly);
    }
    addAndMakeVisible (*graph);

    setSize (width, height);
    refresh();
}

SourceEditor::~SourceEditor()
{
    // Closing the editor never leaves the source being heard behind the user's back.
    if (processor.getSaturationListenSource() == source)
        processor.setSaturationListenSource (-1);
}

HoldToggleButton& SourceEditor::getListenButton() noexcept { return *listen; }

juce::Point<float> SourceEditor::getHandlePosition (GeneratorHandle handle) const
{
    if (auto* g = dynamic_cast<GeneratorGraph*> (graph.get()))
        return g->getHandlePosition (handle);
    return {};
}

Knob* SourceEditor::findKnob (const juce::String& label) const
{
    for (size_t i = 0; i < knobs.size(); ++i)
        if (knobLabels[i] == label)
            return knobs[i].get();
    return nullptr;
}

void SourceEditor::addKnob (const ValueSpec& spec, Knob::Style style)
{
    auto get = spec.get;
    auto set = spec.set;
    Knob::Value value { spec.range, spec.defaultValue, [this, get] { return get (store.get()); },
                        [this, set] (float v, bool) { edit ([&set, v] (Settings& m) { set (m, v); }); }, spec.toText,
                        spec.fromText };
    auto knob = std::make_unique<Knob> (std::move (value), text (spec.label), style);
    knob->setAccentColour (themeOf (*this).modulationColour (source));
    knob->setFormatter (spec.toText);
    knob->setTooltip (text (spec.help));
    if (style == Knob::Style::valueOnly)
    {
        knob->setDoubleClickTypes (true);
        knob->setValueJustification (juce::Justification::centredLeft);
    }
    addAndMakeVisible (*knob);
    knobLabels.push_back (text (spec.label));
    knobs.push_back (std::move (knob));
}

void SourceEditor::edit (const std::function<void (Settings&)>& change) { store.edit (change); }

Follower SourceEditor::follower() const { return store.get().followers[(size_t) juce::jlimit (0, maxFollowers - 1, source)]; }

Generator SourceEditor::generator() const
{
    return store.get().generators[(size_t) juce::jlimit (0, maxGenerators - 1, source - maxFollowers)];
}

void SourceEditor::refreshInputs()
{
    const auto bands = numBands != nullptr ? numBands() : 1;
    if (bands != shownBands)
    {
        shownBands = bands;
        input.setItems (modview::inputChoices (bands));
    }
    const auto current = store.get().input (source);
    if (input.getSelectedIndex() != current)
        input.setSelectedIndex (current, juce::dontSendNotification);
}

void SourceEditor::refresh()
{
    refreshInputs();
    const auto modeIndex = isGenerator ? (generator().neutralSustain ? 1 : 0) : (follower().transient ? 1 : 0);
    if (mode.getSelectedIndex() != modeIndex)
        mode.setSelectedIndex (modeIndex, juce::dontSendNotification);

    listen->setOn (processor.getSaturationListenSource() == source);
    for (auto& knob : knobs)
        knob->refresh();
    graph->repaint();

    if (threshold != nullptr)
    {
        const auto db = processor.getSaturationMonitor().sources[(size_t) source].inputDb.load (std::memory_order_relaxed);
        if (std::abs (db - shownInputDb) > 0.05f)
        {
            shownInputDb = db;
            repaint (threshold->getBounds().expanded (8));
        }
    }
}

void SourceEditor::lookAndFeelChanged()
{
    for (auto& knob : knobs)
        knob->setAccentColour (themeOf (*this).modulationColour (source));
}

void SourceEditor::paint (juce::Graphics& g)
{
    const auto& theme = themeOf (*this);
    const auto& c = theme.colours;
    const auto colour = theme.modulationColour (source);
    const auto bounds = getLocalBounds().toFloat().reduced (0.5f);
    g.setColour (c.elevated);
    g.fillRoundedRectangle (bounds, theme.metrics.radiusCard);
    g.setColour (c.borderStrong);
    g.drawRoundedRectangle (bounds, theme.metrics.radiusCard, 1.0f);

    modview::drawSourceDot (g, { 16.0f, (float) headerCentre }, colour);
    g.setColour (c.text);
    g.setFont (theme.ui (13.0f, Weight::semiBold));
    g.drawText (modview::sourceName (source), nameArea, juce::Justification::centredLeft, false);
    g.setColour (c.textMuted);
    g.setFont (theme.label());
    g.drawText (isGenerator ? "DISPARO" : "ESCUCHA", inputLabel, juce::Justification::centredLeft, false);
    g.drawText (isGenerator ? "RANGO" : "MODO", modeLabel, juce::Justification::centredLeft, false);
    g.setColour (c.border);
    g.fillRect (8, separatorY, getWidth() - 16, 1);

    if (threshold != nullptr)
    {
        // The level that reaches the generator, around Threshold, on the knob's own scale.
        const auto centre = juce::Point<float> ((float) threshold->getBounds().getCentreX(), (float) (threshold->getY() + dialHalf));
        const auto start = juce::MathConstants<float>::pi * -0.75f;
        const auto sweep = juce::MathConstants<float>::pi * 1.5f;
        const auto unit = juce::jlimit (0.0f, 1.0f, (shownInputDb - minThresholdDb) / (maxThresholdDb - minThresholdDb));
        juce::Path track, level;
        track.addCentredArc (centre.x, centre.y, 23.5f, 23.5f, 0.0f, start, start + sweep, true);
        g.setColour (c.border.withAlpha (0.8f));
        g.strokePath (track, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        if (unit > 0.0f)
        {
            level.addCentredArc (centre.x, centre.y, 23.5f, 23.5f, 0.0f, start, start + sweep * unit, true);
            g.setColour (colour.withAlpha (0.55f));
            g.strokePath (level, juce::PathStrokeType (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    // Labels of the generator's values.
    if (isGenerator)
    {
        g.setColour (c.textMuted);
        g.setFont (theme.label());
        for (size_t i = 0; i < knobs.size(); ++i)
            if (knobs[i].get() != threshold)
            {
                const auto b = knobs[i]->getBounds();
                g.drawText (knobLabels[i].toUpperCase(), juce::Rectangle<int> (b.getX(), b.getY() - 13, b.getWidth(), 12),
                            juce::Justification::centredLeft, false);
            }
    }
}

void SourceEditor::resized()
{
    const auto& theme = themeOf (*this);
    const auto nameWidth = (int) std::ceil (textWidth (theme.ui (13.0f, Weight::semiBold), modview::sourceName (source)));
    nameArea = { 30, headerCentre - 9, nameWidth + 2, 18 };
    auto x = nameArea.getRight() + 16;

    const auto labelWidth = [&] (const char* s) { return (int) std::ceil (textWidth (theme.label(), s)) + 4; };
    const auto inputText = isGenerator ? "DISPARO" : "ESCUCHA";
    inputLabel = { x, headerCentre - 7, labelWidth (inputText), 14 };
    x = inputLabel.getRight() + 6;
    input.setBounds (x, headerCentre - 11, 96, 22);
    x = input.getRight() + 14;

    const auto modeText = isGenerator ? "RANGO" : "MODO";
    modeLabel = { x, headerCentre - 7, labelWidth (modeText), 14 };
    x = modeLabel.getRight() + 6;
    const auto selectorWidth = mode.getPreferredBounds().getWidth();
    mode.setBounds (x, headerCentre - 11, selectorWidth, 22);
    x = mode.getRight() + 12;
    listen->setBounds (x, headerCentre - 11, 24, 22);
    close.setBounds (getWidth() - 32, headerCentre - 11, 24, 22);

    const auto placeKnob = [] (Knob& knob, int centreX)
    {
        const auto size = knob.getPreferredBounds();
        knob.setBounds (centreX - size.getWidth() / 2, knobDialCentre - dialHalf, size.getWidth(), size.getHeight());
    };

    if (! isGenerator)
    {
        graph->setBounds (12, 44, 400, 102);
        placeKnob (*knobs[0], 458);
        placeKnob (*knobs[1], 546);
        return;
    }

    placeKnob (*threshold, 40);
    graph->setBounds (82, 44, 336, 102);
    int i = 0;
    for (auto& knob : knobs)
    {
        if (knob.get() == threshold)
            continue;
        const auto cx = 436 + (i % 2) * 82;
        const auto cy = 52 + (i / 2) * 32;
        knob->setBounds (cx, cy + 5, 72, 18);
        ++i;
    }
}

} // namespace pm::ui
