#include "PluginEditor.h"

GrandmotherzEditor::GrandmotherzEditor(GrandmotherzProcessor& p)
    : AudioProcessorEditor(p), topBar(p), panel(p)
{
    content.setSize(contentWidth, contentHeight);
    topBar.setBounds(0, 0, contentWidth, gmz::ui::TopBar::height);
    panel.setTopLeftPosition(0, gmz::ui::TopBar::height);
    topBar.onShift = [this](bool on) { panel.setShift(on); };
    content.addAndMakeVisible(topBar);
    content.addAndMakeVisible(panel);
    addAndMakeVisible(content);

    setResizable(true, true);
    setResizeLimits(contentWidth / 2, contentHeight / 2, contentWidth * 2, contentHeight * 2);
    if (auto* c = getConstrainer())
        c->setFixedAspectRatio(static_cast<double>(contentWidth) / static_cast<double>(contentHeight));
    setSize(contentWidth, contentHeight);
}

void GrandmotherzEditor::resized()
{
    const auto scale = static_cast<float>(getWidth()) / static_cast<float>(contentWidth);
    content.setTransform(juce::AffineTransform::scale(scale));
}
