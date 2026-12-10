#include "UI/Assets.h"

#if GMZ_HAS_UI_ASSETS
#include "GmzUiAssets.h"
#endif

namespace gmz::ui
{
namespace
{
#if GMZ_HAS_UI_ASSETS
juce::MemoryBlock resource(const juce::String& file)
{
    for (int i = 0; i < GmzUiAssets::namedResourceListSize; ++i)
        if (file == GmzUiAssets::originalFilenames[i])
        {
            int size = 0;
            const char* data = GmzUiAssets::getNamedResource(GmzUiAssets::namedResourceList[i], size);
            return {data, static_cast<size_t>(size)};
        }
    return {};
}

juce::Image image(const juce::String& file)
{
    const auto data = resource(file);
    return data.isEmpty() ? juce::Image{} : juce::ImageFileFormat::loadFrom(data.getData(), data.getSize());
}
#endif

float number(const juce::var& v, float fallback = 0.0f)
{
    return v.isVoid() ? fallback : static_cast<float>(static_cast<double>(v));
}
} // namespace

Assets::Assets()
{
#if GMZ_HAS_UI_ASSETS
    const auto json = juce::JSON::parse(resource("layout.json").toString());
    if (!json.isObject())
        return;

    const auto& bg = json["panel_bg"];
    bgArea = {number(bg["x"]), number(bg["y"]), number(bg["w"]), number(bg["h"])};
    background1x = image("panel_bg@1x.png");
    background2x = image("panel_bg@2x.png");

    if (auto* stripsObject = json["strips"].getDynamicObject())
        for (const auto& [name, info] : stripsObject->getProperties())
        {
            Strip s;
            s.image1x = image(name.toString() + "@1x.png");
            s.image2x = image(name.toString() + "@2x.png");
            s.frames = static_cast<int>(info["frames"]);
            s.frame1x = static_cast<int>(info["frame_px_1x"]);
            s.frame2x = static_cast<int>(info["frame_px_2x"]);
            if (const auto* sweep = info["sweep_deg"].getArray(); sweep != nullptr && sweep->size() == 2)
            {
                s.sweepLo = number((*sweep)[0]);
                s.sweepHi = number((*sweep)[1]);
            }
            if (s.image1x.isValid() && s.frames > 0)
                strips[name.toString()] = s;
        }

    if (const auto* list = json["controls"].getArray())
        for (const auto& c : *list)
        {
            ControlInfo info;
            info.name = c["name"].toString();
            info.type = c["type"].toString();
            info.strip = c["strip"].isVoid() ? juce::String() : c["strip"].toString();
            info.centre = {number(c["x"]), number(c["y"])};
            info.topY = number(c["top_y"]);
            info.bottomY = number(c["bottom_y"]);
            info.output = static_cast<bool>(c["output"]);
            if (const auto* degs = c["positions_deg"].getArray())
                for (const auto& d : *degs)
                    info.positionsDeg.add(number(d));
            if (const auto* pos = c["positions"].getArray())
                for (const auto& p : *pos)
                    info.positions.add(p.toString());
            controlList.add(info);
        }
#endif
}

const Strip* Assets::strip(const juce::String& name) const
{
    const auto it = strips.find(name);
    return it == strips.end() ? nullptr : &it->second;
}

const ControlInfo* Assets::control(const juce::String& name) const
{
    for (const auto& c : controlList)
        if (c.name == name)
            return &c;
    return nullptr;
}

void Assets::drawFrame(juce::Graphics& g, const Strip& s, int frame, juce::Point<float> centre,
                       float size) const
{
    const bool hi = g.getInternalContext().getPhysicalPixelScaleFactor() > 1.01f && s.image2x.isValid();
    const auto& img = hi ? s.image2x : s.image1x;
    const int side = hi ? s.frame2x : s.frame1x;
    frame = juce::jlimit(0, s.frames - 1, frame);
    if (side <= 0 || (frame + 1) * side > img.getHeight())
        return;
    const float d = size > 0.0f ? size : static_cast<float>(s.frame1x);
    g.drawImage(img.getClippedImage({0, frame * side, side, side}),
                juce::Rectangle<float>{d, d}.withCentre(centre), juce::RectanglePlacement::stretchToFit);
}

void Assets::drawBackground(juce::Graphics& g) const
{
    const bool hi = g.getInternalContext().getPhysicalPixelScaleFactor() > 1.01f && background2x.isValid();
    g.drawImage(hi ? background2x : background1x, bgArea, juce::RectanglePlacement::stretchToFit);
}
void Assets::drawSteel(juce::Graphics& g, juce::Rectangle<float> area) const
{
    const bool hi = g.getInternalContext().getPhysicalPixelScaleFactor() > 1.01f && background2x.isValid();
    const auto& img = hi ? background2x : background1x;
    const int k = hi ? 2 : 1;
    // Repère @1x du fond : x 700..1150, y 360..392 = droite du bandeau du nom, acier uni.
    const juce::Rectangle<int> slice{700 * k, 360 * k, 450 * k, 32 * k};
    if (img.getBounds().contains(slice))
        g.drawImage(img.getClippedImage(slice), area, juce::RectanglePlacement::stretchToFit);
}
} // namespace gmz::ui
