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
    const auto empty = v.localPointToGlobal (juce::Point<int> (v.logicalW / 2, pf50ui::HEADER_H + 4)).toFloat(); // gap above the top row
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

    std::printf ("\n==================== %d passed, %d failed ====================\n", passed, failed);
    edBase.reset();
    return failed;
}
