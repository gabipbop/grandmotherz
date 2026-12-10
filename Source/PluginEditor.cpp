#include "PluginEditor.h"

GrandmotherzEditor::GrandmotherzEditor(GrandmotherzProcessor& p) : AudioProcessorEditor(p)
{
    addAndMakeVisible(panel);
    const auto w = gmz::ui::Panel::baseWidth;
    const auto h = gmz::ui::Panel::baseHeight;
    setResizable(true, true);
    setResizeLimits(w / 2, h / 2, w * 2, h * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio(static_cast<double>(w) / static_cast<double>(h));
    setSize(w, h);
}

void GrandmotherzEditor::resized()
{
    panel.setBounds(getLocalBounds());
}
