// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/Module.h"
#include "ui/components/Buttons.h"

#include <functional>

namespace pm::ui
{

/**
    The information card of a module (P.P.'s phase 5 answer 8): what the module does and what
    each control does, from docs/dsp (ModuleHelp). An overlay over the window below the
    header; Esc, the X or a click outside the card closes it. Long texts scroll.
*/
class InfoCard final : public juce::Component
{
public:
    explicit InfoCard (ModuleId module);
    ~InfoCard() override;

    ModuleId getModule() const noexcept { return module; }

    std::function<void()> onClose;

    /** Height of the whole text at the card's width (tests: every entry is laid out). */
    int getTextHeight() const;
    juce::Viewport& getViewport() noexcept { return viewport; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

private:
    class Text;

    juce::Rectangle<int> card() const;
    void close();

    ModuleId module;
    std::unique_ptr<Text> text;
    juce::Viewport viewport;
    IconButton closeButton { "Cerrar", icons::Icon::close };
};

} // namespace pm::ui
