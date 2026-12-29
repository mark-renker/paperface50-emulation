// Paperface 50 — main panel view (three panel rows + I/O strip), banana-cable
// interaction layer, and the plugin editor: pinned header (presets, zoom), corner
// drag zooms with the proportions locked, and past screen size the panel scrolls
// (the same window rules as Serge Animal TKB v2; zoom is saved with the session).
#pragma once
#include "ModulePanels.h"
#include "../plugin/PluginProcessor.h"
#include "../engine/PatchFile.h"
#include <optional>

namespace pf50ui {

constexpr float RAIL_IN = 0.24f;   // wooden side rails, inches
constexpr int   HEADER_H = 36;
constexpr int   ROW_GAP = 20;
constexpr float IO_H_IN = 1.24f;

inline juce::RangedAudioParameter& ModuleComp::ctlParam (int ctlIdx)
{
    auto* p = proc.apvts.getParameter (PF50Processor::paramID (mod, ctlIdx));
    jassert (p != nullptr);
    return *p;
}

inline ButtonW* ModuleComp::addButton (int ctlIdx, float x, float y, float r)
{
    auto* b = new ButtonW();
    auto* modPtr = &mod;
    auto* procPtr = &proc;
    b->onPress = [procPtr, modPtr, ctlIdx] (bool down) { procPtr->setMomentary (modPtr, ctlIdx, down); };
    buttons.add (b);
    addAndMakeVisible (b);
    b->setBounds (pxr (sq (tx (x), y, r)));
    return b;
}

inline void buildIOStrip (ModuleComp& c, pf50::IOStrip& io, float wIn)
{
    juce::ignoreUnused (io);
    using IO = pf50::IOStrip;
    c.darkFace = true;
    const float y = 0.42f;
    float x = 0.55f;
    auto put = [&] (int jack, const juce::String& lab) { c.addJack (jack, x, y, lab); x += 0.78f; };
    put (IO::jPitch, "1V/O"); put (IO::jGate, "GATE"); put (IO::jVel, "VEL"); put (IO::jClk, "CLK");
    x += 0.35f;
    put (IO::jAudioL, "IN L"); put (IO::jAudioR, "IN R");
    x += 0.35f;
    put (IO::jMainL, "OUT L"); put (IO::jMainR, "OUT R");
    x += 0.25f;
    c.addKnob (IO::cVolume, x, y, true, false, "VOLUME");
    x += 0.75f;
    c.addLed (0, x, y);
    c.addLabel ("SERGE PAPERFACE 50  -  SOFTWARE EMULATION  -  RENKY DENK AUDIO", wIn - 3.4f, y - 0.08f, 6.2f, 0.14f);
}

// ---- jack tooltips: what the jack is, then the cable gestures for its kind ----
inline juce::String jackTip (const pf50::Module& m, int j)
{
    const auto& jk = m.jacks[(size_t) j];
   #if JUCE_MAC
    const juce::String cmd = juce::CharPointer_UTF8 ("\xe2\x8c\x98-drag");  // Cmd-drag
   #else
    const juce::String cmd = "Ctrl-drag";
   #endif
    const juce::String where = m.id == "io" ? juce::String ("I/O strip") : juce::String (m.title).toLowerCase();
    const juce::String kind = jk.type == pf50::JackType::Out ? "output"
                            : jk.type == pf50::JackType::In  ? "input (stacked cables sum)"
                                                             : "bidirectional jack";
    const juce::String head = juce::String (jk.name) + ": " + kind + " of the " + where + ".";
    if (jk.type == pf50::JackType::Out)
        return head + "\nDrag to patch a new cable (outputs fan out); " + cmd
                    + " moves its newest cable's output end; right-click for more.";
    return head + "\nDrag to pick up its newest cable (drop on empty panel to delete); " + cmd
                + " stacks another; right-click for more.";
}

// --------------------------------------------------------------------------
class PanelView : public juce::Component, public CableHost, private juce::Timer
{
public:
    explicit PanelView (PF50Processor& p) : proc (p)
    {
        hostPtr = this;

        auto widthOf = [] (pf50::Module* m) -> float
        {
            auto id = m->id;
            if (id == "vco") return 2; if (id == "vcoP") return 3;
            if (id == "ssgH" || id == "ssgP") return 3;
            if (id == "cvproH" || id == "cvproP") return 3;
            if (id == "tws") return 3; if (id == "vcfH" || id == "vcfP") return 2;
            if (id == "pos") return 3; if (id == "neg") return 2;
            if (id == "env") return 2; if (id == "gates") return 3;
            if (id == "gseq") return 2; if (id == "seq4a" || id == "seq4b") return 5;
            if (id == "clock") return 1; if (id == "router") return 2;
            if (id == "pt") return 1;
            return 2;
        };

        const std::vector<std::vector<pf50::Module*>> rows = {
            { proc.sys.vco, proc.sys.vcoP, proc.sys.ssgH, proc.sys.cvproH, proc.sys.tws, proc.sys.vcfH },
            { proc.sys.pos, proc.sys.neg, proc.sys.ssgP, proc.sys.env, proc.sys.cvproP, proc.sys.gates, proc.sys.vcfP },
            { proc.sys.gseq, proc.sys.seq4a, proc.sys.clock, proc.sys.router, proc.sys.seq4b, proc.sys.pt }
        };
        rowNames = { "SERGE HELIOS", "SERGE PARIS-FLASH", "SERGE TEMPO DI ROMA" };

        // HELIOS and TEMPO DI ROMA hold 16 in of modules, PARIS-FLASH 18: spread the
        // narrower two so all three panels are exactly the same size
        auto modulesIn = [&] (const std::vector<pf50::Module*>& row) { float w = 0; for (auto* m : row) w += widthOf (m); return w; };
        float widest = 0;
        for (auto& row : rows) widest = std::max (widest, modulesIn (row));
        const float maxRowIn = widest + 2 * RAIL_IN;
        logicalW = (int) std::ceil (maxRowIn * PX) + 20;
        int y = 14; // the header is pinned by the editor, outside the scrolling panel
        for (auto& row : rows)
        {
            const float spread = widest / modulesIn (row);
            const int x0 = (logicalW - (int) (maxRowIn * PX)) / 2;
            rowRects.push_back ({ x0, y, (int) (maxRowIn * PX), (int) (MOD_H * PX) });
            const float left = (float) x0 + RAIL_IN * PX;
            float at = 0; // inches of modules placed so far
            for (auto* m : row)
            {
                auto* mc = new ModuleComp (*m, widthOf (m), hostPtr, proc, spread);
                buildModule (*mc);
                mods.add (mc);
                addAndMakeVisible (mc);
                // edges from the running total, so rounding never leaves a gap
                const int xa = (int) std::lround (left + at * PX);
                at += mc->wIn;
                mc->setBounds (xa, y, (int) std::lround (left + at * PX) - xa, mc->getHeight());
            }
            y += (int) (MOD_H * PX) + ROW_GAP;
        }
        // I/O strip
        {
            float wIn = maxRowIn;
            auto* mc = new ModuleComp (*proc.sys.io, wIn, hostPtr, proc);
            buildIOStrip (*mc, *proc.sys.io, wIn);
            mc->setSize ((int) (wIn * PX), (int) (IO_H_IN * PX));
            mods.add (mc);
            addAndMakeVisible (mc);
            mc->setTopLeftPosition ((logicalW - mc->getWidth()) / 2, y);
            ioRect = mc->getBounds();
            y += mc->getHeight() + 8;
        }
        logicalH = y;
        setSize (logicalW, logicalH);

        for (auto* mc : mods)
            for (auto* j : mc->jacks)
            {
                allJacks.push_back (j);
                j->setTooltip (jackTip (j->mod, j->jack));
            }

        startTimerHz (30);
        setOpaque (true);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::headerBg);
        // boat backgrounds + wood rails + row nameplates
        for (size_t i = 0; i < rowRects.size(); ++i)
        {
            auto rr = rowRects[i].toFloat();
            g.setColour (juce::Colour (0xff0e0d0f));
            g.fillRect (rr.expanded (3.0f));
            juce::ignoreUnused (i);
            g.setGradientFill (juce::ColourGradient (col::wood, rr.getX(), rr.getY(), col::woodDark, rr.getX(), rr.getBottom(), false));
            g.fillRect (juce::Rectangle<float> (rr.getX(), rr.getY(), RAIL_IN * PX, rr.getHeight()));
            g.fillRect (juce::Rectangle<float> (rr.getRight() - RAIL_IN * PX, rr.getY(), RAIL_IN * PX, rr.getHeight()));
            g.setColour (juce::Colours::black.withAlpha (0.35f));
            for (float wx : { rr.getX() + 3.0f, rr.getRight() - RAIL_IN * PX + 3.0f })
                for (int k = 0; k < 3; ++k)
                    g.drawVerticalLine ((int) (wx + (float) k * 3.7f), rr.getY() + 4.0f, rr.getBottom() - 4.0f);
            // boat nameplate on the lower rail edge
            g.setColour (juce::Colour (0xff0e0d0f));
            g.fillRect (juce::Rectangle<float> (rr.getX() - 3, rr.getBottom() - 1, rr.getWidth() + 6, 15.0f));
            g.setColour (col::ioInk.withAlpha (0.8f));
            g.setFont (panelFont (10.0f, true));
            g.drawText (rowNames[(int) i], (int) rr.getX() + 8, (int) rr.getBottom() - 1, 300, 14, juce::Justification::centredLeft);
        }
    }

    void paintOverChildren (juce::Graphics& g) override
    {
        // ---- banana cables ----
        for (auto& c : proc.cableSnapshot())
        {
            auto* a = findJack (c.modA, c.jackA);
            auto* b = findJack (c.modB, c.jackB);
            if (a && b) drawCable (g, centreOf (a), centreOf (b), cableColour (c));
        }
        if (dragSrc != nullptr)
            drawCable (g, centreOf (dragSrc), dragPos, dragColour());
    }

    // ---- CableHost: VCV Rack-style cable gestures (ported from Serge Animal TKB v2.0.2) ----
    //  drag from an OUTPUT              -> new cable (outputs fan out)
    //  drag from an occupied INPUT      -> pick up its most recent cable: drop on another
    //                                      jack to re-patch, on empty panel to delete,
    //                                      back on itself (or an invalid jack) = restored
    //  Cmd/Ctrl-drag an occupied OUTPUT -> pick up its most recent cable's output end
    //  Cmd/Ctrl-drag an occupied INPUT  -> new stacked cable from that input
    //  right-click                      -> menu: remove most recent / a chosen one / all
    //  The ROUTER's bidirectional jacks behave as inputs for these gestures.
    void jackDragStart (JackW* j, const juce::ModifierKeys& keys) override
    {
        grabbed.reset(); grabbedFrom = nullptr; grabbedIndex = -1;
        lastDragScreen.reset();
        const bool cmd = keys.isCommandDown(); // Cmd on macOS, Ctrl on Windows (as in VCV Rack)
        if (actsAsInput (j) != cmd)            // occupied input (plain) or occupied output (Cmd): pick up
        {
            const auto cables = proc.cableSnapshot();
            for (int i = (int) cables.size() - 1; i >= 0; --i)
            {
                const auto& c = cables[(size_t) i];
                if (! touches (c, j)) continue;
                const bool aIsThis = endIsA (c, j);
                JackW* anchor = aIsThis ? findJack (c.modB, c.jackB) : findJack (c.modA, c.jackA); // stays plugged in
                if (anchor != nullptr)
                {
                    grabbed = c; grabbedIndex = i; grabbedFrom = j;
                    proc.removeCable (c);          // detached while held, as in VCV Rack
                    dragSrc = anchor; dragPos = centreOf (j);
                    repaint();
                    return;
                }
                break;
            }
        }
        dragSrc = j; dragPos = centreOf (j); // new cable
        repaint();
    }
    void jackDragMove (juce::Point<float> screen) override
    {
        lastDragScreen = screen;
        dragPos = getLocalPoint (nullptr, screen);
        auto* over = jackAt (dragPos);
        for (auto* j : allJacks)
            j->dropTarget = (j == over && dragSrc != nullptr && (j == grabbedFrom || canPatch (dragSrc, j)));
        repaint();
    }
    void jackDragEnd (juce::Point<float> screen) override
    {
        auto pos = getLocalPoint (nullptr, screen);
        auto* dst = jackAt (pos);
        if (grabbed)
        {
            bool placed = false;
            if (dst != nullptr && dst != grabbedFrom && canPatch (dragSrc, dst))
                placed = proc.addCable (modIndex (dragSrc), dragSrc->jack, modIndex (dst), dst->jack); // re-patch
            if (! placed && dst != nullptr) // back on its own jack, or an invalid / duplicate target
                proc.restoreCable (*grabbed, grabbedIndex);
            // dropped on empty panel: the cable stays deleted
        }
        else if (dragSrc && dst && canPatch (dragSrc, dst))
            proc.addCable (modIndex (dragSrc), dragSrc->jack, modIndex (dst), dst->jack);
        for (auto* j : allJacks) j->dropTarget = false;
        dragSrc = nullptr; grabbed.reset(); grabbedFrom = nullptr; grabbedIndex = -1;
        lastDragScreen.reset();
        repaint();
    }
    void jackRightClick (JackW* j) override
    {
        const auto mine = cablesAtNewestFirst (j);
        if (mine.empty()) return;
        juce::PopupMenu menu;
        menu.addItem (998, "Remove most recent cable");
        menu.addSeparator();
        int id = 1;
        for (auto& c : mine)
        {
            const bool aIsThis = endIsA (c, j);
            auto& other = aIsThis ? *proc.sys.engine.mods[(size_t) c.modB] : *proc.sys.engine.mods[(size_t) c.modA];
            int oj = aIsThis ? c.jackB : c.jackA;
            menu.addItem (id++, juce::String (juce::CharPointer_UTF8 ("Remove \xe2\x86\x92 ")) + juce::String (other.id)
                                    + " " + other.jacks[(size_t) oj].name);
        }
        menu.addSeparator();
        menu.addItem (999, "Remove all cables here");
        const int mIdx = modIndex (j);
        const int jackIdx = j->jack;
        menu.showMenuAsync (juce::PopupMenu::Options(), [this, mine, mIdx, jackIdx] (int result)
        {
            if (result == 999) proc.removeCablesAt (mIdx, jackIdx);
            else if (result == 998) proc.removeCable (mine.front());
            else if (result > 0 && result <= (int) mine.size()) proc.removeCable (mine[(size_t) result - 1]);
            repaint();
        });
    }

    // cables on this jack, most recently created first (the engine keeps creation order)
    std::vector<pf50::Cable> cablesAtNewestFirst (const JackW* j)
    {
        std::vector<pf50::Cable> mine;
        const auto cables = proc.cableSnapshot();
        for (auto it = cables.rbegin(); it != cables.rend(); ++it)
            if (touches (*it, j)) mine.push_back (*it);
        return mine;
    }
    // jack under a point in this view's coordinates (with a small grab margin)
    JackW* jackAt (juce::Point<float> p)
    {
        for (auto* j : allJacks)
        {
            auto b = getLocalArea (j, j->getLocalBounds().toFloat()).expanded (5.0f);
            if (b.contains (p)) return j;
        }
        return nullptr;
    }
    JackW* jackFor (const pf50::Module* m, int jackIdx) const
    {
        for (auto* j : allJacks)
            if (&j->mod == m && j->jack == jackIdx) return j;
        return nullptr;
    }
    // colour of the cable being dragged: a picked-up cable keeps its own colour,
    // a brand-new one is white until it is dropped
    juce::Colour dragColour() const
    {
        return grabbed ? cableColour (*grabbed) : juce::Colours::white.withAlpha (0.75f);
    }
    // Derived from the two endpoints (order-independent), so a cable keeps its
    // colour when other cables are added or removed, and after save / reload,
    // without any extra saved state.
    static juce::Colour cableColour (const pf50::Cable& c)
    {
        static const juce::Colour cols[] = {
            juce::Colour (0xffc0392b), juce::Colour (0xff23211e), juce::Colour (0xff2e5fb7),
            juce::Colour (0xff2f7d4f), juce::Colour (0xffd9a62e), juce::Colour (0xff77726a) };
        const auto ea = (uint32_t) (c.modA * 64 + c.jackA), eb = (uint32_t) (c.modB * 64 + c.jackB);
        uint32_t h = std::min (ea, eb) * 0x9e3779b1u ^ (std::max (ea, eb) + 0x7f4a7c15u) * 0x85ebca77u;
        h ^= h >> 15; h *= 0x2c1b3c6du; h ^= h >> 12;
        return cols[h % (uint32_t) std::size (cols)];
    }

    const std::vector<juce::Rectangle<int>>& panelRects() const { return rowRects; }
    const juce::OwnedArray<ModuleComp>& modules() const { return mods; }
    int logicalW = 980, logicalH = 1200;

private:
    void timerCallback() override
    {
        // a cable held near the edge of a scrolled panel scrolls it, so any two jacks
        // can be joined at any zoom
        if (dragSrc != nullptr && lastDragScreen)
            if (auto* vp = findParentComponentOfClass<juce::Viewport>())
            {
                const auto p = vp->getLocalPoint (nullptr, *lastDragScreen).roundToInt();
                if (vp->autoScroll (p.x, p.y, 48, 18)) jackDragMove (*lastDragScreen);
            }
        for (auto* mc : mods)
            for (auto* l : mc->leds) l->refresh();
        int cv = proc.cableVersion();
        if (cv != lastCableVer) { lastCableVer = cv; repaint(); }
        // seq4 buttons show engine state via LEDs already
    }

    JackW* findJack (int modIdx, int jackIdx)
    {
        auto* m = proc.sys.engine.mods[(size_t) modIdx].get();
        for (auto* j : allJacks)
            if (&j->mod == m && j->jack == jackIdx) return j;
        return nullptr;
    }
    juce::Point<float> centreOf (JackW* j)
    {
        return getLocalPoint (j, j->getLocalBounds().getCentre().toFloat());
    }
    int modIndex (const JackW* j) const { return proc.sys.engine.indexOf (&j->mod); }
    bool endIsA (const pf50::Cable& c, const JackW* j) const { return c.modA == modIndex (j) && c.jackA == j->jack; }
    bool touches (const pf50::Cable& c, const JackW* j) const
    {
        const int m = modIndex (j);
        return (c.modA == m && c.jackA == j->jack) || (c.modB == m && c.jackB == j->jack);
    }
    static pf50::JackType typeOf (const JackW* j) { return j->mod.jacks[(size_t) j->jack].type; }
    // inputs and the ROUTER's bidirectional jacks pick up on a plain drag
    static bool actsAsInput (const JackW* j) { return typeOf (j) != pf50::JackType::Out; }
    // In-In and Out-Out cables carry no signal in this engine, so the panel
    // refuses them; bidirectional jacks patch to anything
    static bool canPatch (const JackW* a, const JackW* b)
    {
        if (a == nullptr || b == nullptr || a == b) return false;
        const auto ta = typeOf (a), tb = typeOf (b);
        return ta == pf50::JackType::Bi || tb == pf50::JackType::Bi || ta != tb;
    }
    static void drawCable (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour col)
    {
        float dist = a.getDistanceFrom (b);
        float sag = juce::jmin (150.0f, 22.0f + dist * 0.16f);
        juce::Point<float> m ((a.x + b.x) * 0.5f, juce::jmax (a.y, b.y) + sag);
        juce::Path p;
        p.startNewSubPath (a);
        p.quadraticTo (m, b);
        g.setColour (juce::Colours::black.withAlpha (0.25f));
        g.strokePath (p, juce::PathStrokeType (7.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (col.withAlpha (0.88f));
        g.strokePath (p, juce::PathStrokeType (4.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (juce::Colours::white.withAlpha (0.18f));
        g.strokePath (p, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        for (auto pt : { a, b })
        {
            g.setColour (col.darker (0.4f));
            g.fillEllipse (juce::Rectangle<float> (13, 13).withCentre (pt));
            g.setColour (col);
            g.fillEllipse (juce::Rectangle<float> (8, 8).withCentre (pt));
        }
    }

    PF50Processor& proc;
    CableHost* hostPtr = nullptr;
    juce::OwnedArray<ModuleComp> mods;
    std::vector<JackW*> allJacks;
    std::vector<juce::Rectangle<int>> rowRects;
    juce::Rectangle<int> ioRect;
    juce::StringArray rowNames;
    JackW* dragSrc = nullptr;              // for a picked-up cable: the end that stays plugged in
    std::optional<pf50::Cable> grabbed;    // cable picked up by the current drag
    int grabbedIndex = -1;                 // its place in the creation order
    JackW* grabbedFrom = nullptr;          // the jack its moving end came from
    juce::Point<float> dragPos;
    std::optional<juce::Point<float>> lastDragScreen; // pointer during a cable drag
    int lastCableVer = -1;
};

// --------------------------------------------------------------------------
// Window rules (Mark's choice for Serge Animal TKB v2, 2026-11-03b, shared here):
//   - corner drag sets the ZOOM and the panel always keeps its proportions. Below
//     the cap the window is exactly the panel at that zoom (no blank space);
//   - the window never exceeds the cap (~95 % x 92 % of the screen it's on). Zooming
//     or widening past it keeps the window at the cap and the panel scrolls
//     (scrollbars / wheel / trackpad);
//   - the ZOOM menu, - / + buttons, Cmd+wheel and pinch follow the same rule.
class PanelConstrainer : public juce::ComponentBoundsConstrainer
{
public:
    int logicalW = 1, logicalH = 1, headerH = 0, barW = 0;
    float minZ = 0.5f, maxZ = 3.0f;
    std::function<juce::Point<int>()> cap;      // max window size (screen-derived)
    std::function<void (float)> onDragZoom;    // zoom requested by a drag

    // window for a zoom: the panel at that zoom, clamped to the cap; when the height
    // is clamped the scrollbar gets its own width so it never covers the panel
    juce::Point<int> windowFor (float z) const
    {
        const auto c = cap ? cap() : juce::Point<int> (1 << 20, 1 << 20);
        int w = (int) std::lround ((float) logicalW * z);
        const int h = (int) std::lround ((float) logicalH * z) + headerH;
        if (h > c.y) w += barW;
        return { juce::jmin (w, c.x), juce::jmin (h, c.y) };
    }
    // inverse: the zoom at which the panel (plus scrollbar if needed) is w wide
    float zoomForWidth (int w) const
    {
        const float z = (float) w / (float) logicalW;
        const auto c = cap ? cap() : juce::Point<int> (1 << 20, 1 << 20);
        return (int) std::lround ((float) logicalH * z) + headerH > c.y ? (float) (w - barW) / (float) logicalW : z;
    }
    void checkBounds (juce::Rectangle<int>& bounds, const juce::Rectangle<int>& previous,
                      const juce::Rectangle<int>& /*limits*/, bool isStretchingTop, bool isStretchingLeft,
                      bool isStretchingBottom, bool isStretchingRight) override
    {
        const bool vertOnly = (isStretchingTop || isStretchingBottom) && ! (isStretchingLeft || isStretchingRight);
        float z = vertOnly ? (float) (bounds.getHeight() - headerH) / (float) logicalH : zoomForWidth (bounds.getWidth());
        z = juce::jlimit (minZ, maxZ, z);
        if (onDragZoom) onDragZoom (z);
        const auto wh = windowFor (z);
        const int x = isStretchingLeft ? previous.getRight() - wh.x : bounds.getX();
        const int y = isStretchingTop  ? previous.getBottom() - wh.y : bounds.getY();
        bounds = { x, y, wh.x, wh.y };
    }
};

// header preset menu: re-reads the user folder each time it opens and reports every
// pick (choosing the current preset again reverts to it, which a ComboBox would ignore)
class PresetBox : public juce::ComboBox
{
public:
    std::function<void()> onBeforePopup;
    std::function<void (int)> onChoose;
    void showPopup() override
    {
        if (onBeforePopup) onBeforePopup();
        juce::PopupMenu menu (*getRootMenu());
        juce::Component::SafePointer<PresetBox> safe (this);
        menu.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMinimumWidth (getWidth()),
                            [safe] (int r)
                            {
                                if (safe == nullptr) return;
                                safe->hidePopup(); // lets the box open again
                                if (r != 0 && safe->onChoose) safe->onChoose (r);
                            });
    }
};

// header boxes show a live value, not a prompt, so draw it at full strength
class HeaderLnF : public juce::LookAndFeel_V4
{
public:
    void drawComboBoxTextWhenNothingSelected (juce::Graphics& g, juce::ComboBox& b, juce::Label& l) override
    {
        g.setColour (b.findColour (juce::ComboBox::textColourId));
        g.setFont (l.getLookAndFeel().getLabelFont (l));
        g.drawFittedText (b.getTextWhenNothingSelected(), l.getBorderSize().subtractedFrom (l.getLocalBounds()),
                          l.getJustificationType(), 1, 0.8f);
    }
};

class PF50Editor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr float kMinZoom = 0.5f, kMaxZoom = 3.0f;
    static constexpr int kBarW = 12;
    static const std::vector<int>& zoomSteps()
    {
        static const std::vector<int> v { 50, 60, 75, 90, 100, 110, 125, 150, 175, 200, 250, 300 };
        return v;
    }

    explicit PF50Editor (PF50Processor& p) : AudioProcessorEditor (p), proc (p), view (p)
    {
        holder.addAndMakeVisible (view);
        viewport.setViewedComponent (&holder, false);
        viewport.setScrollBarsShown (true, true);
        viewport.setScrollBarThickness (kBarW);
        for (auto* sb : { &viewport.getVerticalScrollBar(), &viewport.getHorizontalScrollBar() })
            sb->setColour (juce::ScrollBar::thumbColourId, col::ioInk.withAlpha (0.55f));
        addAndMakeVisible (viewport);

        auto styleBox = [] (juce::ComboBox& b)
        {
            b.setColour (juce::ComboBox::backgroundColourId, col::headerBg.brighter (0.1f));
            b.setColour (juce::ComboBox::textColourId,       col::ioInk);
            b.setColour (juce::ComboBox::outlineColourId,    col::ioInk.withAlpha (0.5f));
            b.setColour (juce::ComboBox::arrowColourId,      col::ioInk);
        };
        auto styleBtn = [this] (juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> fn)
        {
            b.setButtonText (text);
            b.setTooltip (tip);
            b.setColour (juce::TextButton::buttonColourId,  col::headerBg.brighter (0.1f));
            b.setColour (juce::TextButton::textColourOffId, col::ioInk);
            b.onClick = std::move (fn);
            addAndMakeVisible (b);
        };

        presetBox.setLookAndFeel (&headerLnf);
        zoomBox.setLookAndFeel (&headerLnf);
        styleBox (presetBox);
        presetBox.setTooltip ("Patches and presets. Pick a factory patch or one of your own; picking the current one again "
                              "undoes your changes. A star means the panel has changed since it was loaded or saved.");
        presetBox.onBeforePopup = [this] { rebuildPresetMenu(); };
        presetBox.onChoose = [this] (int id) { presetMenuChosen (id); };
        addAndMakeVisible (presetBox);
        styleBtn (prevBtn, "<", "Previous preset", [this] { stepPreset (-1); });
        styleBtn (nextBtn, ">", "Next preset",     [this] { stepPreset (1); });
        styleBtn (saveBtn, "SAVE", "Save the whole panel (every knob, switch and cable) as a preset.", [this] { promptSavePreset(); });

        styleBox (zoomBox);
        rebuildZoomMenu();
        zoomBox.setTooltip ("Zoom. You can also drag the window corner, pinch, or hold Cmd (Ctrl on Windows) and scroll. "
                            "Once the window reaches the size of your screen, the panel scrolls.");
        zoomBox.onChange = [this]
        {
            const int id = zoomBox.getSelectedId();
            if (id == kFitPanelId)      zoomTo (zoomToFitPanel());
            else if (id == kFitWidthId) zoomTo (zoomToFitWidth());
            else if (id > 0)            zoomTo ((float) id / 100.0f);
        };
        addAndMakeVisible (zoomBox);
        styleBtn (zoomOutBtn, "-", "Zoom out", [this] { stepZoom (-1); });
        styleBtn (zoomInBtn,  "+", "Zoom in",  [this] { stepZoom (1); });
        styleBtn (clearBtn, "CLEAR", "Remove every cable (knobs and switches stay as they are).", [this] { proc.clearAllCables(); });

        tooltips.setColour (juce::TooltipWindow::backgroundColourId, col::cream);
        tooltips.setColour (juce::TooltipWindow::textColourId,       col::ink);
        tooltips.setColour (juce::TooltipWindow::outlineColourId,    col::frame);

        constrainer.logicalW = view.logicalW;
        constrainer.logicalH = view.logicalH;
        constrainer.headerH  = HEADER_H;
        constrainer.barW     = kBarW;
        constrainer.minZ = kMinZoom; constrainer.maxZ = kMaxZoom;
        constrainer.cap = [this] { return windowCap(); };
        constrainer.onDragZoom = [this] (float z) { applyZoom (z); };
        const float saved = proc.getEditorZoom(); // read before any resize can store a new one
        setConstrainer (&constrainer);
        setResizable (true, true);

        rebuildPresetMenu();
        // first open: the whole panel as large as the screen allows, but never below 100 %
        zoomTo (saved > 0.0f ? saved : juce::jlimit (1.0f, 1.25f, zoomToFitPanel()));
        startTimerHz (5); // follows edits, host-side changes and session loads
    }

    ~PF50Editor() override
    {
        presetBox.setLookAndFeel (nullptr);
        zoomBox.setLookAndFeel (nullptr);
    }

    // largest window allowed: ~95 % x 92 % of the screen the editor is on
    juce::Point<int> windowCap() const
    {
        if (testCap) return *testCap;
        auto& displays = juce::Desktop::getInstance().getDisplays();
        const juce::Displays::Display* d = isShowing() ? displays.getDisplayForRect (getScreenBounds())
                                                       : displays.getPrimaryDisplay();
        if (d == nullptr) return { 1 << 20, 1 << 20 };
        return { (int) ((float) d->userArea.getWidth() * 0.95f), (int) ((float) d->userArea.getHeight() * 0.92f) };
    }
    float zoomToFitPanel() const
    {
        const auto c = windowCap();
        return juce::jlimit (kMinZoom, kMaxZoom, juce::jmin ((float) c.x / (float) view.logicalW,
                                                             (float) (c.y - HEADER_H) / (float) view.logicalH));
    }
    float zoomToFitWidth() const { return juce::jlimit (kMinZoom, kMaxZoom, constrainer.zoomForWidth (windowCap().x)); }

    // set the zoom, fit the window to it (capped) and keep `anchor` (a point in the
    // viewport; its centre by default) over the same spot of the panel
    void zoomTo (float z, std::optional<juce::Point<float>> anchor = {})
    {
        z = juce::jlimit (kMinZoom, kMaxZoom, z);
        const auto a = anchor.value_or (viewport.getLocalBounds().toFloat().getCentre());
        const auto logical = (a + viewport.getViewPosition().toFloat()) / zoom;
        applyZoom (z);
        const auto wh = constrainer.windowFor (zoom);
        setSize (wh.x, wh.y);
        const auto a2 = anchor.value_or (viewport.getLocalBounds().toFloat().getCentre());
        viewport.setViewPosition ((logical * zoom - a2).roundToInt());
    }
    void stepZoom (int dir)
    {
        const float pct = zoom * 100.0f;
        const auto& st = zoomSteps();
        if (dir > 0) { for (int s : st) if ((float) s > pct + 0.6f) { zoomTo ((float) s / 100.0f); return; } }
        else         { for (auto it = st.rbegin(); it != st.rend(); ++it) if ((float) *it < pct - 0.6f) { zoomTo ((float) *it / 100.0f); return; } }
    }
    float getZoom() const noexcept { return zoom; }

    // these reach the editor from anywhere on the panel (the viewport passes them up)
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w) override
    {
        if (! e.mods.isCommandDown() || w.isInertial) return;
        zoomTo (zoom * std::exp (w.deltaY * 0.6f), e.getEventRelativeTo (&viewport).position);
    }
    void mouseMagnify (const juce::MouseEvent& e, float factor) override
    {
        zoomTo (zoom * factor, e.getEventRelativeTo (&viewport).position);
    }

    void resized() override
    {
        auto r = getLocalBounds();
        auto h = r.removeFromTop (HEADER_H).reduced (0, 5);
        h.removeFromRight (8);
        clearBtn.setBounds (h.removeFromRight (58));
        h.removeFromRight (10);
        zoomInBtn.setBounds (h.removeFromRight (26));  h.removeFromRight (3);
        zoomBox.setBounds (h.removeFromRight (84));    h.removeFromRight (3);
        zoomOutBtn.setBounds (h.removeFromRight (26)); h.removeFromRight (14);
        saveBtn.setBounds (h.removeFromRight (52));    h.removeFromRight (3);
        nextBtn.setBounds (h.removeFromRight (26));    h.removeFromRight (3);
        const int pw = juce::jlimit (90, 240, h.getWidth() - 34);
        presetBox.setBounds (h.removeFromRight (pw));  h.removeFromRight (3);
        prevBtn.setBounds (h.removeFromRight (26));
        titleW = juce::jmax (0, h.getWidth() - 22);
        viewport.setBounds (r);
        // a resize that didn't come through a corner drag or a zoom step (some hosts
        // resize the window themselves): the width sets the zoom, as in a corner drag
        const auto want = constrainer.windowFor (zoom);
        if (getWidth() != want.x && getWidth() < windowCap().x)
        {
            const float z = juce::jlimit (kMinZoom, kMaxZoom, (float) (getWidth() - (getHeight() - HEADER_H
                                < (int) ((float) view.logicalH * (float) getWidth() / (float) view.logicalW) ? kBarW : 0)) / (float) view.logicalW);
            if (std::abs (z - zoom) > 0.002f) applyZoom (z);
        }
    }
    void paint (juce::Graphics& g) override
    {
        g.fillAll (col::headerBg);
        g.setColour (col::ioInk);
        g.setFont (panelFont (15.0f, true));
        const char* title = titleW > 390 ? "SERGE  PAPERFACE  50TH  ANNIVERSARY  EDITION" : titleW > 120 ? "PAPERFACE  50" : "";
        g.drawText (title, 14, 0, titleW, HEADER_H, juce::Justification::centredLeft);
    }

    // ---- presets ------------------------------------------------------------
    static constexpr int kSaveId = 1001, kLoadId = 1002, kFolderId = 1003, kDeleteId = 1004, kNoUserId = 1005,
                         kUserBase = 2001, kFitPanelId = 901, kFitWidthId = 902;
    static juce::String ellipsis (const juce::String& s) { return s + juce::String::charToString ((juce::juce_wchar) 0x2026); }

    void rebuildPresetMenu()
    {
        userFiles = proc.userPresetFiles();
        const auto label = proc.getPresetLabel();
        const auto names = PF50Processor::factoryPatchNames();
        presetBox.clear (juce::dontSendNotification);
        presetBox.addSectionHeading ("Factory patches");
        for (int i = 0; i < names.size(); ++i) presetBox.addItem (names[i], i + 1);
        presetBox.addSectionHeading ("Your presets");
        if (userFiles.isEmpty())
        {
            presetBox.addItem ("(none saved yet)", kNoUserId);
            presetBox.setItemEnabled (kNoUserId, false);
        }
        for (int i = 0; i < userFiles.size(); ++i)
            presetBox.addItem (userFiles[i].getFileNameWithoutExtension(), kUserBase + i);
        presetBox.addSeparator();
        presetBox.addItem (ellipsis ("Save Preset"), kSaveId);
        presetBox.addItem (ellipsis ("Load Preset"), kLoadId);
        presetBox.addItem ("Show Presets Folder", kFolderId);
        if (label.user.isNotEmpty() && proc.userPresetFileFor (label.user).existsAsFile())
            presetBox.addItem (ellipsis ("Delete \"" + label.user + "\""), kDeleteId);
        const int id = currentId();
        for (juce::PopupMenu::MenuItemIterator it (*presetBox.getRootMenu(), true); it.next();)
            it.getItem().isTicked = it.getItem().itemID != 0 && it.getItem().itemID == id;
        refreshPresetName();
    }
    // the menu id of the preset now loaded (0 = none, or a file from another folder)
    int currentId() const
    {
        const auto label = proc.getPresetLabel();
        if (label.user.isNotEmpty())
        {
            const int i = userFiles.indexOf (proc.userPresetFileFor (label.user));
            return i >= 0 ? kUserBase + i : 0;
        }
        return label.factory >= 0 ? label.factory + 1 : 0;
    }
    juce::String presetText() const
    {
        const auto label = proc.getPresetLabel();
        const auto names = PF50Processor::factoryPatchNames();
        const auto name = label.user.isNotEmpty() ? label.user
                        : juce::isPositiveAndBelow (label.factory, names.size()) ? names[label.factory]
                        : juce::String ("Unsaved patch");
        return proc.isPresetModified() ? name + " *" : name;
    }
    void refreshPresetName()
    {
        // the box itself never holds a selection: it shows the name, plus a star if changed
        const auto t = presetText();
        if (presetBox.getTextWhenNothingSelected() != t) { presetBox.setTextWhenNothingSelected (t); presetBox.repaint(); }
    }
    void presetMenuChosen (int id)
    {
        if (id >= 1 && id <= PF50Processor::factoryPatchNames().size()) proc.loadFactoryPatch (id - 1);
        else if (id >= kUserBase && id - kUserBase < userFiles.size()) loadUserFile (userFiles[id - kUserBase]);
        else if (id == kSaveId)   promptSavePreset();
        else if (id == kLoadId)   promptLoadPreset();
        else if (id == kFolderId) { auto f = proc.getUserPresetFolder(); f.createDirectory(); f.startAsProcess(); }
        else if (id == kDeleteId) promptDeleteCurrent();
        refreshPresetName();
    }
    // < and > walk the factory patches (without Init), then your presets
    void stepPreset (int dir)
    {
        userFiles = proc.userPresetFiles();
        std::vector<int> ids;
        for (int i = 1; i < PF50Processor::factoryPatchNames().size(); ++i) ids.push_back (i + 1);
        for (int i = 0; i < userFiles.size(); ++i) ids.push_back (kUserBase + i);
        const int n = (int) ids.size();
        const auto it = std::find (ids.begin(), ids.end(), currentId());
        const int at = it == ids.end() ? (dir > 0 ? -1 : n) : (int) (it - ids.begin());
        presetMenuChosen (ids[(size_t) ((at + dir + n) % n)]);
    }
    bool loadUserFile (const juce::File& f)
    {
        juce::String err;
        const bool ok = proc.loadUserPreset (f, err);
        if (! ok)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not load preset",
                                                    f.getFileName() + ":\n" + err + "\n\nNothing was changed.", "OK", this);
        rebuildPresetMenu();
        return ok;
    }
    // name prompt -> (overwrite confirm) -> write; the steps are public for the UX suite
    void promptSavePreset()
    {
        const auto current = proc.getPresetLabel().user;
        dialog = std::make_unique<juce::AlertWindow> ("Save Preset",
            "Saves the whole panel: every knob, switch and cable.", juce::MessageBoxIconType::NoIcon, this);
        dialog->addTextEditor ("name", current.isNotEmpty() ? current : juce::String ("My Patch"), "Name:");
        dialog->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PF50Editor> safe (this);
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe] (int r)
        {
            if (safe == nullptr || safe->dialog == nullptr) return;
            const auto name = safe->dialog->getTextEditorContents ("name").trim();
            safe->dialog.reset();
            if (r == 1 && name.isNotEmpty()) safe->saveUserPresetNamed (name);
        }), false);
    }
    bool saveUserPresetNamed (const juce::String& name) // true if saved now
    {
        const auto file = proc.userPresetFileFor (name);
        if (! file.existsAsFile()) return writeUserPreset (file, name);
        dialog = std::make_unique<juce::AlertWindow> ("Replace preset?",
            "You already have a preset named \"" + file.getFileNameWithoutExtension() + "\". Replace it?",
            juce::MessageBoxIconType::QuestionIcon, this);
        dialog->addButton ("Replace", 1, juce::KeyPress (juce::KeyPress::returnKey));
        dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PF50Editor> safe (this);
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe, file, name] (int r)
        {
            if (safe == nullptr) return;
            safe->dialog.reset();
            if (r == 1) safe->writeUserPreset (file, name);
        }), false);
        return false;
    }
    bool writeUserPreset (const juce::File& file, const juce::String& name)
    {
        juce::String err;
        const bool ok = proc.saveUserPreset (file, name, err);
        if (! ok)
            juce::AlertWindow::showMessageBoxAsync (juce::MessageBoxIconType::WarningIcon, "Could not save preset", err, "OK", this);
        rebuildPresetMenu();
        return ok;
    }
    void promptLoadPreset()
    {
        auto folder = proc.getUserPresetFolder();
        chooser = std::make_unique<juce::FileChooser> ("Load Preset", folder.isDirectory() ? folder : juce::File(),
                                                       juce::String ("*") + pf50::patchfile::kExtension);
        juce::Component::SafePointer<PF50Editor> safe (this);
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe] (const juce::FileChooser& fc)
        {
            if (safe == nullptr) return;
            const auto f = fc.getResult();
            if (f.existsAsFile()) safe->loadUserFile (f);
        });
    }
    void promptDeleteCurrent()
    {
        const auto file = proc.userPresetFileFor (proc.getPresetLabel().user);
        if (! file.existsAsFile()) return;
        dialog = std::make_unique<juce::AlertWindow> ("Delete preset?",
            "Move \"" + file.getFileNameWithoutExtension() + "\" to the Trash? The panel stays as it is.",
            juce::MessageBoxIconType::QuestionIcon, this);
        dialog->addButton ("Delete", 1);
        dialog->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        juce::Component::SafePointer<PF50Editor> safe (this);
        dialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe, file] (int r)
        {
            if (safe == nullptr) return;
            safe->dialog.reset();
            if (r == 1 && file.moveToTrash()) safe->proc.clearUserPresetName();
            safe->rebuildPresetMenu();
        }), false);
    }
    juce::AlertWindow* pendingDialog() const { return dialog.get(); }

    HeaderLnF headerLnf;
    PF50Processor& proc;
    PanelView view;
    juce::Viewport viewport;
    juce::ComboBox zoomBox;
    PresetBox presetBox;
    juce::TextButton prevBtn, nextBtn, saveBtn, zoomOutBtn, zoomInBtn, clearBtn;
    PanelConstrainer constrainer;
    std::optional<juce::Point<int>> testCap; // tests: pretend the screen is this big
    juce::TooltipWindow tooltips { this, 700 };

private:
    void timerCallback() override
    {
        refreshPresetName();
        const float z = proc.getEditorZoom(); // a session loaded while the window is open
        if (z > 0.0f && std::abs (z - zoom) > 0.001f) zoomTo (z);
    }
    void applyZoom (float z)
    {
        zoom = z;
        holder.setSize ((int) std::lround ((float) view.logicalW * z), (int) std::lround ((float) view.logicalH * z));
        view.setTransform (juce::AffineTransform::scale (z));
        view.setTopLeftPosition (0, 0);
        proc.setEditorZoom (z);
        const int pct = juce::roundToInt (z * 100.0f);
        zoomBox.setSelectedId (0, juce::dontSendNotification);
        zoomBox.setTextWhenNothingSelected (juce::String (pct) + " %");
    }
    void rebuildZoomMenu()
    {
        zoomBox.addItem ("Fit whole panel", kFitPanelId);
        zoomBox.addItem ("Fit screen width", kFitWidthId);
        zoomBox.addSeparator();
        for (int pct : zoomSteps()) zoomBox.addItem (juce::String (pct) + " %", pct);
    }

    juce::Array<juce::File> userFiles; // aligned with kUserBase + i
    std::unique_ptr<juce::AlertWindow> dialog;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Component holder;            // the panel at zoom size; scrolls inside the viewport
    float zoom = 1.0f;
    int titleW = 400;
};

} // namespace pf50ui

using PF50Editor = pf50ui::PF50Editor;
