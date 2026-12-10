// GmzRender : outils hors temps réel.
//   GmzRender --ui <dossier>   capture PNG du panneau (taille de base et ×2) pour comparer à la photo de référence
#include "PluginProcessor.h"
#include "UI/Panel.h"

#include <juce_gui_basics/juce_gui_basics.h>

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    if (argc < 3 || juce::String(argv[1]) != "--ui")
    {
        std::fprintf(stderr, "usage : GmzRender --ui <dossier>\n");
        return 1;
    }
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[2]);
    dir.createDirectory();

    for (int factor : {1, 2})
    {
        gmz::ui::Panel panel;
        panel.setSize(gmz::ui::Panel::baseWidth * factor, gmz::ui::Panel::baseHeight * factor);
        const auto image = panel.createComponentSnapshot(panel.getLocalBounds(), true, 1.0f);
        const auto file = dir.getChildFile(factor == 1 ? "panneau.png" : "panneau@2x.png");
        file.deleteFile();
        juce::FileOutputStream out(file);
        juce::PNGImageFormat png;
        if (!out.openedOk() || !png.writeImageToStream(image, out))
            return 2;
        std::printf("%s\n", file.getFullPathName().toRawUTF8());
    }
    return 0;
}
