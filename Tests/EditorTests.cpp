// Interface : l'éditeur s'ouvre, se met à l'échelle 50..200 %, et les câbles se tirent à la souris.
#include "PluginEditor.h"
#include "PluginProcessor.h"

#include <catch2/catch_test_macros.hpp>

namespace
{
template <typename T> T* find(juce::Component& root)
{
    if (auto* t = dynamic_cast<T*>(&root))
        return t;
    for (auto* child : root.getChildren())
        if (auto* t = find<T>(*child))
            return t;
    return nullptr;
}

juce::MouseEvent mouse(juce::Component& c, juce::Point<float> at, juce::Point<float> downAt, bool dragged)
{
    const auto now = juce::Time::getCurrentTime();
    return {juce::Desktop::getInstance().getMainMouseSource(),
            at,
            juce::ModifierKeys(juce::ModifierKeys::leftButtonModifier),
            juce::MouseInputSource::defaultPressure,
            juce::MouseInputSource::defaultOrientation,
            juce::MouseInputSource::defaultRotation,
            juce::MouseInputSource::defaultTiltX,
            juce::MouseInputSource::defaultTiltY,
            &c,
            &c,
            now,
            downAt,
            now,
            1,
            dragged};
}

// Glisser de `from` à `to` sur le calque des câbles (repère du panneau).
void drag(gmz::ui::CableLayer& cables, juce::Point<float> from, juce::Point<float> to)
{
    cables.mouseDown(mouse(cables, from, from, false));
    cables.mouseDrag(mouse(cables, (from + to) * 0.5f, from, true));
    cables.mouseDrag(mouse(cables, to, from, true));
    cables.mouseUp(mouse(cables, to, from, true));
}
} // namespace

TEST_CASE("Interface : éditeur redimensionnable de 50 à 200 %, proportions fixes", "[ui]")
{
    GrandmotherzProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    REQUIRE(editor != nullptr);
    CHECK(editor->getWidth() == GrandmotherzEditor::contentWidth);
    CHECK(editor->getHeight() == GrandmotherzEditor::contentHeight);
    auto* c = editor->getConstrainer();
    REQUIRE(c != nullptr);
    CHECK(c->getMinimumWidth() == GrandmotherzEditor::contentWidth / 2);
    CHECK(c->getMaximumWidth() == GrandmotherzEditor::contentWidth * 2);
    editor->setSize(GrandmotherzEditor::contentWidth * 2, GrandmotherzEditor::contentHeight * 2);
    auto* panel = find<gmz::ui::Panel>(*editor);
    REQUIRE(panel != nullptr);
    CHECK(panel->getScreenBounds().getWidth() == gmz::ui::Panel::baseWidth * 2);
}

TEST_CASE("Interface : câble tiré entre deux jacks, décroché, retiré", "[ui][cables]")
{
    GrandmotherzProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    auto* cables = find<gmz::ui::CableLayer>(*editor);
    REQUIRE(cables != nullptr);
    const auto clockOut = cables->jackCentre(gmz::Jack::of(gmz::Out::clock));
    const auto resetIn = cables->jackCentre(gmz::Jack::of(gmz::In::reset));
    const auto onOffIn = cables->jackCentre(gmz::Jack::of(gmz::In::onOff));
    REQUIRE(clockOut.has_value());
    REQUIRE(resetIn.has_value());
    REQUIRE(onOffIn.has_value());

    // Sortie → entrée, puis entrée → sortie (le sens du geste ne compte pas).
    drag(*cables, *clockOut, *resetIn);
    CHECK(p.getPatch().source(gmz::In::reset) == static_cast<std::int8_t>(gmz::Out::clock));
    drag(*cables, *onOffIn, *clockOut);
    CHECK(p.getPatch().source(gmz::In::onOff) == static_cast<std::int8_t>(gmz::Out::clock));

    // Décrocher le câble de RESET IN et le reposer sur ON / OFF IN... déjà patché : il remplace l'ancien.
    drag(*cables, *resetIn, *onOffIn);
    CHECK_FALSE(p.getPatch().isPatched(gmz::In::reset));
    CHECK(p.getPatch().source(gmz::In::onOff) == static_cast<std::int8_t>(gmz::Out::clock));

    // Lâché dans le vide : retiré.
    drag(*cables, *onOffIn, *onOffIn + juce::Point<float>{0.0f, -120.0f});
    CHECK(p.getPatch().empty());

    // Deux entrées entre elles : impossible, rien ne change.
    drag(*cables, *resetIn, *onOffIn);
    CHECK(p.getPatch().empty());
}

TEST_CASE("Interface : un preset câblé apparaît, chaque preset s'affiche sans erreur", "[ui][presets]")
{
    GrandmotherzProcessor p;
    std::unique_ptr<juce::AudioProcessorEditor> editor(p.createEditor());
    for (int i = 0; i < p.getPresets().numFactory(); ++i)
    {
        p.getPresets().loadFactory(i);
        juce::Thread::sleep(60);
        juce::Timer::callPendingTimersSynchronously();
        const auto image = editor->createComponentSnapshot(editor->getLocalBounds(), true, 0.5f);
        CHECK(image.isValid());
    }
}
