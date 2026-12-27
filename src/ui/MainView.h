// Paperface 50 — main panel view (three panel rows + I/O strip), banana-cable
// interaction layer, and the plugin editor.
#pragma once
#include "ModulePanels.h"
#include "../plugin/PluginProcessor.h"
#include <optional>

namespace pf50ui {

constexpr float RAIL_IN = 0.24f;   // wooden side rails, inches
constexpr int   HEADER_H = 30;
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
    b->setBounds (pxr (sq (x, y, r)));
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
    c.addLabel ("SERGE PAPERFACE 50  -  SOFTWARE EMULATION  -  BLACK TIE VENTURES", wIn - 3.4f, y - 0.08f, 6.2f, 0.14f);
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

        float maxRowIn = 0;
        for (auto& row : rows)
        {
            float w = 2 * RAIL_IN;
            for (auto* m : row) w += widthOf (m);
            maxRowIn = std::max (maxRowIn, w);
        }
        logicalW = (int) std::ceil (maxRowIn * PX) + 20;
        int y = HEADER_H + 14;
        for (auto& row : rows)
        {
            float rowWIn = 2 * RAIL_IN;
            for (auto* m : row) rowWIn += widthOf (m);
            int x = (logicalW - (int) (rowWIn * PX)) / 2;
            juce::Rectangle<int> rr (x, y, (int) (rowWIn * PX), (int) (MOD_H * PX));
            rowRects.push_back (rr);
            x += (int) (RAIL_IN * PX);
            for (auto* m : row)
            {
                auto* mc = new ModuleComp (*m, widthOf (m), hostPtr, proc);
                buildModule (*mc);
                mods.add (mc);
                addAndMakeVisible (mc);
                mc->setTopLeftPosition (x, y);
                x += mc->getWidth();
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

        // header widgets
        presets.addItemList (PF50Processor::factoryPatchNames(), 1);
        presets.setTextWhenNothingSelected ("PATCHES");
        presets.onChange = [this]
        {
            int i = presets.getSelectedItemIndex();
            if (i >= 0) proc.loadFactoryPatch (i);
        };
        addAndMakeVisible (presets);
        presets.setBounds (logicalW - 320, 4, 200, HEADER_H - 8);

        clearBtn.setButtonText ("CLEAR");
        clearBtn.onClick = [this] { proc.clearAllCables(); };
        addAndMakeVisible (clearBtn);
        clearBtn.setBounds (logicalW - 112, 4, 92, HEADER_H - 8);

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
        g.setColour (col::ioInk);
        g.setFont (panelFont (15.0f, true));
        g.drawText ("SERGE  PAPERFACE  50TH  ANNIVERSARY  EDITION", 14, 0, 700, HEADER_H, juce::Justification::centredLeft);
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

    int logicalW = 980, logicalH = 1200;

private:
    void timerCallback() override
    {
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
    juce::ComboBox presets;
    juce::TextButton clearBtn;
    JackW* dragSrc = nullptr;              // for a picked-up cable: the end that stays plugged in
    std::optional<pf50::Cable> grabbed;    // cable picked up by the current drag
    int grabbedIndex = -1;                 // its place in the creation order
    JackW* grabbedFrom = nullptr;          // the jack its moving end came from
    juce::Point<float> dragPos;
    int lastCableVer = -1;
};

// --------------------------------------------------------------------------
class PF50Editor : public juce::AudioProcessorEditor
{
public:
    explicit PF50Editor (PF50Processor& p) : AudioProcessorEditor (p), view (p)
    {
        addAndMakeVisible (view);
        tooltips.setColour (juce::TooltipWindow::backgroundColourId, col::cream);
        tooltips.setColour (juce::TooltipWindow::textColourId,       col::ink);
        tooltips.setColour (juce::TooltipWindow::outlineColourId,    col::frame);
        float aspect = (float) view.logicalW / (float) view.logicalH;
        setResizable (true, true);
        setResizeLimits (420, (int) (420 / aspect), 2400, (int) (2400 / aspect));
        getConstrainer()->setFixedAspectRatio (aspect);
        setSize ((int) ((float) view.logicalW * 0.78f), (int) ((float) view.logicalH * 0.78f));
    }
    void resized() override
    {
        float s = juce::jmin ((float) getWidth() / (float) view.logicalW, (float) getHeight() / (float) view.logicalH);
        view.setTransform (juce::AffineTransform::scale (s));
        view.setTopLeftPosition (0, 0);
    }
    void paint (juce::Graphics& g) override { g.fillAll (pf50ui::col::headerBg); }

    PanelView view;
    juce::TooltipWindow tooltips { this, 700 };
};

} // namespace pf50ui

using PF50Editor = pf50ui::PF50Editor;
