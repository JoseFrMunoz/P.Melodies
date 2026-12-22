// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#include "ui/theme/Theme.h"

#include "BinaryData.h"

namespace pm::ui
{

namespace
{
/** Embedded typefaces, loaded once per process and shared by every plugin instance. */
struct Typefaces
{
    juce::Typeface::Ptr interRegular, interMedium, interSemiBold;
    juce::Typeface::Ptr monoRegular, monoMedium;
    juce::Typeface::Ptr displayMedium, displaySemiBold;

    static const Typefaces& get()
    {
        static const Typefaces instance;
        return instance;
    }

private:
    Typefaces()
    {
        const auto load = [] (const char* data, int size)
        { return juce::Typeface::createSystemTypefaceFor (data, (size_t) size); };

        interRegular = load (BinaryData::InterRegular_ttf, BinaryData::InterRegular_ttfSize);
        interMedium = load (BinaryData::InterMedium_ttf, BinaryData::InterMedium_ttfSize);
        interSemiBold = load (BinaryData::InterSemiBold_ttf, BinaryData::InterSemiBold_ttfSize);
        monoRegular = load (BinaryData::JetBrainsMonoRegular_ttf, BinaryData::JetBrainsMonoRegular_ttfSize);
        monoMedium = load (BinaryData::JetBrainsMonoMedium_ttf, BinaryData::JetBrainsMonoMedium_ttfSize);
        displayMedium = load (BinaryData::SpaceGroteskMedium_ttf, BinaryData::SpaceGroteskMedium_ttfSize);
        displaySemiBold = load (BinaryData::SpaceGroteskSemiBold_ttf, BinaryData::SpaceGroteskSemiBold_ttfSize);
    }
};

juce::Font makeFont (const juce::Typeface::Ptr& typeface, float size, float tracking = 0.0f)
{
    return juce::Font (juce::FontOptions().withTypeface (typeface).withPointHeight (size).withKerningFactor (tracking));
}

juce::Colour hex (juce::uint32 rgb) { return juce::Colour (0xff000000 | rgb); }
} // namespace

juce::Font Theme::ui (float size, Weight weight) const
{
    const auto& t = Typefaces::get();
    switch (weight)
    {
        case Weight::regular:  return makeFont (t.interRegular, size);
        case Weight::medium:   return makeFont (t.interMedium, size);
        case Weight::semiBold: return makeFont (t.interSemiBold, size);
    }
    return makeFont (t.interRegular, size);
}

juce::Font Theme::mono (float size, Weight weight) const
{
    const auto& t = Typefaces::get();
    return makeFont (weight == Weight::regular ? t.monoRegular : t.monoMedium, size);
}

juce::Font Theme::display (float size, Weight weight) const
{
    const auto& t = Typefaces::get();
    return makeFont (weight == Weight::semiBold ? t.displaySemiBold : t.displayMedium, size);
}

juce::Font Theme::label (float size) const
{
    return makeFont (Typefaces::get().interMedium, size, metrics.labelTracking);
}

namespace
{
Theme makeDark()
{
    Theme t;
    t.id = ThemeId::dark;
    t.key = "dark";
    t.name = juce::String (juce::CharPointer_UTF8 ("Oscuro"));
    t.description = juce::String (juce::CharPointer_UTF8 ("Por defecto"));

    // "Obsidiana y oro", the P.P. brand palette (specification §12): near-black with a cold
    // tint, warm text and an old-gold signature colour.

    auto& c = t.colours;
    c.window = hex (0x06070A);
    c.background = hex (0x0A0B0F);
    c.panel = hex (0x0F1015);
    c.panelRaised = hex (0x121318);
    c.elevated = hex (0x181A21);
    c.elevatedHigh = hex (0x1F2128);
    c.borderSubtle = hex (0x1C1E25);
    c.border = hex (0x262932);
    c.borderStrong = hex (0x2F323C);
    c.borderHover = hex (0x393C47);
    c.text = hex (0xEDE9E0);
    c.textBright = hex (0xFFFFFF);
    c.textSecondary = hex (0xD2CEC4);
    c.textMuted = hex (0x9B978E);
    c.textDim = hex (0x615E58);
    c.accent = hex (0xD4AF37);
    c.accentHover = hex (0xE8CB6A);
    c.onAccent = hex (0x06070A);
    c.danger = hex (0xE5484D);
    c.heat = hex (0xF0453A);
    c.knobCapHover = hex (0x2A2D36);
    c.knobCapBorderHover = hex (0x464A55);
    c.backdrop = juce::Colour (0x99000000);
    c.shadow = juce::Colour (0x80000000);
    c.grid = hex (0x15171D);
    c.axisText = hex (0x7E7A72);
    c.module = { hex (0xD4AF37), hex (0x8FA6BF), hex (0xC8743C), hex (0xAD374E) }; // gold, steel, copper, garnet

    // EQ bands (P.P., 2026-11-11): eight close tones around the EQ gold, from light amber (1)
    // to soft olive green (8). OKLCH lightness 0.80 and chroma 0.125, hue 62° to 146° in
    // 12° steps (the gold is at about 92°). The other themes follow the same rule around
    // their own EQ colour: hue from 30° below it, in 12° steps.
    c.eqBand = { hex (0xF7AB64), hex (0xEEB15B), hex (0xE1B856), hex (0xD3BE58),
                 hex (0xC3C55F), hex (0xB0CA6C), hex (0x9CCF7B), hex (0x87D38C) };

    // Saturation modulation (approved mockup, 2026-12-21): teal followers, lilac generators.
    c.modFollower = hex (0x4FBFA8);
    c.modGenerator = hex (0xA58BF0);
    return t;
}

// The three other looks use the colours of design 07 (P.P., 2026-12-22). Design 07 only shows
// the main surfaces, the text, the accent and a second colour; the rest of the tokens are
// steps between them. Changed from the design only where the contrast test failed: the
// accent of "Claro" is a shade darker (#0E8C74 -> #00866E) so white text on it reads at 4.5:1.

Theme makeLight()
{
    Theme t;
    t.id = ThemeId::light;
    t.key = "light";
    t.name = juce::String (juce::CharPointer_UTF8 ("Claro"));
    t.description = juce::String (juce::CharPointer_UTF8 ("Para estudios con luz"));
    t.isLight = true;

    auto& c = t.colours;
    c.window = hex (0xFAFBFC);
    c.background = hex (0xF4F5F7);
    c.panel = hex (0xFFFFFF);
    c.panelRaised = hex (0xF9FAFB);
    c.elevated = hex (0xECEEF2);
    c.elevatedHigh = hex (0xE3E6EB);
    c.borderSubtle = hex (0xE4E7EC);
    c.border = hex (0xD5D9E0);
    c.borderStrong = hex (0xC5CAD3);
    c.borderHover = hex (0xAEB4BF);
    c.text = hex (0x15181D);
    c.textBright = hex (0x000000);
    c.textSecondary = hex (0x353B45);
    c.textMuted = hex (0x5A6270);
    c.textDim = hex (0x8A919C);
    c.accent = hex (0x00866E);
    c.accentHover = hex (0x00715C);
    c.onAccent = hex (0xFFFFFF);
    c.danger = hex (0xD92D20);
    c.heat = hex (0xD92D20);
    c.knobCapHover = hex (0xDDE1E7);
    c.knobCapBorderHover = hex (0x9CA3AE);
    c.backdrop = juce::Colour (0x5915181D);
    c.shadow = juce::Colour (0x2E15181D);
    c.grid = hex (0xE9ECF0);
    c.axisText = hex (0x6B7280);
    c.module = { hex (0x00866E), hex (0xC2410C), hex (0x2F6AB0), hex (0xB3264F) }; // green, orange, blue, garnet
    c.eqBand = { hex (0x488549), hex (0x328759), hex (0x0F8968), hex (0x008977),
                 hex (0x008885), hex (0x008692), hex (0x00839E), hex (0x0080A7) }; // OKLCH L 0.56, C 0.11
    c.modFollower = hex (0x0F7F9E);
    c.modGenerator = hex (0x7A4FC9);
    return t;
}

Theme makeNeon()
{
    Theme t;
    t.id = ThemeId::neon;
    t.key = "neon";
    t.name = juce::String (juce::CharPointer_UTF8 ("Ne\xc3\xb3n"));
    t.description = juce::String (juce::CharPointer_UTF8 ("Estilo synthwave"));

    auto& c = t.colours;
    c.window = hex (0x0C0719);
    c.background = hex (0x120B24);
    c.panel = hex (0x1A1033);
    c.panelRaised = hex (0x1E1339);
    c.elevated = hex (0x2B1650);
    c.elevatedHigh = hex (0x351C5F);
    c.borderSubtle = hex (0x2A1A4D);
    c.border = hex (0x3D2470);
    c.borderStrong = hex (0x4A2C85);
    c.borderHover = hex (0x5C3A9E);
    c.text = hex (0xF3EAFF);
    c.textBright = hex (0xFFFFFF);
    c.textSecondary = hex (0xDCCDF5);
    c.textMuted = hex (0xA897C9);
    c.textDim = hex (0x6E5C93);
    c.accent = hex (0xFF4FD8);
    c.accentHover = hex (0xFF7FE3);
    c.onAccent = hex (0x1A0526);
    c.danger = hex (0xFF4D6A);
    c.heat = hex (0xFF4D4D);
    c.knobCapHover = hex (0x3A2168);
    c.knobCapBorderHover = hex (0x6A48A8);
    c.backdrop = juce::Colour (0x99050210);
    c.shadow = juce::Colour (0x80000000);
    c.grid = hex (0x1E1338);
    c.axisText = hex (0x8E7DB3);
    c.module = { hex (0xFF4FD8), hex (0x3DE1FF), hex (0xFFB443), hex (0xA6F04D) }; // pink, cyan, amber, lime
    c.eqBand = { hex (0xCC8DFF), hex (0xDD87F0), hex (0xEB81DD), hex (0xF67DC8),
                 hex (0xFF7BB1), hex (0xFF7A99), hex (0xFF7C80), hex (0xFF7F66) }; // OKLCH L 0.75, C 0.17
    c.modFollower = hex (0x4FFFC4);
    c.modGenerator = hex (0xB794FF);
    return t;
}

Theme makeVintage()
{
    Theme t;
    t.id = ThemeId::vintage;
    t.key = "vintage";
    t.name = juce::String (juce::CharPointer_UTF8 ("Vintage"));
    t.description = juce::String (juce::CharPointer_UTF8 ("C\xc3\xa1lido, tipo anal\xc3\xb3gico"));

    auto& c = t.colours;
    c.window = hex (0x221B13);
    c.background = hex (0x2B231A);
    c.panel = hex (0x352B20);
    c.panelRaised = hex (0x3A2F23);
    c.elevated = hex (0x43372A);
    c.elevatedHigh = hex (0x4D4031);
    c.borderSubtle = hex (0x45392B);
    c.border = hex (0x5A4A38);
    c.borderStrong = hex (0x685645);
    c.borderHover = hex (0x7A6650);
    c.text = hex (0xF1E6D2);
    c.textBright = hex (0xFFF8EA);
    c.textSecondary = hex (0xE0D2BA);
    c.textMuted = hex (0xBDAA8C);
    c.textDim = hex (0x8A7A62);
    c.accent = hex (0xE0913A);
    c.accentHover = hex (0xEDA85C);
    c.onAccent = hex (0x22180C);
    c.danger = hex (0xE0533D);
    c.heat = hex (0xE0533D);
    c.knobCapHover = hex (0x54463A);
    c.knobCapBorderHover = hex (0x8A7458);
    c.backdrop = juce::Colour (0x99110C07);
    c.shadow = juce::Colour (0x80000000);
    c.grid = hex (0x30271D);
    c.axisText = hex (0xA8967A);
    c.module = { hex (0xE0913A), hex (0x9DB37A), hex (0x7FAAB8), hex (0xD2685A) }; // orange, sage, faded teal, brick
    c.eqBand = { hex (0xFA9A83), hex (0xF69F73), hex (0xF0A466), hex (0xE8AA5C),
                 hex (0xDDB056), hex (0xD0B656), hex (0xC1BC5B), hex (0xB0C266) }; // OKLCH L 0.78, C 0.12
    c.modFollower = hex (0x7FC4B0);
    c.modGenerator = hex (0xB9A0DA);
    return t;
}

const std::array<Theme, numThemes>& allThemes()
{
    static const std::array<Theme, numThemes> themes { makeDark(), makeLight(), makeNeon(), makeVintage() };
    return themes;
}
} // namespace

const Theme& Theme::dark() { return get (ThemeId::dark); }

const Theme& Theme::get (ThemeId id)
{
    const auto index = juce::jlimit (0, numThemes - 1, (int) id);
    return allThemes()[(size_t) index];
}

const Theme& Theme::fromKey (const juce::String& key)
{
    for (const auto& theme : allThemes())
        if (theme.key == key)
            return theme;
    return dark();
}

float textWidth (const juce::Font& font, const juce::String& text)
{
    return juce::GlyphArrangement::getStringWidth (font, text);
}

} // namespace pm::ui
