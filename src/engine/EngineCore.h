// Paperface 50 — patchable engine core (no JUCE dependency; headless-testable)
// Voltage-domain modular graph. WHITE = 0..5V CV, RED = 0/5V logic,
// BLACK = bipolar audio (±2.5V nominal), rails ±12V.
#pragma once
#include <cmath>
#include <cstdint>
#include <cstring>
#include <memory>
#include <string>
#include <vector>
#include <algorithm>

namespace pf50 {

constexpr float kCV      = 5.0f;   // full-scale DC control voltage
constexpr float kAudio   = 2.5f;   // nominal audio amplitude (±)
constexpr float kRails   = 12.0f;  // system voltage rails (clamp)
constexpr float kLogicHi = 2.5f;   // threshold: a signal above this reads "high"

enum class JackType : uint8_t { In, Out, Bi };
enum class JackColor : uint8_t { White, Red, Black, Purple, Grey, TRS };

inline float clampRails (float v) { return v >  kRails ? kRails : (v < -kRails ? -kRails : v); }
inline bool  isHigh     (float v) { return v > kLogicHi; }
inline float flushDenorm(float v) { return std::fabs(v) < 1.0e-15f ? 0.0f : v; }

struct Jack
{
    const char* name = "";
    JackType    type = JackType::In;
    JackColor   color = JackColor::White;
    float       value = 0.0f;      // last output value (Out / Bi acting as out)
    bool        biDriven = false;  // Bi jacks: true when patch resolves it as an input
};

// A knob/switch/button owned by a module. The plugin layer binds these to host
// parameters; tests poke .v directly. Range is 0..1 unless noted; modules map.
struct Ctl
{
    const char* name = "";
    float v = 0.0f;      // current value, read by the module every tick
    float def = 0.0f;
    int   steps = 0;     // 0 = continuous; 2 = toggle; 3 = 3-pos switch...
    // linear ramp toward a new value (Engine::setTarget); inactive when ramp == 0
    float target = 0.0f, start = 0.0f, inc = 0.0f;
    int   ramp = 0, len = 0;
};

class Engine;

class Module
{
public:
    virtual ~Module() = default;

    std::string id;      // stable id, e.g. "vcoP"
    std::string title;   // panel title, e.g. "OSCILLATOR+"
    std::vector<Jack> jacks;
    std::vector<Ctl>  ctls;
    std::vector<float> leds; // 0..1 brightness, written by tick, read by UI

    virtual void prepare (double sampleRate) { sr = (float) sampleRate; }
    virtual void tick() = 0; // one sample: read inputs, write jack values

    // Optional first phase, run for every such module before any module's tick().
    // A module whose outputs come from outside the graph (the I/O strip: MIDI, host
    // clock, DAW audio in) writes them here, so modules ticked earlier than it in
    // creation order still see this sample's value instead of the previous one.
    virtual bool hasInputPhase() const { return false; }
    virtual void tickInputs() {}
    virtual bool isInputPhaseJack (int /*jack*/) const { return false; }

    // Latency model, used by Engine::pathLatency (no effect on the audio).
    // A module passes input to output in the same sample. Jacks may belong to
    // independent sections (-1 = whole module): a signal only crosses from an input
    // to an output of the same section, and a cable from one section's output to a
    // later section's input is read in the same tick (sections run in order).
    virtual int  sectionOf (int /*jack*/) const { return -1; }
    virtual bool passesThrough (int /*inJack*/) const { return true; } // false: input only taps (e.g. BAL IN)
    // Delay, in whole samples, a module adds between an input and an output (e.g. the
    // waveshaper's oversampling filters). 0 for almost everything.
    virtual int  internalLatency (int /*inJack*/, int /*outJack*/) const { return 0; }

    // -- helpers wired by Engine::rebuild() --------------------------------
    float in (int jackIdx) const;        // summed, rail-clamped input
    bool  connected (int jackIdx) const; // any cable on this jack?
    float biOut (int jackIdx) const;     // for Bi jacks acting as inputs

    int addJack (const char* n, JackType t, JackColor c)
    { jacks.push_back ({ n, t, c, 0.0f, false }); return (int) jacks.size() - 1; }
    int addCtl (const char* n, float def, int steps = 0)
    { ctls.push_back ({ n, def, def, steps }); return (int) ctls.size() - 1; }

    float sr = 48000.0f;

    // per-jack source pointers (outputs feeding this jack), rebuilt on patch change
    struct Feed { std::vector<const float*> src; };
    std::vector<Feed> feeds;
};

inline float Module::in (int j) const
{
    const auto& f = feeds[(size_t) j];
    float s = 0.0f;
    for (auto* p : f.src) s += *p;
    return clampRails (s);
}
inline bool Module::connected (int j) const { return ! feeds[(size_t) j].src.empty(); }
inline float Module::biOut (int j) const { return in (j); }

struct Cable
{
    int modA = 0, jackA = 0, modB = 0, jackB = 0;
    bool operator== (const Cable& o) const
    { return (modA==o.modA && jackA==o.jackA && modB==o.modB && jackB==o.jackB)
          || (modA==o.modB && jackA==o.jackB && modB==o.modA && jackB==o.jackA); }
};

class Engine
{
public:
    std::vector<std::unique_ptr<Module>> mods;
    std::vector<Cable> cables;

    template <typename T, typename... A>
    T* add (const char* id, const char* title, A&&... a)
    {
        auto m = std::make_unique<T> (std::forward<A> (a)...);
        m->id = id; m->title = title;
        auto* raw = m.get();
        mods.push_back (std::move (m));
        return raw;
    }

    Module* byId (const std::string& id)
    {
        for (auto& m : mods) if (m->id == id) return m.get();
        return nullptr;
    }
    int indexOf (const Module* m) const
    {
        for (size_t i = 0; i < mods.size(); ++i) if (mods[i].get() == m) return (int) i;
        return -1;
    }

    void prepare (double sampleRate)
    {
        size_t nCtl = 0;
        for (auto& m : mods) nCtl += m->ctls.size();
        for (auto* c : ramping) { c->v = c->target; c->ramp = 0; }
        ramping.clear(); ramping.reserve (nCtl);
        for (auto& m : mods) { m->prepare (sampleRate); }
        rebuild();
    }

    bool connect (int mA, int jA, int mB, int jB)
    {
        if (mA < 0 || mB < 0 || mA >= (int) mods.size() || mB >= (int) mods.size()) return false;
        if (jA < 0 || jB < 0 || jA >= (int) mods[mA]->jacks.size() || jB >= (int) mods[mB]->jacks.size()) return false;
        if (mA == mB && jA == jB) return false;
        Cable c { mA, jA, mB, jB };
        for (auto& e : cables) if (e == c) return false;
        cables.push_back (c);
        rebuild();
        return true;
    }
    void disconnectAt (int m, int j)
    {
        cables.erase (std::remove_if (cables.begin(), cables.end(),
            [&] (const Cable& c) { return (c.modA==m && c.jackA==j) || (c.modB==m && c.jackB==j); }),
            cables.end());
        rebuild();
    }
    void removeCable (const Cable& c)
    {
        cables.erase (std::remove (cables.begin(), cables.end(), c), cables.end());
        rebuild();
    }
    void clearCables() { cables.clear(); rebuild(); }

    // Resolve feeds. Direction: Out -> In. Bi jacks: a Bi jack is *driven*
    // (acts as input) when connected to any Out jack or to a Bi jack that is
    // itself fed by an Out elsewhere; otherwise it acts as an output.
    void rebuild()
    {
        inputPhase.clear();
        for (auto& m : mods) if (m->hasInputPhase()) inputPhase.push_back (m.get());
        for (auto& m : mods)
        {
            m->feeds.assign (m->jacks.size(), {});
            for (auto& j : m->jacks) j.biDriven = false;
        }
        // pass 1: mark Bi jacks connected to a pure Out as driven
        auto jackOf = [&] (int mi, int ji) -> Jack& { return mods[(size_t) mi]->jacks[(size_t) ji]; };
        for (auto& c : cables)
        {
            auto &a = jackOf (c.modA, c.jackA), &b = jackOf (c.modB, c.jackB);
            if (a.type == JackType::Bi && b.type == JackType::Out) a.biDriven = true;
            if (b.type == JackType::Bi && a.type == JackType::Out) b.biDriven = true;
        }
        // pass 2 (one relaxation): Bi fed by an undriven Bi that has an Out feed
        for (auto& c : cables)
        {
            auto &a = jackOf (c.modA, c.jackA), &b = jackOf (c.modB, c.jackB);
            if (a.type == JackType::Bi && b.type == JackType::Bi)
            {
                if (b.biDriven && ! a.biDriven) { /* b is input; a stays source */ }
            }
        }
        // wire feeds: for each cable, source = Out (or un-driven Bi), dest = In (or driven Bi)
        for (auto& c : cables)
        {
            auto &a = jackOf (c.modA, c.jackA), &b = jackOf (c.modB, c.jackB);
            auto isSource = [] (const Jack& j) { return j.type == JackType::Out || (j.type == JackType::Bi && ! j.biDriven); };
            auto isDest   = [] (const Jack& j) { return j.type == JackType::In  || (j.type == JackType::Bi &&   j.biDriven); };
            if (isSource (a) && isDest (b))
                mods[(size_t) c.modB]->feeds[(size_t) c.jackB].src.push_back (&a.value);
            if (isSource (b) && isDest (a))
                mods[(size_t) c.modA]->feeds[(size_t) c.jackA].src.push_back (&b.value);
            // Bi-to-Bi with neither driven: pass both ways (banana wire),
            // letting the router modules sort out signal direction.
            if (a.type == JackType::Bi && b.type == JackType::Bi && ! a.biDriven && ! b.biDriven)
            {
                mods[(size_t) c.modB]->feeds[(size_t) c.jackB].src.push_back (&a.value);
                mods[(size_t) c.modA]->feeds[(size_t) c.jackA].src.push_back (&b.value);
            }
        }
    }

    void tick()
    {
        if (! ramping.empty()) advanceRamps();
        for (auto* m : inputPhase) m->tickInputs();
        for (auto& m : mods) m->tick();
    }

    // Move a continuous control to `value` along a straight line over `samples` ticks
    // (the value is reached on the last of them), instead of jumping. Switches and
    // buttons (steps > 0), and samples <= 1, jump. Retargeting mid-ramp starts the new
    // line from wherever the control is. No allocation: `ramping` is reserved in prepare().
    void setTarget (Ctl& c, float value, int samples)
    {
        if (c.steps > 0 || samples <= 1 || value == c.v)
        {
            c.v = c.target = value;
            if (c.ramp > 0) { c.ramp = 0; ramping.erase (std::find (ramping.begin(), ramping.end(), &c)); }
            return;
        }
        if (c.ramp > 0 && c.target == value) return; // already heading there
        if (c.ramp == 0) ramping.push_back (&c);
        c.target = value;
        c.start = c.v;
        c.ramp = c.len = samples;
        c.inc = (value - c.v) / (float) samples;
    }
    void advanceRamps()
    {
        size_t w = 0;
        for (size_t r = 0; r < ramping.size(); ++r)
        {
            Ctl& c = *ramping[r];
            // start + k * inc rather than v += inc: accumulating a step that is tiny next
            // to v drifts by up to the step itself over a long ramp
            if (--c.ramp > 0) { c.v = c.start + c.inc * (float) (c.len - c.ramp); ramping[w++] = &c; }
            else c.v = c.target; // land exactly
        }
        ramping.resize (w);
    }
    std::vector<Ctl*> ramping;

    // Shortest signal delay, in whole samples, from any of `srcs` (output jacks) to any
    // of `sinks` (input jacks), following the cables and the tick order: a cable into a
    // module ticked later in the same sample costs 0, one into a module ticked earlier
    // (or into itself) costs 1, because that module reads last sample's value. Returns
    // -1 when no path exists. Modules are assumed to have no internal delay.
    int pathLatency (const std::vector<std::pair<int,int>>& srcs,
                     const std::vector<std::pair<int,int>>& sinks) const
    {
        constexpr int kInf = 1 << 28;
        const int nm = (int) mods.size();
        // owner of every jack value pointer, to map feeds back to (module, jack)
        std::vector<std::vector<int>> outT (mods.size());
        for (int m = 0; m < nm; ++m) outT[(size_t) m].assign (mods[(size_t) m]->jacks.size(), kInf);
        auto ownerOf = [&] (const float* p, int& om, int& oj)
        {
            for (int m = 0; m < nm; ++m)
            {
                auto& js = mods[(size_t) m]->jacks;
                if (! js.empty() && p >= &js.front().value && p <= &js.back().value)
                    for (int j = 0; j < (int) js.size(); ++j)
                        if (&js[(size_t) j].value == p) { om = m; oj = j; return true; }
            }
            return false;
        };
        // samples between source jack (sm, sj) being written and input (dm, dj) reading it
        auto feedDelay = [&] (int sm, int sj, int dm, int dj)
        {
            if (mods[(size_t) sm]->isInputPhaseJack (sj)) return 0; // written before any tick
            if (sm != dm) return sm < dm ? 0 : 1;                    // tick order
            int so = mods[(size_t) sm]->sectionOf (sj), si = mods[(size_t) dm]->sectionOf (dj);
            return (so >= 0 && si >= 0 && so < si) ? 0 : 1;          // earlier section of itself
        };
        for (auto& s : srcs) outT[(size_t) s.first][(size_t) s.second] = 0;
        // Bellman-Ford over 0/1 edge weights; the graph is tiny
        for (bool changed = true; changed;)
        {
            changed = false;
            for (int m = 0; m < nm; ++m)
            {
                auto& mod = *mods[(size_t) m];
                for (int ij = 0; ij < (int) mod.feeds.size(); ++ij)
                {
                    int arrive = kInf;
                    for (auto* p : mod.feeds[(size_t) ij].src)
                    {
                        int sm = 0, sj = 0;
                        if (! ownerOf (p, sm, sj)) continue;
                        int t = outT[(size_t) sm][(size_t) sj];
                        if (t >= kInf) continue;
                        int d;
                        d = feedDelay (sm, sj, m, ij);
                        arrive = std::min (arrive, t + d);
                    }
                    if (arrive >= kInf || ! mod.passesThrough (ij)) continue;
                    for (int oj = 0; oj < (int) mod.jacks.size(); ++oj)
                    {
                        auto& J = mod.jacks[(size_t) oj];
                        bool isOut = J.type == JackType::Out || (J.type == JackType::Bi && ! J.biDriven);
                        if (! isOut || mod.isInputPhaseJack (oj)) continue;
                        int si = mod.sectionOf (ij), so = mod.sectionOf (oj);
                        if (si >= 0 && so >= 0 && si != so) continue;
                        const int t = arrive + mod.internalLatency (ij, oj);
                        if (t < outT[(size_t) m][(size_t) oj]) { outT[(size_t) m][(size_t) oj] = t; changed = true; }
                    }
                }
            }
        }
        int best = kInf;
        for (auto& k : sinks)
        {
            auto& mod = *mods[(size_t) k.first];
            for (auto* p : mod.feeds[(size_t) k.second].src)
            {
                int sm = 0, sj = 0;
                if (! ownerOf (p, sm, sj)) continue;
                int t = outT[(size_t) sm][(size_t) sj];
                if (t >= kInf) continue;
                int d = feedDelay (sm, sj, k.first, k.second);
                best = std::min (best, t + d);
            }
        }
        return best >= kInf ? -1 : best;
    }

    std::vector<Module*> inputPhase; // modules with tickInputs(), rebuilt with the feeds
};

} // namespace pf50
