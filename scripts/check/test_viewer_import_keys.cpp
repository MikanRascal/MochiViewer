// Fixture for the viewer importer's key_bindings.xml core (#1609, #1622, #1659, #1697): the
// mode table covers every mode, a written file has each mode block once and keeps what it does
// not interpret, a file damaged by an earlier import is read and repaired, and malformed input
// is refused without crashing. Built and run by scripts/check/checks/viewer_import_keys.py,
// which passes the shipped key_bindings.xml as argv[1].
#include "slviewerimportkeys.h"

#include <fstream>
#include <iostream>
#include <sstream>

using namespace slimport;

static int g_failed = 0;
#define CHECK(cond) do { if (!(cond)) { ++g_failed; std::cerr << __LINE__ << ": CHECK failed: " #cond "\n"; } } while (0)

static std::string slurp(const char* path)
{
    std::ifstream in(path, std::ios::binary);
    std::stringstream ss;
    ss << in.rdbuf();
    return ss.str();
}

static size_t count(const std::string& hay, const std::string& needle)
{
    size_t n = 0;
    for (size_t pos = hay.find(needle); pos != std::string::npos; pos = hay.find(needle, pos + needle.size())) ++n;
    return n;
}

static bool sameDoc(const KeyBindingsDoc& a, const KeyBindingsDoc& b)
{
    return a.version == b.version && a.has_version == b.has_version && a.present == b.present
        && a.modes == b.modes && a.kept == b.kept;
}

static void testModeTable()
{
    for (int i = 0; i < KEY_MODE_COUNT; ++i)
    {
        CHECK(keyModeTag(i) != nullptr && keyModeTag(i)[0] != 0);
        CHECK(keyModeLabel(i) != nullptr && keyModeLabel(i)[0] != 0);
        CHECK(keyModeIndex(keyModeTag(i)) == i);
    }
    CHECK(std::string(keyModeTag(KEY_MODE_FLYCAM)) == "flycam");
    for (int bad : { -1, (int)KEY_MODE_COUNT, 1000 })
    {
        CHECK(keyModeTag(bad) != nullptr && std::string(keyModeTag(bad)).empty());
        CHECK(keyModeLabel(bad) != nullptr && std::string(keyModeLabel(bad)).empty());
    }
    // Black Dragon's build mode, an empty mapping: no such mode, and no crash.
    CHECK(keyModeIndex("") == -1);
    CHECK(keyModeIndex("build") == -1);
    CHECK(keyModeIndex("FLYCAM") == -1);
}

static void testShipped(const std::string& text, KeyBindingsDoc& shipped)
{
    std::string error;
    CHECK(parseKeyBindings(text, shipped, &error));
    if (!error.empty()) std::cerr << "shipped key_bindings.xml: " << error << "\n";
    CHECK(shipped.has_version && shipped.version >= 5);
    for (int i = 0; i < KEY_MODE_COUNT; ++i)
    {
        CHECK(shipped.present[i]);
        CHECK(!shipped.modes[i].empty());
    }
    bool flycam_chat = false;
    for (const KeyBindingLine& b : shipped.modes[KEY_MODE_FLYCAM]) flycam_chat |= b.command == "start_chat";
    CHECK(flycam_chat);   // what the import used to lose (and then crash naming the mode)

    const std::string out = writeKeyBindings(shipped);
    for (int i = 0; i < KEY_MODE_COUNT; ++i)
    {
        CHECK(count(out, std::string("<") + keyModeTag(i) + ">") == 1);
        CHECK(count(out, std::string("</") + keyModeTag(i) + ">") == 1);
    }
    KeyBindingsDoc again;
    CHECK(parseKeyBindings(out, again, &error));
    CHECK(sameDoc(shipped, again));
    CHECK(writeKeyBindings(again) == out);
}

// What an import before the fix wrote: the current version, <first_person> twice, no <flycam>.
static const char* DAMAGED =
    "<?xml version=\"1.0\" encoding=\"utf-8\" standalone=\"yes\" ?>\n"
    "<keys xml_version=\"5\">\n"
    "  <first_person>\n"
    "    <binding key=\"W\" mask=\"NONE\" command=\"push_forward\"/>\n"
    "    <binding key=\"ENTER\" mask=\"NONE\" command=\"start_chat\"/>\n"
    "  </first_person>\n"
    "  <third_person>\n"
    "    <binding key=\"W\" mask=\"NONE\" command=\"push_forward\"/>\n"
    "  </third_person>\n"
    "  <sitting>\n"
    "  </sitting>\n"
    "  <edit_avatar>\n"
    "    <binding key=\"LEFT\" mask=\"NONE\" command=\"edit_avatar_spin_clockwise\"/>\n"
    "  </edit_avatar>\n"
    "  <first_person>\n"
    "    <binding key=\"W\" mask=\"NONE\" command=\"push_forward\"/>\n"
    "    <binding key=\"ENTER\" mask=\"NONE\" command=\"start_chat\"/>\n"
    "  </first_person>\n"
    "  <commands>\n"
    "    <binding key=\"K\" mask=\"CTL\" command=\"viewer:World/Mini-Map\"/>\n"
    "  </commands>\n"
    "</keys>\n";

static void testDamaged(const KeyBindingsDoc& shipped)
{
    KeyBindingsDoc doc;
    std::string error;
    CHECK(parseKeyBindings(DAMAGED, doc, &error));
    CHECK(doc.present[KEY_MODE_FIRST_PERSON]);
    CHECK(doc.modes[KEY_MODE_FIRST_PERSON].size() == 2);   // the repeated block adds nothing
    CHECK(doc.present[KEY_MODE_SITTING] && doc.modes[KEY_MODE_SITTING].empty());
    CHECK(!doc.present[KEY_MODE_FLYCAM]);
    CHECK(doc.kept.size() == 1);
    CHECK(addMissingModes(doc, shipped) == 1);
    CHECK(doc.present[KEY_MODE_FLYCAM] && doc.modes[KEY_MODE_FLYCAM] == shipped.modes[KEY_MODE_FLYCAM]);
    CHECK(doc.modes[KEY_MODE_SITTING].empty());   // an empty block is the user's, not missing
    CHECK(addMissingModes(doc, shipped) == 0);

    const std::string out = writeKeyBindings(doc);
    CHECK(count(out, "<first_person>") == 1);
    CHECK(count(out, "<flycam>") == 1);
    CHECK(count(out, "<keys xml_version=\"5\">") == 1);
    CHECK(count(out, "<binding key=\"K\" mask=\"CTL\" command=\"viewer:World/Mini-Map\"/>") == 1);
    KeyBindingsDoc again;
    CHECK(parseKeyBindings(out, again, &error));
    CHECK(sameDoc(doc, again));
}

static void testKeptAndAttributes()
{
    const std::string text =
        "<keys xml_version=\"5\">"
        "<third_person>"
        "<binding key=\"\" mask=\"NONE\" controller=\"BUTTON_A\" command=\"jump\"/>"
        "<binding key=\"Q\" mask=\"ALT\" mouse=\"MMB\" slot=\"2\" note=\"a &quot;b&quot; &amp; &lt;c&gt;\" command=\"cmd &amp; &quot;x&quot;\"/>"
        "<comment>not a binding</comment>"
        "</third_person>"
        "<commands/>"
        "<future_section a=\"1\"><child b=\"2\">text</child><empty/></future_section>"
        "</keys>";
    KeyBindingsDoc doc;
    std::string error;
    CHECK(parseKeyBindings(text, doc, &error));
    CHECK(doc.modes[KEY_MODE_THIRD_PERSON].size() == 2);
    if (doc.modes[KEY_MODE_THIRD_PERSON].size() == 2)
    {
        const KeyBindingLine& pad = doc.modes[KEY_MODE_THIRD_PERSON][0];
        CHECK(pad.controller == "BUTTON_A" && pad.command == "jump" && pad.key.empty());
        const KeyBindingLine& b = doc.modes[KEY_MODE_THIRD_PERSON][1];
        CHECK(b.mouse == "MMB" && b.command == "cmd & \"x\"");
        CHECK(b.other.size() == 2 && b.other[0].first == "slot" && b.other[1].second == "a \"b\" & <c>");
    }
    CHECK(doc.kept.size() == 2);
    if (doc.kept.size() == 2)
    {
        CHECK(doc.kept[0] == "<commands/>");
        CHECK(doc.kept[1] == "<future_section a=\"1\"><child b=\"2\">text</child><empty/></future_section>");
    }
    const std::string out = writeKeyBindings(doc);
    KeyBindingsDoc again;
    CHECK(parseKeyBindings(out, again, &error));
    CHECK(sameDoc(doc, again));
    CHECK(count(out, "controller=\"BUTTON_A\"") == 1);
}

static void testVersions()
{
    KeyBindingsDoc doc;
    CHECK(parseKeyBindings("<keys><sitting/></keys>", doc));
    CHECK(!doc.has_version && doc.present[KEY_MODE_SITTING]);
    CHECK(count(writeKeyBindings(doc), "<keys>\n") == 1);   // a pre-LMB file stays unversioned
    CHECK(parseKeyBindings("<keys xml_version=\"abc\"/>", doc));
    CHECK(!doc.has_version);
    CHECK(parseKeyBindings("<keys xml_version=\"-3\"/>", doc));
    CHECK(!doc.has_version);
    CHECK(parseKeyBindings("\xEF\xBB\xBF<keys xml_version=\"4\"/>", doc));   // UTF-8 BOM
    CHECK(doc.has_version && doc.version == 4);
}

static void testMalformed(const std::string& shipped_text)
{
    const std::string inputs[] = {
        "",
        "not xml at all",
        "<keys>",
        "<keys><first_person><binding key=\"W\"",
        "<llsd><map/></llsd>",
        "<?xml version=\"1.0\"?>",
        "<keys></keys><keys></keys>",
        "<keys><first_person></third_person></keys>",
        shipped_text.substr(0, shipped_text.size() / 2),
        std::string("<keys>\0</keys>", 14),
        std::string(5 * 1024 * 1024, '<'),
    };
    for (const std::string& in : inputs)
    {
        KeyBindingsDoc doc;
        doc.version = 99;
        std::string error;
        CHECK(!parseKeyBindings(in, doc, &error));
        CHECK(!error.empty());
        CHECK(doc.version == 0 && !doc.has_version && doc.kept.empty());
        for (int i = 0; i < KEY_MODE_COUNT; ++i) CHECK(!doc.present[i] && doc.modes[i].empty());
    }
    // Deep nesting inside a kept element is copied, not interpreted.
    std::string deep = "<keys><x>";
    for (int i = 0; i < 2000; ++i) deep += "<y>";
    for (int i = 0; i < 2000; ++i) deep += "</y>";
    deep += "</x></keys>";
    KeyBindingsDoc doc;
    CHECK(parseKeyBindings(deep, doc));
    CHECK(doc.kept.size() == 1);
}

int main(int argc, char** argv)
{
    if (argc < 2)
    {
        std::cerr << "usage: test_viewer_import_keys <app_settings/key_bindings.xml>\n";
        return 2;
    }
    const std::string shipped_text = slurp(argv[1]);
    KeyBindingsDoc shipped;
    testModeTable();
    testShipped(shipped_text, shipped);
    testDamaged(shipped);
    testKeptAndAttributes();
    testVersions();
    testMalformed(shipped_text);
    if (g_failed)
    {
        std::cerr << g_failed << " check(s) failed\n";
        return 1;
    }
    std::cout << "viewer import keys: all checks passed\n";
    return 0;
}
