// SPDX-License-Identifier: AGPL-3.0-or-later
// Copyright (C) 2026 JoseFrMunoz
// This file is part of P.Melodies. See LICENSE for the full license text.

#pragma once

#include "core/Module.h"
#include "ui/comp/CompPanel.h"
#include "ui/dist/DistPanel.h"
#include "ui/eq/EqPanel.h"
#include "ui/sat/SatPanel.h"

#include <juce_gui_basics/juce_gui_basics.h>

#include <memory>

namespace pm
{
class PMelodiesProcessor;
}

namespace pm::ui
{

/**
    Right panel: the selected module at full size. The EQ has its page since phase 1, the
    compressor since phase 2, the saturation since phase 3 and the distortion since phase 4.
*/
class ModulePanel final : public juce::Component
{
public:
    explicit ModulePanel (PMelodiesProcessor& processor);

    void setModule (ModuleId id);

    /** The "i" next to the page's title: opens the module's information card. */
    std::function<void (ModuleId)> onInfoClicked;
    juce::Button& getInfoButton() noexcept { return infoButton; }
    ModuleId getModule() const noexcept { return module; }

    /** 30 times a second from the editor. */
    void refresh();

    /** The EQ page (always exists; visible while the EQ is selected). */
    EqPanel& getEqPanel() noexcept { return eqPanel; }

    /** The compressor page (always exists; visible while the compressor is selected). */
    CompPanel& getCompPanel() noexcept { return compPanel; }

    /** The saturation page (always exists; visible while the saturation is selected). */
    SatPanel& getSatPanel() noexcept { return satPanel; }

    /** The distortion page (always exists; visible while the distortion is selected). */
    DistPanel& getDistPanel() noexcept { return distPanel; }

    void paint (juce::Graphics&) override;
    void resized() override;
    void lookAndFeelChanged() override;

private:
    void placeInfoButton();

    ModuleId module = ModuleId::eq;
    EqPanel eqPanel;
    CompPanel compPanel;
    SatPanel satPanel;
    DistPanel distPanel;
    IconButton infoButton { juce::String (juce::CharPointer_UTF8 ("Informaci\xc3\xb3n del m\xc3\xb3" "dulo")), icons::Icon::info, 15.0f };
};

} // namespace pm::ui
