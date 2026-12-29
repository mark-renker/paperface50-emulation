// Paperface 50 - user preset files (.pf50preset), JUCE-free.
// Ported from Serge Animal TKB v2.1 (src/engine/PatchFile.h).
//
// A user preset is the FULL patch: every ctl value (= every APVTS parameter) and
// the complete cable set in creation order. The window size and zoom are not part
// of it. Files are human-readable JSON:
//
//   {
//     "format": "Paperface 50 preset",
//     "formatVersion": 1,
//     "name": "My Patch",
//     "generator": "Paperface 50 1.3.0",
//     "params": [ { "id": "vco_0", "name": "VCO FREQ", "value": 0.4045 }, ... ],
//     "cables": [ { "a": "io", "ja": 1, "b": "env", "jb": 2, "label": "IO GATE -> ENV START" }, ... ]
//   }
//
// The instrument and the FX version share one engine, so they share presets.
// Param ids are the APVTS ids "{moduleId}_{ctlIndex}"; values are the engine ctl
// values (continuous 0..1, stepped = step index) with 9 significant digits, so every
// float round-trips exactly. "name" and "label" on entries are for humans only.
//
// Loading is all-or-nothing: decode() validates the whole file into a Patch before
// anything is applied, so a bad file changes nothing.
//  - not JSON / wrong "format" / formatVersion newer than this build -> error
//  - params missing from the file (older files) take their defaults
//  - unknown param ids (files from a newer build) are ignored
//  - non-finite or out-of-range values, unknown modules or jacks -> error
#pragma once
#include "EngineCore.h"
#include <cctype>
#include <cstdio>
#include <cstdlib>
#include <limits>
#include <locale>
#include <map>
#include <sstream>

namespace pf50::patchfile {

constexpr const char* kFormatTag = "Paperface 50 preset";
constexpr int kFormatVersion = 1;
constexpr const char* kExtension = ".pf50preset";
constexpr size_t kMaxFileBytes = 4u << 20; // a real preset is ~10 KB

struct Patch
{
    std::string name;
    std::vector<float> ctls;   // flat, frozen module/ctl declaration order (defaults filled)
    std::vector<Cable> cables; // engine module indices
};

inline std::string paramId (const Module& m, int c) { return m.id + "_" + std::to_string (c); }

inline size_t numCtls (const Engine& e)
{
    size_t n = 0;
    for (auto& m : e.mods) n += m->ctls.size();
    return n;
}

// ---------------------------------------------------------------- JSON ------
namespace json {

struct Value
{
    enum class T { Null, Bool, Num, Str, Arr, Obj } t = T::Null;
    bool b = false;
    double n = 0.0;
    std::string s;
    std::vector<Value> a;
    std::vector<std::pair<std::string, Value>> o;

    const Value* get (const char* key) const
    {
        if (t != T::Obj) return nullptr;
        for (auto& kv : o) if (kv.first == key) return &kv.second;
        return nullptr;
    }
};

class Parser
{
public:
    explicit Parser (const std::string& text) : p (text.data()), end (text.data() + text.size()) {}

    bool parse (Value& out, std::string& err)
    {
        ws();
        if (! value (out, 0)) { err = "not valid JSON (" + why + ")"; return false; }
        ws();
        if (p != end) { err = "not valid JSON (trailing data)"; return false; }
        return true;
    }

private:
    const char* p; const char* end; std::string why;

    bool fail (const char* w) { why = w; return false; }
    void ws() { while (p < end && (*p == ' ' || *p == '\t' || *p == '\n' || *p == '\r')) ++p; }
    bool lit (const char* w)
    {
        const char* q = p;
        for (; *w != 0; ++w, ++q) if (q >= end || *q != *w) return false;
        p = q; return true;
    }

    bool value (Value& v, int depth)
    {
        if (depth > 32) return fail ("nested too deeply");
        ws();
        if (p >= end) return fail ("unexpected end");
        const char c = *p;
        if (c == '{') return object (v, depth);
        if (c == '[') return array (v, depth);
        if (c == '"') { v.t = Value::T::Str; return str (v.s); }
        if (lit ("true"))  { v.t = Value::T::Bool; v.b = true;  return true; }
        if (lit ("false")) { v.t = Value::T::Bool; v.b = false; return true; }
        if (lit ("null"))  { v.t = Value::T::Null; return true; }
        return number (v);
    }
    bool object (Value& v, int depth)
    {
        v.t = Value::T::Obj; ++p; ws();
        if (p < end && *p == '}') { ++p; return true; }
        for (;;)
        {
            ws();
            std::string key;
            if (p >= end || *p != '"' || ! str (key)) return fail ("bad object key");
            ws();
            if (p >= end || *p != ':') return fail ("missing ':'");
            ++p;
            Value child;
            if (! value (child, depth + 1)) return false;
            v.o.emplace_back (std::move (key), std::move (child));
            ws();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == '}') { ++p; return true; }
            return fail ("missing ',' or '}'");
        }
    }
    bool array (Value& v, int depth)
    {
        v.t = Value::T::Arr; ++p; ws();
        if (p < end && *p == ']') { ++p; return true; }
        for (;;)
        {
            Value child;
            if (! value (child, depth + 1)) return false;
            v.a.push_back (std::move (child));
            ws();
            if (p < end && *p == ',') { ++p; continue; }
            if (p < end && *p == ']') { ++p; return true; }
            return fail ("missing ',' or ']'");
        }
    }
    static void utf8 (std::string& s, unsigned cp)
    {
        if (cp < 0x80) s += (char) cp;
        else if (cp < 0x800) { s += (char) (0xC0 | (cp >> 6)); s += (char) (0x80 | (cp & 0x3F)); }
        else if (cp < 0x10000) { s += (char) (0xE0 | (cp >> 12)); s += (char) (0x80 | ((cp >> 6) & 0x3F)); s += (char) (0x80 | (cp & 0x3F)); }
        else { s += (char) (0xF0 | (cp >> 18)); s += (char) (0x80 | ((cp >> 12) & 0x3F));
               s += (char) (0x80 | ((cp >> 6) & 0x3F)); s += (char) (0x80 | (cp & 0x3F)); }
    }
    bool hex4 (unsigned& cp)
    {
        cp = 0;
        for (int i = 0; i < 4; ++i, ++p)
        {
            if (p >= end) return false;
            const char h = *p;
            cp <<= 4;
            if (h >= '0' && h <= '9') cp |= (unsigned) (h - '0');
            else if (h >= 'a' && h <= 'f') cp |= (unsigned) (h - 'a' + 10);
            else if (h >= 'A' && h <= 'F') cp |= (unsigned) (h - 'A' + 10);
            else return false;
        }
        return true;
    }
    bool str (std::string& s)
    {
        ++p; // opening quote
        while (p < end)
        {
            const char c = *p++;
            if (c == '"') return true;
            if ((unsigned char) c < 0x20) return fail ("control character in string");
            if (c != '\\') { s += c; continue; }
            if (p >= end) break;
            const char e = *p++;
            switch (e)
            {
                case '"': s += '"'; break;   case '\\': s += '\\'; break;
                case '/': s += '/'; break;   case 'b': s += '\b'; break;
                case 'f': s += '\f'; break;  case 'n': s += '\n'; break;
                case 'r': s += '\r'; break;  case 't': s += '\t'; break;
                case 'u':
                {
                    unsigned cp = 0;
                    if (! hex4 (cp)) return fail ("bad \\u escape");
                    if (cp >= 0xD800 && cp < 0xDC00 && p + 1 < end && p[0] == '\\' && p[1] == 'u')
                    {
                        p += 2;
                        unsigned lo = 0;
                        if (! hex4 (lo) || lo < 0xDC00 || lo > 0xDFFF) return fail ("bad surrogate pair");
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
                    }
                    utf8 (s, cp);
                    break;
                }
                default: return fail ("bad escape");
            }
        }
        return fail ("unterminated string");
    }
    bool number (Value& v)
    {
        const char* q = p;
        if (q < end && (*q == '-' || *q == '+')) ++q;
        while (q < end && ((*q >= '0' && *q <= '9') || *q == '.' || *q == 'e' || *q == 'E' || *q == '-' || *q == '+')) ++q;
        if (q == p) return fail ("unexpected character");
        std::istringstream is (std::string (p, q));
        is.imbue (std::locale::classic()); // never the host's decimal comma
        double d = 0.0;
        is >> d;
        if (is.fail() || ! is.eof()) return fail ("bad number");
        v.t = Value::T::Num; v.n = d; p = q;
        return true;
    }
};

inline std::string quote (const std::string& s)
{
    std::string o = "\"";
    for (char ch : s)
    {
        const auto c = (unsigned char) ch;
        if (c == '"') o += "\\\"";
        else if (c == '\\') o += "\\\\";
        else if (c == '\n') o += "\\n";
        else if (c == '\t') o += "\\t";
        else if (c < 0x20) { char b[8]; std::snprintf (b, sizeof (b), "\\u%04x", (unsigned) c); o += b; }
        else o += (char) c;
    }
    return o + "\"";
}

} // namespace json

// ------------------------------------------------------------- encode -------
// flatCtls: every ctl value in frozen declaration order (size == numCtls).
inline std::string encode (const Engine& e, const std::vector<float>& flatCtls,
                           const std::vector<Cable>& cables,
                           const std::string& name, const std::string& generator)
{
    std::ostringstream os;
    os.imbue (std::locale::classic());
    os.precision (9); // float round-trips exactly through 9 significant digits

    os << "{\n"
       << "  \"format\": " << json::quote (kFormatTag) << ",\n"
       << "  \"formatVersion\": " << kFormatVersion << ",\n"
       << "  \"name\": " << json::quote (name) << ",\n"
       << "  \"generator\": " << json::quote (generator) << ",\n"
       << "  \"params\": [\n";
    size_t i = 0;
    bool first = true;
    for (auto& m : e.mods)
    {
        std::string upper = m->id;
        for (auto& ch : upper) ch = (char) std::toupper ((unsigned char) ch);
        for (int c = 0; c < (int) m->ctls.size(); ++c, ++i)
        {
            const float v = i < flatCtls.size() ? flatCtls[i] : m->ctls[(size_t) c].def;
            os << (first ? "" : ",\n") << "    { \"id\": " << json::quote (paramId (*m, c))
               << ", \"name\": " << json::quote (upper + " " + m->ctls[(size_t) c].name)
               << ", \"value\": " << (double) v << " }";
            first = false;
        }
    }
    os << "\n  ],\n  \"cables\": [\n";
    first = true;
    for (auto& c : cables)
    {
        if (c.modA < 0 || c.modB < 0 || c.modA >= (int) e.mods.size() || c.modB >= (int) e.mods.size()) continue;
        const auto& a = *e.mods[(size_t) c.modA];
        const auto& b = *e.mods[(size_t) c.modB];
        if ((size_t) c.jackA >= a.jacks.size() || (size_t) c.jackB >= b.jacks.size()) continue;
        std::string label = a.id + " " + a.jacks[(size_t) c.jackA].name + " -> " + b.id + " " + b.jacks[(size_t) c.jackB].name;
        for (auto& ch : label) ch = (char) std::toupper ((unsigned char) ch);
        os << (first ? "" : ",\n") << "    { \"a\": " << json::quote (a.id) << ", \"ja\": " << c.jackA
           << ", \"b\": " << json::quote (b.id) << ", \"jb\": " << c.jackB
           << ", \"label\": " << json::quote (label) << " }";
        first = false;
    }
    os << "\n  ]\n}\n";
    return os.str();
}

// ------------------------------------------------------------- decode -------
inline bool isInt (const json::Value* v, int lo, int hi, int& out)
{
    if (v == nullptr || v->t != json::Value::T::Num || ! std::isfinite (v->n)) return false;
    const double r = std::round (v->n);
    if (std::fabs (v->n - r) > 1.0e-9 || r < lo || r > hi) return false;
    out = (int) r;
    return true;
}

// Parse + validate the whole file against the engine's (frozen) structure.
// Touches nothing; `out` is only meaningful when this returns true.
inline bool decode (const Engine& e, const std::string& text, Patch& out, std::string& err)
{
    if (text.size() > kMaxFileBytes) { err = "file is too large to be a preset"; return false; }
    json::Value root;
    if (! json::Parser (text).parse (root, err)) return false;
    if (root.t != json::Value::T::Obj) { err = "not a Paperface 50 preset"; return false; }
    const auto* fmt = root.get ("format");
    if (fmt == nullptr || fmt->t != json::Value::T::Str || fmt->s != kFormatTag)
    { err = "not a Paperface 50 preset (missing format tag)"; return false; }
    int ver = 0;
    if (! isInt (root.get ("formatVersion"), 1, std::numeric_limits<int>::max(), ver))
    { err = "missing or invalid formatVersion"; return false; }
    if (ver > kFormatVersion)
    { err = "made by a newer version of the plugin (format " + std::to_string (ver) + ")"; return false; }

    Patch p;
    if (const auto* n = root.get ("name"); n != nullptr && n->t == json::Value::T::Str) p.name = n->s;

    // defaults first (params missing from older files keep their default)
    std::map<std::string, size_t> index;
    for (auto& m : e.mods)
        for (int c = 0; c < (int) m->ctls.size(); ++c)
        {
            index[paramId (*m, c)] = p.ctls.size();
            p.ctls.push_back (m->ctls[(size_t) c].def);
        }
    std::vector<const Ctl*> ctlDefs;
    for (auto& m : e.mods) for (auto& c : m->ctls) ctlDefs.push_back (&c);

    const auto* params = root.get ("params");
    if (params == nullptr || params->t != json::Value::T::Arr) { err = "missing params list"; return false; }
    for (auto& pv : params->a)
    {
        const auto* id = pv.get ("id");
        const auto* val = pv.get ("value");
        if (id == nullptr || id->t != json::Value::T::Str || val == nullptr || val->t != json::Value::T::Num)
        { err = "malformed param entry"; return false; }
        const auto it = index.find (id->s);
        if (it == index.end()) continue; // newer build's param: ignore
        const Ctl& def = *ctlDefs[it->second];
        if (! std::isfinite (val->n)) { err = "non-finite value for " + id->s; return false; }
        if (def.steps > 0)
        {
            int k = 0;
            if (! isInt (val, 0, def.steps - 1, k)) { err = "out-of-range value for " + id->s; return false; }
            p.ctls[it->second] = (float) k;
        }
        else
        {
            if (val->n < -1.0e-6 || val->n > 1.0 + 1.0e-6) { err = "out-of-range value for " + id->s; return false; }
            p.ctls[it->second] = std::clamp ((float) val->n, 0.0f, 1.0f);
        }
    }

    const auto* cables = root.get ("cables");
    if (cables == nullptr || cables->t != json::Value::T::Arr) { err = "missing cables list"; return false; }
    auto modIndex = [&e] (const json::Value* v) -> int
    {
        if (v == nullptr || v->t != json::Value::T::Str) return -1;
        for (size_t i = 0; i < e.mods.size(); ++i) if (e.mods[i]->id == v->s) return (int) i;
        return -1;
    };
    for (auto& cv : cables->a)
    {
        Cable c;
        c.modA = modIndex (cv.get ("a"));
        c.modB = modIndex (cv.get ("b"));
        if (c.modA < 0 || c.modB < 0) { err = "cable references an unknown module"; return false; }
        const auto& ma = *e.mods[(size_t) c.modA];
        const auto& mb = *e.mods[(size_t) c.modB];
        if (! isInt (cv.get ("ja"), 0, (int) ma.jacks.size() - 1, c.jackA)
            || ! isInt (cv.get ("jb"), 0, (int) mb.jacks.size() - 1, c.jackB))
        { err = "cable references an unknown jack"; return false; }
        // (In-In / Out-Out cables carry nothing here but old sessions may hold them: keep)
        if (c.modA == c.modB && c.jackA == c.jackB) { err = "cable joins a jack to itself"; return false; }
        bool dup = false;
        for (auto& x : p.cables) if (x == c) dup = true;
        if (! dup) p.cables.push_back (c);
    }

    out = std::move (p);
    return true;
}

// Engine-level apply (tests / offline tools; the plugin routes the ctls
// through its APVTS parameters instead). Caller prepares/locks as needed.
inline void applyToEngine (Engine& e, const Patch& p)
{
    size_t i = 0;
    for (auto& m : e.mods)
        for (auto& c : m->ctls)
            e.setTarget (c, i < p.ctls.size() ? p.ctls[i++] : c.def, 1);
    e.cables = p.cables;
    e.rebuild();
}

inline std::vector<float> flatCtls (const Engine& e)
{
    std::vector<float> v;
    for (auto& m : e.mods) for (auto& c : m->ctls) v.push_back (c.v);
    return v;
}

} // namespace pf50::patchfile
