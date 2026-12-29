// Paperface 50 — UX suite (pf50_uxtests). JUCE-linked, headless; drives the
// real editor's cable layer the way the mouse does (no window is shown).
//   U01 — VCV Rack-style cable gestures (ported from Serge Animal TKB v2.0.2
//         U06): pick up / re-patch / delete / restore, fan-out, Cmd-drag move
//         output end or stack, most-recent-first; plus the PF50-specific
//         ROUTER bidirectional jacks and dead (In-In / Out-Out) patches.
//   U02 — cable colours: stable when other cables change, end-order
//         independent, kept by a picked-up cable while dragged.
//   U03 — every jack has a tooltip naming it and its gesture hint; the editor
//         owns a TooltipWindow.
//   U04 — right-click helpers: cables listed newest-first.
//   U05 — state: cable order survives a round-trip; the v1.0 state layout
//         still loads; the format is unchanged so v1.1 sessions open in v1.0.
//   U06 — reported latency follows every cable gesture, including a cable that
//         is picked up and dropped back (host delay compensation relies on it).
//   U07 — window: corner drag zooms with locked proportions, the screen cap,
//         scrolling past it, zoom controls, wheel routing, saved zoom.
//   U08 — the three panels are the same size; nothing overlaps or leaves its module.
//   U09 — presets: save / load round-trip (exact), menu, < >, star, overwrite,
//         bad files change nothing, factory patches start from a clean panel.
// Exit code = number of failures.
#include "../src/plugin/PluginProcessor.h"
#include "../src/ui/MainView.h"
#include <cstdio>
#include <set>

static int passed = 0, failed = 0;
static void CHECK (bool ok, const char* name, double a = 0, double b = 0)
{
    if (ok) { ++passed; std::printf ("  PASS  %-66s", name); }
    else    { ++failed; std::printf ("  FAIL  %-66s", name); }
    if (std::abs (a) > 0.0 || std::abs (b) > 0.0) std::printf ("  [%.6g / %.6g]", a, b);
    std::printf ("\n");
}
static void GROUP (const char* g) { std::printf ("\n== %s ==\n", g); }

static void pump (int times = 4, int ms = 20)
{
    for (int i = 0; i < times; ++i)
        juce::MessageManager::getInstance()->runDispatchLoopUntil (ms);
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;
    std::printf ("Paperface 50 — UX suite\n");

    PF50Processor proc;
    proc.prepareToPlay (48000.0, 512);

    std::unique_ptr<juce::AudioProcessorEditor> edBase (proc.createEditor());
    auto* ed = dynamic_cast<pf50ui::PF50Editor*> (edBase.get());
    if (ed == nullptr) { std::printf ("FATAL: editor is not a PF50Editor\n"); return 1; }
    pump();

    using namespace pf50;
    auto& v = ed->view;
    auto& eng = proc.sys.engine;
    auto* s = &proc.sys;
    auto J = [&] (Module* m, int jack) { auto* j = v.jackFor (m, jack); jassert (j != nullptr); return j; };
    auto at = [] (pf50ui::JackW* j) { return j->localPointToGlobal (j->getLocalBounds().getCentre()).toFloat(); };
    const auto empty = v.localPointToGlobal (juce::Point<int> (v.logicalW / 2, 5)).toFloat(); // gap above the top row
    auto cab = [&] (Module* a, int ja, Module* b, int jb) { return Cable { eng.indexOf (a), ja, eng.indexOf (b), jb }; };
    auto has = [&] (Module* a, int ja, Module* b, int jb)
    {
        const auto c = cab (a, ja, b, jb);
        for (auto& x : proc.cableSnapshot()) if (x == c) return true;
        return false;
    };
    auto count = [&] { return proc.cableSnapshot().size(); };
    const size_t N = 8; // cables in the First Voice factory patch
    auto reset = [&] { proc.loadFactoryPatch (1); pump (1); };
    auto drag = [&] (pf50ui::JackW* from, juce::Point<float> to, bool cmd)
    {
        v.jackDragStart (from, cmd ? juce::ModifierKeys (juce::ModifierKeys::commandModifier) : juce::ModifierKeys());
        v.jackDragMove (to);
        v.jackDragEnd (to);
    };

    auto* vcfIn    = J (s->vcfH,  VCF1973::jIn);    // fed by vco SAW (black)
    auto* vcfPIn   = J (s->vcfP,  VCF1973::jIn);
    auto* vcoSawB  = J (s->vco,   VCO::jSawB);
    auto* vcoSineB = J (s->vco,   VCO::jSineB);
    auto* envOut   = J (s->env,   EnvGen::jOut);    // feeds gates LOG + vcfH VC FREQ
    auto* twsIn    = J (s->tws,   TWS::jIn0);
    auto* mainL    = J (s->io,    IOStrip::jMainL);
    auto* mainR    = J (s->io,    IOStrip::jMainR);

    // ---------------------------------------------------------------- U01 --
    GROUP ("U01 VCV Rack-style cable gestures");
    {
        reset();
        CHECK (count() == N, "First Voice loads the expected number of cables", (double) count(), (double) N);
        CHECK (v.jackAt (v.getLocalPoint (nullptr, empty)) == nullptr, "test probe point is empty panel");

        v.jackDragStart (vcfIn, {});
        const size_t during = count();
        v.jackDragEnd (empty);
        CHECK (during == N - 1 && count() == N - 1 && ! has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "drag an occupied input to empty panel removes its cable", (double) count());

        reset(); drag (vcfIn, at (vcfPIn), false);
        CHECK (count() == N && has (s->vco, VCO::jSawB, s->vcfP, VCF1973::jIn)
               && ! has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "drag an occupied input onto another input re-patches it");

        reset();
        auto before = proc.cableSnapshot();
        drag (vcfIn, at (vcfIn), false);
        CHECK (proc.cableSnapshot() == before, "pick up + drop back is a no-op (creation order kept)");

        reset(); before = proc.cableSnapshot();
        drag (vcfIn, at (vcoSawB), false);  // onto the cable's own other end
        CHECK (proc.cableSnapshot() == before, "dropping on the cable's other end restores it in place");

        reset(); before = proc.cableSnapshot();
        drag (vcfIn, at (vcoSineB), false); // input end onto an output: Out-Out carries nothing
        CHECK (proc.cableSnapshot() == before, "an invalid (Out-Out) drop restores the cable in place");

        reset(); drag (envOut, at (twsIn), false);
        CHECK (count() == N + 1 && has (s->env, EnvGen::jOut, s->tws, TWS::jIn0)
               && has (s->env, EnvGen::jOut, s->gates, DualGates::jLog0)
               && has (s->env, EnvGen::jOut, s->vcfH, VCF1973::jVCFreq),
               "drag from an output always adds a new cable (fan-out)");

        reset(); drag (vcoSawB, at (vcoSineB), true);
        CHECK (count() == N && has (s->vco, VCO::jSineB, s->vcfH, VCF1973::jIn)
               && ! has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "Cmd-drag an occupied output moves its cable's output end");

        reset(); drag (envOut, at (vcoSineB), true);
        CHECK (count() == N && has (s->vco, VCO::jSineB, s->vcfH, VCF1973::jVCFreq)
               && has (s->env, EnvGen::jOut, s->gates, DualGates::jLog0)
               && ! has (s->env, EnvGen::jOut, s->vcfH, VCF1973::jVCFreq),
               "Cmd-drag moves the output's MOST RECENT cable only");

        reset(); drag (vcfIn, at (vcoSineB), true);
        CHECK (count() == N + 1 && has (s->vco, VCO::jSineB, s->vcfH, VCF1973::jIn)
               && has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "Cmd-drag an occupied input stacks a new cable on it");

        reset();
        proc.addCable (eng.indexOf (s->vco), VCO::jSineB, eng.indexOf (s->vcfH), VCF1973::jIn); // newest
        drag (vcfIn, empty, false);
        CHECK (! has (s->vco, VCO::jSineB, s->vcfH, VCF1973::jIn) && has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "stacked cables come off most-recent-first");
        drag (vcfIn, empty, false);
        CHECK (! has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn) && count() == N - 1,
               "... and the next drag removes the next one");

        reset(); drag (vcoSawB, empty, false);
        CHECK (count() == N, "plain drag from an output to empty panel changes nothing");
        drag (vcoSawB, empty, true);
        CHECK (count() == N - 1 && ! has (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn),
               "Cmd-drag an output's cable to empty panel deletes it");

        reset(); before = proc.cableSnapshot();
        drag (vcoSawB, at (twsIn), true);   // output end onto an input: In-In carries nothing
        CHECK (proc.cableSnapshot() == before, "an invalid (In-In) drop restores the cable in place");

        // ROUTER bidirectional jacks act as inputs for the gestures
        proc.clearAllCables();
        auto* rB = J (s->router, BiRouter::jB_0);
        auto* rA0 = J (s->router, BiRouter::jA0_0);
        drag (vcoSawB, at (rB), false);
        drag (rA0, at (mainL), false);
        CHECK (count() == 2 && has (s->vco, VCO::jSawB, s->router, BiRouter::jB_0)
               && has (s->router, BiRouter::jA0_0, s->io, IOStrip::jMainL),
               "bidirectional jacks patch to outputs and inputs");
        drag (rB, empty, false);
        CHECK (count() == 1 && ! has (s->vco, VCO::jSawB, s->router, BiRouter::jB_0),
               "plain drag on an occupied bidirectional jack picks its cable up");
        drag (rA0, at (mainR), true);
        CHECK (count() == 2 && has (s->router, BiRouter::jA0_0, s->io, IOStrip::jMainR),
               "Cmd-drag on a bidirectional jack stacks a new cable");

        proc.clearAllCables();
        drag (vcoSawB, at (vcoSineB), false);
        drag (mainL, at (mainR), false);
        CHECK (count() == 0, "new Out-Out and In-In cables are refused");
    }

    // ---------------------------------------------------------------- U02 --
    GROUP ("U02 stable cable colours");
    {
        reset();
        using PV = pf50ui::PanelView;
        auto snap = proc.cableSnapshot();
        std::vector<juce::Colour> cols;
        for (auto& c : snap) cols.push_back (PV::cableColour (c));

        proc.addCable (eng.indexOf (s->vco), VCO::jSineB, eng.indexOf (s->tws), TWS::jIn0);
        proc.removeCable (snap[1]);
        bool same = true;
        for (size_t i = 0; i < snap.size(); ++i)
            if (i != 1 && PV::cableColour (snap[i]) != cols[i]) same = false;
        CHECK (same, "colours unchanged when other cables are added / removed");

        const Cable c = snap[2], flipped { c.modB, c.jackB, c.modA, c.jackA };
        CHECK (PV::cableColour (c) == PV::cableColour (flipped), "colour independent of end order");

        // a picked-up cable keeps its colour while held
        reset();
        const auto picked = PV::cableColour (cab (s->vco, VCO::jSawB, s->vcfH, VCF1973::jIn));
        v.jackDragStart (vcfIn, {});
        const auto whileHeld = v.dragColour();
        v.jackDragEnd (at (vcfIn));
        v.jackDragStart (twsIn, {});            // empty input: brand-new cable
        const auto fresh = v.dragColour();
        v.jackDragEnd (empty);
        CHECK (whileHeld == picked && fresh != picked && count() == N,
               "picked-up cable keeps its colour; a new cable is drawn white");

        // fan-out from one output gets varied colours (not just two)
        std::set<juce::uint32> distinct;
        for (int k = 0; k < 12; ++k)
            distinct.insert (PV::cableColour (Cable { eng.indexOf (s->env), EnvGen::jOut, k + 2, 0 }).getARGB());
        CHECK (distinct.size() >= 4, "fan-out cables from one output spread over the palette", (double) distinct.size());
    }

    // ---------------------------------------------------------------- U03 --
    GROUP ("U03 jack tooltips with gesture hints");
    {
        int jacks = 0, bad = 0;
        juce::String offender;
        std::function<void (juce::Component*)> visit = [&] (juce::Component* c)
        {
            if (auto* j = dynamic_cast<pf50ui::JackW*> (c))
            {
                ++jacks;
                const auto t = j->getTooltip();
                const auto type = j->mod.jacks[(size_t) j->jack].type;
                const bool ok = t.startsWith (juce::String (j->mod.jacks[(size_t) j->jack].name) + ":")
                             && t.contains ("right-click")
                             && (type == JackType::Out ? t.contains ("patch a new cable") : t.contains ("pick up"));
                if (! ok) { ++bad; if (offender.isEmpty()) offender = t; }
            }
            for (auto* ch : c->getChildren()) visit (ch);
        };
        visit (ed);
        CHECK (jacks > 100 && bad == 0, "every jack names itself and its drag gesture", jacks, bad);
        if (bad) std::printf ("    e.g. [%s]\n", offender.toRawUTF8());
        bool tipWin = false;
        for (auto* ch : ed->getChildren()) if (dynamic_cast<juce::TooltipWindow*> (ch)) tipWin = true;
        CHECK (tipWin, "editor owns a TooltipWindow");
    }

    // ---------------------------------------------------------------- U04 --
    GROUP ("U04 right-click menu content");
    {
        reset();
        proc.addCable (eng.indexOf (s->env), EnvGen::jOut, eng.indexOf (s->tws), TWS::jIn0);
        auto list = v.cablesAtNewestFirst (envOut);
        CHECK (list.size() == 4 && list[0] == cab (s->env, EnvGen::jOut, s->tws, TWS::jIn0)
               && list[3] == cab (s->env, EnvGen::jOut, s->gates, DualGates::jLog0),
               "jack menu lists its cables newest first");
        CHECK (v.cablesAtNewestFirst (J (s->vco, VCO::jSineW)).empty(), "empty jack has nothing to list");
    }

    // ---------------------------------------------------------------- U05 --
    GROUP ("U05 state compatibility");
    {
        reset();
        proc.addCable (eng.indexOf (s->vco), VCO::jSineB, eng.indexOf (s->vcfH), VCF1973::jIn);
        const auto before = proc.cableSnapshot();
        juce::MemoryBlock mb;
        proc.getStateInformation (mb);
        PF50Processor p2;
        p2.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (p2.cableSnapshot() == before, "cables + creation order survive a state round-trip");

        // hand-built v1.0.x layout: PF50 { <params>, CABLES { C a/ja/b/jb } }
        juce::ValueTree root ("PF50");
        root.appendChild (proc.apvts.copyState(), nullptr);
        juce::ValueTree cables ("CABLES");
        juce::ValueTree e ("C");
        e.setProperty ("a", "vco", nullptr);  e.setProperty ("ja", VCO::jSawB, nullptr);
        e.setProperty ("b", "vcfP", nullptr); e.setProperty ("jb", VCF1973::jIn, nullptr);
        cables.appendChild (e, nullptr);
        root.appendChild (cables, nullptr);
        juce::MemoryBlock old;
        { juce::MemoryOutputStream mo (old, false); root.writeToStream (mo); }
        PF50Processor p3;
        p3.setStateInformation (old.getData(), (int) old.getSize());
        CHECK (p3.cableSnapshot().size() == 1 && p3.cableSnapshot()[0] == Cable { p3.sys.engine.indexOf (p3.sys.vco), VCO::jSawB,
                                                                                    p3.sys.engine.indexOf (p3.sys.vcfP), VCF1973::jIn },
               "a v1.0-layout session loads its cables");

        auto tree = juce::ValueTree::readFromData (mb.getData(), mb.getSize());
        bool onlyOldKeys = tree.hasType ("PF50") && tree.getChildWithName ("CABLES").isValid();
        for (auto c : tree.getChildWithName ("CABLES"))
        {
            if (! c.hasType ("C") || c.getNumProperties() != 4) onlyOldKeys = false;
            for (auto k : { "a", "ja", "b", "jb" }) if (! c.hasProperty (k)) onlyOldKeys = false;
        }
        CHECK (onlyOldKeys, "saved cable layout is unchanged from v1.0 (opens in v1.0 too)");
    }

    // ---------------------------------------------------------------- U06 --
    GROUP ("U06 reported latency follows cable gestures");
    {
        // IN -> waveshaper -> OUT: the 2x folder makes this route 3 samples long
        proc.clearAllCables();
        proc.addCable (eng.indexOf (s->io),  IOStrip::jAudioL, eng.indexOf (s->tws), TWS::jIn0);
        proc.addCable (eng.indexOf (s->tws), TWS::jB0,         eng.indexOf (s->io),  IOStrip::jMainL);
        const int patched = proc.getLatencySamples();
        CHECK (patched > 0 && patched == s->audioLatency(), "waveshaper route reports its delay", patched, s->audioLatency());

        v.jackDragStart (twsIn, {});
        CHECK (proc.getLatencySamples() == s->audioLatency(), "latency is right while the cable is held",
               proc.getLatencySamples(), s->audioLatency());
        v.jackDragEnd (at (twsIn));
        CHECK (count() == 2 && proc.getLatencySamples() == patched, "pick up + drop back restores the reported latency",
               proc.getLatencySamples(), patched);

        drag (twsIn, at (vcoSineB), false);
        const bool restored = count() == 2;
        // (Out-Out drop is invalid, so the cable goes back)
        CHECK (restored && proc.getLatencySamples() == patched, "an invalid drop restores the reported latency",
               proc.getLatencySamples(), patched);

        drag (twsIn, empty, false);
        CHECK (count() == 1 && proc.getLatencySamples() == s->audioLatency(), "deleting the cable updates the reported latency",
               proc.getLatencySamples(), s->audioLatency());
        proc.clearAllCables();
    }

    // ---------------------------------------------------------------- U07 --
    GROUP ("U07 window: zoom, screen cap, scrolling");
    {
        const int W = v.logicalW, H = v.logicalH, HH = pf50ui::HEADER_H;
        ed->testCap = juce::Point<int> (1400, 900); // a laptop-sized screen
        auto& con = ed->constrainer;
        auto drag = [&] (int w, int h)
        {
            juce::Rectangle<int> b (0, 0, w, h);
            con.checkBounds (b, ed->getBounds(), {}, false, false, true, true);
            ed->setSize (b.getWidth(), b.getHeight());
        };
        auto vbar = [&] { return ed->viewport.getVerticalScrollBar().isVisible(); };
        auto hbar = [&] { return ed->viewport.getHorizontalScrollBar().isVisible(); };

        drag ((int) (0.6 * W), 10);
        CHECK (std::abs (ed->getZoom() - 0.6f) < 0.01f && ed->getHeight() == (int) std::lround ((float) H * ed->getZoom()) + HH
               && ! vbar() && ! hbar(), "small: the window is exactly the panel, no blank space", ed->getZoom(), ed->getHeight());
        bool proportional = true, capped = true, noSideBar = true;
        for (int w = 560; w <= 1390; w += 10)
        {
            drag (w, 10);
            const auto shown = v.getBoundsInParent();
            if (std::abs ((float) shown.getWidth() / (float) shown.getHeight() - (float) W / (float) H) > 0.004f) proportional = false;
            if (ed->getWidth() > 1400 || ed->getHeight() > 900) capped = false;
            if (hbar()) noSideBar = false;
        }
        CHECK (proportional, "dragging keeps the panel's proportions at every width");
        CHECK (capped, "the window never exceeds the screen cap");
        CHECK (noSideBar, "widening never needs sideways scrolling");
        drag (1390, 10);
        CHECK (vbar() && ed->getHeight() == 900 && ed->getZoom() > 1.3f, "wide: the window stops at the cap and scrolls up and down", ed->getZoom());
        ed->viewport.setViewPosition (0, 1 << 20);
        const auto ioBottom = ed->getLocalArea (&v, juce::Rectangle<int> (0, H - 4, W, 4)).getBottom();
        CHECK (ioBottom <= ed->getHeight() + 1, "scrolled to the end, the I/O strip is fully visible", ioBottom, ed->getHeight());
        drag (2800, 10);
        CHECK (ed->getZoom() > 2.5f && vbar() && hbar() && ed->getWidth() == 1400, "past the screen's width the zoom keeps rising", ed->getZoom());

        ed->zoomTo (1.5f);
        const juce::Point<float> anchor (300, 200);
        auto under = [&] { return (anchor + ed->viewport.getViewPosition().toFloat()) / ed->getZoom(); };
        ed->viewport.setViewPosition (150, 300);
        const auto before = under();
        ed->zoomTo (2.0f, anchor);
        CHECK (under().getDistanceFrom (before) < 1.5f, "zooming keeps the point under the pointer in place", under().getDistanceFrom (before));

        ed->zoomTo (1.0f); ed->stepZoom (1);
        CHECK (std::abs (ed->getZoom() - 1.1f) < 0.001f, "+ goes to the next step", ed->getZoom());
        ed->stepZoom (-1); ed->stepZoom (-1);
        CHECK (std::abs (ed->getZoom() - 0.9f) < 0.001f, "- goes to the previous step", ed->getZoom());
        ed->zoomTo (99.0f); const float top = ed->getZoom(); ed->zoomTo (0.01f);
        CHECK (top == 3.0f && ed->getZoom() == 0.5f, "zoom stays within 50-300 %", ed->getZoom(), top);
        ed->zoomTo (ed->zoomToFitPanel());
        CHECK (! vbar() && ! hbar(), "Fit whole panel shows everything", ed->getZoom());

        // plain wheel over a knob scrolls the panel and leaves the knob alone
        ed->zoomTo (1.4f); ed->viewport.setViewPosition (0, 0);
        pf50ui::KnobW* knob = v.modules()[0]->knobs[0];
        proc.apvts.getParameter (PF50Processor::paramID (v.modules()[0]->mod, 0))->setValueNotifyingHost (0.5f);
        knob = nullptr;
        for (auto* k : v.modules()[0]->knobs) if (std::abs (k->val - 0.5f) < 1e-6f) { knob = k; break; }
        const float was = knob->val;
        juce::MouseWheelDetails wd; wd.deltaX = 0; wd.deltaY = -0.5f; wd.isReversed = false; wd.isSmooth = true; wd.isInertial = false;
        auto ev = [&] (juce::ModifierKeys mods)
        {
            return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), { 5, 5 }, mods, 0, 0, 0, 0, 0, knob, knob,
                                     juce::Time::getCurrentTime(), { 5, 5 }, juce::Time::getCurrentTime(), 1, false);
        };
        knob->mouseWheelMove (ev ({}), wd);
        CHECK (knob->val == was && ed->viewport.getViewPositionY() > 0, "scrolling over a knob moves the panel, not the knob", ed->viewport.getViewPositionY());
        knob->mouseWheelMove (ev (juce::ModifierKeys (juce::ModifierKeys::altModifier)), wd); pump (1);
        CHECK (knob->val < was, "Option-scroll nudges the knob", knob->val, was);
        const float z0 = ed->getZoom();
        knob->mouseWheelMove (ev (juce::ModifierKeys (juce::ModifierKeys::commandModifier)), wd);
        CHECK (ed->getZoom() < z0, "Cmd-scroll zooms", ed->getZoom(), z0);

        // cables still land on the right jack when zoomed and scrolled
        reset(); ed->zoomTo (1.75f); ed->viewport.setViewPosition (120, 500);
        v.jackDragStart (vcfIn, {}); v.jackDragMove (at (vcfPIn)); v.jackDragEnd (at (vcfPIn));
        CHECK (has (s->vco, VCO::jSawB, s->vcfP, VCF1973::jIn), "patching works while zoomed and scrolled");

        ed->zoomTo (1.25f);
        juce::MemoryBlock mb; proc.getStateInformation (mb);
        PF50Processor p2; p2.setStateInformation (mb.getData(), (int) mb.getSize());
        std::unique_ptr<juce::AudioProcessorEditor> e2 (p2.createEditor());
        CHECK (std::abs (dynamic_cast<pf50ui::PF50Editor*> (e2.get())->getZoom() - 1.25f) < 0.001f, "the zoom is saved with the session");
        e2.reset();
        CHECK (std::abs (p2.getEditorZoom() - 1.25f) < 0.001f, "closing and reopening keeps it");
        ed->testCap.reset();
    }

    // ---------------------------------------------------------------- U08 --
    GROUP ("U08 matching panels");
    {
        const auto& r = v.panelRects();
        CHECK (r.size() == 3 && r[0].getWidth() == r[1].getWidth() && r[1].getWidth() == r[2].getWidth()
               && r[0].getHeight() == r[1].getHeight() && r[1].getHeight() == r[2].getHeight()
               && r[0].getX() == r[1].getX() && r[1].getX() == r[2].getX(), "all three panels have the same size and edges",
               r[0].getWidth(), r[1].getWidth());
        int overlaps = 0, outside = 0, gaps = 0;
        for (auto* m : v.modules())
        {
            std::vector<juce::Component*> cs;
            for (auto* c : m->jacks) cs.push_back (c);
            for (auto* c : m->knobs) cs.push_back (c);
            for (auto* c : m->buttons) cs.push_back (c);
            for (size_t i = 0; i < cs.size(); ++i)
            {
                if (! m->getLocalBounds().contains (cs[i]->getBounds())) ++outside;
                for (size_t k = i + 1; k < cs.size(); ++k)
                {
                    const auto a = cs[i]->getBounds().toFloat(), b = cs[k]->getBounds().toFloat();
                    if (a.getCentre().getDistanceFrom (b.getCentre()) < (a.getWidth() + b.getWidth()) * 0.5f - 7.0f) ++overlaps;
                }
            }
        }
        for (int i = 0; i + 1 < v.modules().size(); ++i)
        {
            auto a = v.modules()[i]->getBounds(), b = v.modules()[i + 1]->getBounds();
            if (a.getY() == b.getY() && a.getRight() != b.getX()) ++gaps;
        }
        CHECK (overlaps == 0 && outside == 0 && gaps == 0, "no control overlaps another, leaves its module, or leaves a gap", overlaps, outside + gaps);
    }

    // ---------------------------------------------------------------- U09 --
    GROUP ("U09 presets");
    {
        auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("pf50_ux_presets_" + juce::String (juce::Random::getSystemRandom().nextInt (1 << 30)));
        proc.setUserPresetFolder (tmp);
        auto values = [] (PF50Processor& p) { std::vector<float> x; for (auto* q : p.getParameters()) x.push_back (q->getValue()); return x; };

        // factory patches start from a clean panel
        PF50Processor clean; clean.loadFactoryPatch (3);
        juce::Random rnd (50);
        for (auto* q : proc.getParameters()) q->setValueNotifyingHost (rnd.nextFloat());
        CHECK (proc.isPresetModified() && ed->presetText().endsWith ("*"), "changing the panel adds a star");
        ed->presetMenuChosen (4);
        CHECK (values (proc) == values (clean) && proc.cableSnapshot() == clean.cableSnapshot() && ed->presetText() == "Random Dance",
               "a factory patch sets the whole panel; nothing carries over");

        // a deliberately awkward patch: random everything, stacked and bidirectional cables
        for (auto* q : proc.getParameters()) q->setValueNotifyingHost (rnd.nextFloat());
        proc.addCable (eng.indexOf (s->vco), VCO::jSineB, eng.indexOf (s->tws), TWS::jIn0);
        proc.addCable (eng.indexOf (s->vcoP), VCO::jSineB, eng.indexOf (s->router), BiRouter::jB_0);
        const auto wantV = values (proc); const auto wantC = proc.cableSnapshot(); const int wantL = proc.getLatencySamples();
        CHECK (ed->saveUserPresetNamed ("Zebra 1") && proc.userPresetFiles().size() == 1 && ed->presetText() == "Zebra 1",
               "SAVE writes a file and shows its name");
        ed->presetMenuChosen (1); // Init
        CHECK (proc.cableSnapshot().empty() && proc.getLatencySamples() == 0, "Init empties the panel");
        ed->rebuildPresetMenu(); ed->presetMenuChosen (pf50ui::PF50Editor::kUserBase);
        CHECK (values (proc) == wantV && proc.cableSnapshot() == wantC && proc.getLatencySamples() == wantL && ! proc.isPresetModified(),
               "loading it restores every knob, switch and cable exactly, and the reported delay", (double) wantV.size(), (double) wantC.size());

        // same audio, sample for sample
        {
            auto render = [] (PF50Processor& p)
            {
                p.setRateAndBufferSizeDetails (48000.0, 256); p.prepareToPlay (48000.0, 256);
                std::vector<float> out; juce::AudioBuffer<float> b (2, 256); juce::MidiBuffer m;
                for (int i = 0; i < 200; ++i) { b.clear(); m.clear(); if (i == 4) m.addEvent (juce::MidiMessage::noteOn (1, 48, (juce::uint8) 100), 0);
                                                p.processBlock (b, m); out.insert (out.end(), b.getReadPointer (0), b.getReadPointer (0) + 256); }
                return out;
            };
            PF50Processor a, b; juce::String err; a.loadFactoryPatch (1); a.setUserPresetFolder (tmp); b.setUserPresetFolder (tmp);
            a.saveUserPreset (tmp.getChildFile ("voice.pf50preset"), "voice", err);
            const bool ok = b.loadUserPreset (tmp.getChildFile ("voice.pf50preset"), err);
            const auto ra = render (a), rb = render (b);
            float pk = 0; for (float x : ra) pk = std::max (pk, std::abs (x));
            CHECK (ok && ra == rb && pk > 0.1f, "a saved patch sounds identical when reloaded (bit-exact)", pk);
        }

        // stepping, replacing, bad files
        proc.loadFactoryPatch (4); ed->stepPreset (1);
        CHECK (ed->presetText() == "voice" || ed->presetText() == "Zebra 1", "> goes from the last factory patch to your presets");
        ed->stepPreset (-1); CHECK (ed->presetText() == "Sequenced Line", "< goes back");
       #if ! JUCE_LINUX // (a modal window needs a window manager, which headless CI lacks)
        ed->saveUserPresetNamed ("Zebra 1");
        CHECK (ed->pendingDialog() != nullptr && proc.getPresetLabel().factory == 4, "an existing name asks before replacing");
        ed->pendingDialog()->exitModalState (0); pump (3);
       #endif
        const auto good = tmp.getChildFile ("Zebra 1.pf50preset").loadFileAsString();
        PF50Processor check; juce::String err; check.loadUserPreset (tmp.getChildFile ("Zebra 1.pf50preset"), err);
        CHECK (check.cableSnapshot() == wantC, "Cancel leaves the old file alone");

        const auto v0 = values (proc); const auto c0 = proc.cableSnapshot();
        int accepted = 0, n = 0;
        auto bad = [&] (const juce::String& text)
        {
            auto f = tmp.getChildFile ("bad.pf50preset"); f.replaceWithText (text); ++n;
            juce::String e; if (proc.loadUserPreset (f, e) || e.isEmpty()) { ++accepted; std::printf ("    accepted: %s\n", text.substring (0, 60).toRawUTF8()); }
        };
        bad (""); bad ("hello"); bad ("{}"); bad (good.substring (0, good.length() / 2));
        bad (good.replace ("Paperface 50 preset", "Serge Animal TKB v2 preset"));
        bad (good.replace ("\"formatVersion\": 1", "\"formatVersion\": 2"));
        bad (good.replace ("\"value\": 0.", "\"value\": 9."));
        bad (good.replace ("\"a\": \"vco\"", "\"a\": \"nope\""));
        bad (good.replace ("\"ja\": ", "\"ja\": 9"));
        bad (good.replace ("\"cables\"", "\"cabels\""));
        CHECK (accepted == 0 && values (proc) == v0 && proc.cableSnapshot() == c0, "damaged, foreign and newer files are refused and change nothing", n, accepted);

        // the name travels with the session; older sessions have none
        juce::MemoryBlock mb; ed->rebuildPresetMenu(); proc.loadUserPreset (tmp.getChildFile ("Zebra 1.pf50preset"), err); proc.getStateInformation (mb);
        PF50Processor p2; p2.setStateInformation (mb.getData(), (int) mb.getSize());
        CHECK (p2.getPresetLabel().user == "Zebra 1" && ! p2.isPresetModified(), "a reopened session remembers its preset");
        auto old = juce::ValueTree::readFromData (mb.getData(), mb.getSize()); old.removeAllProperties (nullptr);
        juce::MemoryBlock omb; { juce::MemoryOutputStream mo (omb, false); old.writeToStream (mo); }
        PF50Processor p3; p3.setStateInformation (omb.getData(), (int) omb.getSize());
        CHECK (values (p3) == wantV && p3.cableSnapshot() == wantC && p3.getEditorZoom() == 0.0f, "a v1.2 session still loads completely");
        tmp.deleteRecursively();
    }

    std::printf ("\n==================== %d passed, %d failed ====================\n", passed, failed);
    edBase.reset();
    return failed;
}
