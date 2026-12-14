// Memory hold-back registry model + Settings words (llholdbackmodel.h, ssnewuiholds.h). CPU only.
#include "ssnewuiholds.h"
#include "ssnewuiprefscatalog.h"
#include <cstdio>
#include <cstdlib>
#include <iostream>
namespace
{
int failures = 0;
void expect(bool ok, const char* what)
{
    if (!ok)
    {
        std::cerr << "FAIL: " << what << "\n";
        ++failures;
    }
}
llholdback::Entry entry(const char* id, const char* feature, const char* setting, const char* effective, bool off,
                        llholdback::Reason reason = llholdback::Reason::Vram)
{
    llholdback::Entry e;
    e.id = id;
    e.feature = feature;
    e.settings = {setting};
    e.effective = effective;
    e.restore = "retrying every 30 s";
    e.off = off;
    e.reason = reason;
    return e;
}
size_t indexOf(const char* binding)
{
    for (size_t i = 0; i < std::size(ssprefs::kPlacements); ++i)
        if (!ssprefs::kPlacements[i].hidden && std::string_view(ssprefs::kPlacements[i].binding) == binding &&
            std::string_view(ssprefs::kPlacements[i].area) == "Graphics")
            return i;
    return ~size_t(0);
}
} // namespace
int main()
{
    using llholdback::Model;
    // ---- empty: no-op ----
    {
        Model m;
        expect(m.empty() && m.visible(0).empty(), "empty model shows nothing");
        expect(!m.clear("gi", 1) && m.generation() == 0, "clearing an unknown id is a no-op");
        expect(!m.clearPrefix("vram.", 1) && m.generation() == 0, "clearing a prefix with nothing held is a no-op");
        expect(!m.prune(100) && m.generation() == 0, "pruning nothing is a no-op");
        std::vector<ssprefs::State> states(std::size(ssprefs::kPlacements));
        ssholds::apply(ssprefs::kPlacements, states, {});
        bool none = true;
        for (const auto& s : states) none = none && s.held.empty();
        expect(none, "no hold-back: no note on any setting");
        expect(ssholds::banner(ssprefs::kPlacements, states.size(), {}).empty(), "no hold-back: no banner markup");
        expect(!ssholds::perfView({}, 0, {}).show, "no hold-back: Performance alert hidden");
    }
    // ---- add / change / remove ----
    {
        Model m;
        expect(m.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 10), "set adds");
        expect(!m.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 11), "same state again changes nothing");
        const auto g = m.generation();
        expect(m.set(entry("gi", "Global illumination", "RenderVKGI", "", true, llholdback::Reason::Allocation), 12), "a new reason is a change");
        expect(m.generation() > g, "a change bumps the generation");
        expect(m.visible(12).size() == 1 && m.visible(12)[0].since == 10, "a change keeps the original start");
        expect(m.clear("gi", 20), "clear releases");
        auto v = m.visible(21);
        expect(v.size() == 1 && v[0].released(), "released past the minimum display: shown as restoring");
        expect(m.visible(20 + Model::kLingerSecs + 0.01).empty(), "gone after the linger");
        expect(m.prune(30) && m.empty(), "prune drops it");
    }
    // ---- minimum display time / no flicker ----
    {
        Model m;
        m.set(entry("vq.gi", "Global illumination (ray queue)", "RenderVKGI", "", true), 100);
        m.clear("vq.gi", 100.5);   // restored half a second later
        auto v = m.visible(101);
        expect(v.size() == 1 && !v[0].released(), "inside the minimum display time it still reads as held");
        expect(!m.visible(100 + Model::kMinShowSecs - 0.01).empty(), "visible for at least the minimum time");
        expect(m.visible(100 + Model::kMinShowSecs + 0.01).empty(), "and not longer when released early (linger ended)");
        // set / clear / set inside the window: one steady note with the first start time
        Model f;
        f.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 0);
        f.clear("gi", 1);
        f.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 2);
        v = f.visible(3);
        expect(v.size() == 1 && !v[0].released() && v[0].since == 0, "set/clear/set: never flips to restoring, keeps its start");
        const std::string first = ssholds::note(v[0]);
        f.clear("gi", 3.5);
        expect(ssholds::note(f.visible(4)[0]) == first, "set/clear/set/clear inside the window: the note text is unchanged");
        expect(!f.visible(5.5).empty() && f.visible(5.5)[0].released(), "after the minimum: restoring");
        expect(f.visible(3.5 + Model::kLingerSecs + 0.01).empty(), "then gone");
    }
    // ---- held again long after a restore, never pruned in between (Settings closed) ----
    {
        Model m;
        m.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 0);
        m.clear("gi", 10);
        m.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 600);
        const auto v = m.visible(601);
        expect(v.size() == 1 && v[0].since == 600 && !v[0].released(), "a hold-back after its note expired starts afresh");
    }
    // ---- prefix ----
    {
        Model m;
        m.set(entry("vram.probes", "Reflection probes", "RenderReflectionProbeResolution", "1/2 resolution", false), 0);
        m.set(entry("vram.mirrors", "Mirrors", "RenderMirrors", "", true), 0);
        m.set(entry("gi", "Global illumination", "RenderVKGI", "", true), 0);
        expect(m.clearPrefix("vram.", 10), "prefix clear");
        size_t held = 0;
        for (const auto& e : m.visible(11)) held += e.released() ? 0 : 1;
        expect(held == 1, "only the prefix was released");
        expect(!m.visible(11).front().released(), "held entries sort before restoring ones");
    }
    // ---- Settings words, notes, banner ----
    {
        std::vector<llholdback::Entry> entries = {entry("gi", "Global illumination", "RenderVKGI", "", true),
                                                  entry("gi.scale", "GI resolution", "RenderVKGIScale", "1/2 resolution", false)};
        entries[1].since = 5;
        expect(ssholds::headline(entries) == "Saving video memory: 2 features are running reduced", "headline (VRAM, two)");
        expect(ssholds::note(entries[0]) == "Held off for now: low video memory", "held-off note");
        expect(ssholds::note(entries[1]) == "Reduced to 1/2 resolution for now (video memory)", "reduced note");
        std::vector<ssprefs::State> states(std::size(ssprefs::kPlacements));
        ssholds::apply(ssprefs::kPlacements, states, entries);
        const size_t gi = indexOf("RenderVKGI"), scale = indexOf("RenderVKGIScale"), drawDistance = indexOf("RenderFarClip");
        expect(gi < states.size() && states[gi].heldOff && states[gi].held == ssholds::note(entries[0]), "GI row carries its note");
        expect(scale < states.size() && !states[scale].heldOff && !states[scale].held.empty(), "GI scale row carries its note");
        expect(drawDistance < states.size() && states[drawDistance].held.empty(), "an unrelated setting has no note");
        const std::string banner = ssholds::banner(ssprefs::kPlacements, states.size(), entries);
        expect(banner.find("result(" + std::to_string(gi) + ")") != std::string::npos, "the banner opens the held setting");
        expect(banner.find("Saving video memory") != std::string::npos, "the banner names the reason");
        std::vector<llholdback::Entry> ram = {entry("ram.governor", "Loading and texture detail", "SlipstreamTextureMemoryMode",
                                                    "slower loading", false, llholdback::Reason::Ram)};
        expect(ssholds::headline(ram) == "Saving system memory: 1 feature is running reduced", "headline (RAM, one)");
        const auto view = ssholds::perfView(entries, 125, {});
        expect(view.show && view.rows.size() == 2 && view.rows[1].duration == "for 2 min", "Performance rows with their duration");
    }
    // ---- budget line ----
    {
        const double gb = 1024. * 1024. * 1024.;
        ssholds::Budget b;
        b.heap = 24 * gb;
        b.osBudget = 12.1 * gb;
        b.grantTracksOthers = true;
        expect(ssholds::budgetLine(b).find("Other applications") != std::string::npos, "a squeezed grant names other applications");
        b.uma = true;
        expect(ssholds::budgetLine(b).find("Other applications") == std::string::npos, "not on UMA");
        b.uma = false;
        b.grantTracksOthers = false;
        expect(ssholds::budgetLine(b).find("Other applications") == std::string::npos, "not where the grant ignores others");
        b.grantTracksOthers = true;
        b.userCap = 8 * gb;
        expect(ssholds::budgetLine(b).find("Maximum video memory") != std::string::npos, "the user's cap is named");
        b.userCap = 0;
        b.peers = 1;
        expect(ssholds::budgetLine(b).find("Slipstream viewer") != std::string::npos, "other viewers are named");
        b.peers = 0;
        b.osBudget = 23.5 * gb;
        expect(ssholds::budgetLine(b).find("Other applications") == std::string::npos, "a full grant blames nobody");
    }
    if (failures)
        return 1;
    std::cout << "Hold-backs CPU PASS: add/change/remove, prefix, no-op when empty, " << Model::kMinShowSecs
              << " s minimum display + " << Model::kLingerSecs << " s linger without flicker, notes, banner, budget line\n";
    return 0;
}
