"""The new interface's floating windows (#703): their geometry, saved state and wiring.

Compiles scripts/check/test_newui_window_layout.cpp with the host C++ compiler and runs it: windows
clamped on screen (the UI scale and the window size change under them), snapping to the screen and to
other windows, the saved-state string round trip (UINewWindowState), z order, the pull-up tool grid's
the bottom pin bar's fold (150 ms rest, 300 ms grace, keep, grip, hold) and its auto-hide off state
(always out, no tab, no grip).

Source rules:
  LAYOUT    ssnewuiwindow.cpp moves, resizes, clamps and saves through ssnewuiwindowlayout.h (one
            geometry for the tests and the windows); the tool grid opens through sswin::PullUp.
  KINDS     every window kind registered in ssnewuiwindowkinds.h is defined, names a document in
            ssnewuiwindowdocs.h and a data model the newui-kit check maps to its controller.
  SETTINGS  UINewWindowState persists (Persist 1); UINewWindowsDev is development only (Persist 0,
            off: the maintainer's flag for the native chat; People and Inventory are native without it); UINewToolGridLocked
            exists; UINewAutoHideBars persists and is on by default; the retired UINewDocksDev /
            UINewToolGridCollapsed are gone.
  HEADER    (round 5) a press anywhere in a header band but on a control moves the window
            (sswinhead::isHeaderPress), in the framework and the native windows.
  GRAB      (round 5) a window may go mostly off the screen, its grab strip kept (llgrabstrip.h): the
            panels (clampGrab), the native windows and classic floaters (keepGrabStripOn).
  WIDTH     the pin bar fits its pins (no bound width, which warned 'width: ;' while empty).
  DOCKS     the retired docks (llnewuipanels) are gone.
"""
import os
import re
import shutil
import subprocess
import tempfile

NAME = "newui-windows"
STAGE = "source"
DESCRIPTION = "new interface windows: clamp / snap / saved state / pin bar fold tests; kinds, settings and wiring"
GUARDS = "Windows lost off screen or overlapping after a UI scale change; saved places lost; a window kind without its document."

HEADER = "indra/newview/ssnewuiwindowlayout.h"
TEST = "scripts/check/test_newui_window_layout.cpp"
FRAMEWORK = "indra/newview/ssnewuiwindow.cpp"
KINDS = "indra/newview/ssnewuiwindowkinds.h"
DOCS = "indra/newview/ssnewuiwindowdocs.h"
TOOLS = "indra/newview/ssnewuitools.cpp"
SETTINGS = "indra/newview/app_settings/settings.xml"
NEWVIEW = "indra/newview"


def _read(ctx, rel):
    try:
        with open(ctx.path(rel), encoding="utf-8", errors="replace") as f:
            return f.read()
    except OSError:
        return ""


def _code(text):
    return re.sub(r"//[^\n]*|/\*.*?\*/", "", text, flags=re.S)


def _setting(xml, name):
    m = re.search(r"<key>%s</key>\s*<map>(.*?)</map>" % re.escape(name), xml, flags=re.S)
    if not m:
        return None
    body = m.group(1)
    persist = re.search(r"<key>Persist</key>\s*<integer>(\d)</integer>", body)
    value = re.search(r"<key>Value</key>\s*<(\w+)\s*/?>([^<]*)", body)
    return {"persist": persist.group(1) if persist else None, "value": value.group(2).strip() if value else None}


def source_rules(ctx):
    bad = []
    fw = _code(_read(ctx, FRAMEWORK))
    for fn in ("sswin::clampGrab(", "sswin::clampToScreen(", "sswin::snapMove(", "sswin::snapResize(", "sswin::encode(", "sswin::decode(", "sswin::raise("):
        if fn not in fw:
            bad.append("LAYOUT: %s does not use %s" % (FRAMEWORK, fn))
    # round 5: the header band presses through one test (ssnewuiwindowhead.h), and every window keeps only its
    # grab strip on screen (llgrabstrip.h): the new interface's panels, the native windows and classic floaters
    if "sswinhead::isHeaderPress(" not in fw:
        bad.append("HEADER: %s does not take header presses through sswinhead::isHeaderPress" % FRAMEWORK)
    native = _code(_read(ctx, "indra/newview/ssnativewindows.cpp"))
    if "sswinhead::isHeaderPress(" not in native or "llgrab::keepHeader(" not in native:
        bad.append("HEADER: ssnativewindows.cpp moves by sswinhead::isHeaderPress and keeps its grab strip (llgrab::keepHeader)")
    floater = _code(_read(ctx, "indra/llui/llfloater.cpp"))
    if "llgrab::keepHeader(" not in floater or "keepGrabStripOn(constraint)" not in floater:
        bad.append("GRAB: classic floaters keep their grab strip on screen (LLFloater::keepGrabStripOn, llgrab::keepHeader)")
    if "sswin::PullUp" not in _code(_read(ctx, TOOLS)):
        bad.append("LAYOUT: %s does not open the grid through sswin::PullUp" % TOOLS)

    kinds = _code(_read(ctx, KINDS))
    docs = _read(ctx, DOCS)
    registers = re.findall(r"void (ssNewUIRegister\w+)\(SSNewUIWindows& windows\);\s*\S*\s*(\w+\.cpp)?", _read(ctx, KINDS))
    if not registers:
        bad.append("KINDS: no window kinds declared in %s" % KINDS)
    for fn, _ in registers:
        if fn + "(windows)" not in kinds:
            bad.append("KINDS: %s is declared but ssNewUIRegisterWindows does not call it" % fn)
        defined = None
        for root, _, files in os.walk(ctx.path(NEWVIEW)):
            for f in files:
                if f.endswith(".cpp"):
                    text = _read(ctx, os.path.relpath(os.path.join(root, f), ctx.path(".")))
                    if re.search(r"void %s\(SSNewUIWindows& windows\)\s*\{" % fn, text):
                        defined = text
        if defined is None:
            bad.append("KINDS: %s is defined nowhere" % fn)
            continue
        # (a kind may keep its document in its own docs header, e.g. Profile's ssnewuiprofiledocs.h)
        own = "".join(_read(ctx, NEWVIEW + "/" + h) for h in re.findall(r'#include "(ssnewui\w*docs\.h)"', defined))
        for doc in re.findall(r"SSNewUIWindowDocs::(k\w+Rml)", defined):
            if not re.search(r"%s = R\"rml\(" % doc, docs):
                bad.append("KINDS: %s uses %s, which is not in %s" % (fn, doc, DOCS))
        for model in re.findall(r'const char\* model\(\) const override \{ return "(\w+)"; \}', defined):
            if not re.search(r'data-model="%s"' % model, docs + own):
                bad.append("KINDS: model %r has no document with data-model=\"%s\"" % (model, model))

    xml = _read(ctx, SETTINGS)
    state = _setting(xml, "UINewWindowState")
    if not state or state["persist"] != "1":
        bad.append("SETTINGS: UINewWindowState must exist with Persist 1 (windows keep their places)")
    dev = _setting(xml, "UINewWindowsDev")
    if not dev or dev["persist"] != "0" or dev["value"] != "0":
        bad.append("SETTINGS: UINewWindowsDev must exist, Persist 0, off (the maintainer's flag for the native chat)")
    if not _setting(xml, "UINewToolGridLocked"):
        bad.append("SETTINGS: UINewToolGridLocked is missing (the pull-up grid's lock)")
    autohide = _setting(xml, "UINewAutoHideBars")
    if not autohide or autohide["persist"] != "1" or autohide["value"] != "1":
        bad.append("SETTINGS: UINewAutoHideBars must exist, Persist 1, on (the pull-up grid as before)")
    for gone in ("UINewDocksDev", "UINewToolGridCollapsed"):
        if _setting(xml, gone):
            bad.append("SETTINGS: %s was retired; remove it" % gone)

    docs = _read(ctx, "indra/newview/ssnewuidocs.h")
    tools_doc = docs[docs.find("kToolsRml"):]
    if "data-style-width" in tools_doc[:tools_doc.find(')rml"')]:
        bad.append("WIDTH: the pin bar fits its pins; a bound width warns 'width: ;' while empty")

    for f in ("llnewuipanels.cpp", "llnewuipanels.h"):
        if os.path.exists(ctx.path(os.path.join(NEWVIEW, f))):
            bad.append("DOCKS: %s was retired with the docks; remove it" % f)
    # Leaving a field ends as a click elsewhere does (in-game: Esc in the chat line left its box outlined):
    # RmlUi's Blur gives the focus to the field's parent and :focus marks the whole chain, so a .field box
    # round the input kept its ring. Fields are left through ssnewui::leaveField (ssnewuifieldfocus.h).
    for rel in ("ssnewui.cpp", "ssnewuiwindow.cpp", "ssnewuiplace.cpp", "ssnewuiinventory.cpp", "ssnewuiprofile.cpp",
                "ssnewuiconfirm.cpp", "ssnewuistatuspopover.cpp"):
        if "->Blur()" in _code(_read(ctx, NEWVIEW + "/" + rel)):
            bad.append("FOCUS: %s/%s blurs a field (->Blur()); leave it with ssnewui::leaveField so its box loses :focus" % (NEWVIEW, rel))
    return bad


def navigation_fixture(ctx, cxx, directory):
    source = _read(ctx, "indra/newview/ssnewui.cpp")
    functions = []
    for signature in ("void runNavigationChoice(size_t index)", "bool navigationKey(KEY key)"):
        start = source.find(signature + "\n{")
        if start < 0:
            return "missing native navigation function: " + signature
        opening = source.find("{", start)
        depth = 1
        end = opening + 1
        while depth and end < len(source):
            depth += (source[end] == "{") - (source[end] == "}")
            end += 1
        if depth:
            return "unterminated native navigation function"
        functions.append(source[start:end])
    chat_source = _read(ctx, "indra/newview/ssnewuichat.cpp")
    signature = "void sessionIDUpdated(const LLUUID& old_session_id, const LLUUID& new_session_id) override"
    start = chat_source.find(signature)
    if start < 0:
        return "missing native session rebind observer"
    opening = chat_source.find("{", start)
    depth, end = 1, opening + 1
    while depth and end < len(chat_source):
        depth += (chat_source[end] == "{") - (chat_source[end] == "}")
        end += 1
    if depth:
        return "unterminated native session rebind observer"
    rekey = chat_source[start:end]
    fixture = r"""
#include <vector>
#include <functional>
#include <cstdio>
#include <cstdint>
#include <string>
using KEY=int;
constexpr KEY KEY_ESCAPE=1,KEY_RETURN=2,KEY_UP=3,KEY_DOWN=4;
struct Model { void DirtyVariable(const char*) {} };
struct State { bool navOpen=true; int navSelected=-1,navMode=3;
    std::vector<std::function<void()>> navActions; std::vector<int> navEnabled; Model barModel; };
State* gState=nullptr;
int executed=0;
bool closedBeforeAction=false;
void closeNavigation() { gState->navOpen=false; gState->navActions.clear(); }
void markChanged() {}
// FUNCTIONS
using LLUUID=int;
struct SessionObserver { virtual void sessionIDUpdated(const LLUUID&,const LLUUID&)=0; };
struct SessionBinding:SessionObserver
{
    struct Conv { LLUUID session; };
    std::vector<Conv> mConvs;
    std::vector<std::pair<LLUUID,std::string>> mQueued;
    uint64_t mRevision=4;
    bool mForce=false,mMessagesPending=false;
    struct Drafts { LLUUID from{}, to{}; void rename(const LLUUID& a,const LLUUID& b){from=a;to=b;} } mDrafts; // (a draft follows its conversation)
    // SESSION_REKEY
};
#define CHECK(x) do { if(!(x)) { std::printf("FAIL line %d: %s\n",__LINE__,#x); return 1; } } while(0)
int main()
{
    State state;
    const auto reset=[&] { state=State{};gState=&state;executed=0;closedBeforeAction=false; };
    const auto action=[] { ++executed;closedBeforeAction=!gState->navOpen; };
    CHECK(!navigationKey(KEY_ESCAPE));
    reset(); CHECK(!navigationKey(90)); CHECK(state.navOpen);
    CHECK(navigationKey(KEY_ESCAPE)); CHECK(!state.navOpen && !executed);
    // (task 22: the place's address left this list for the place field; Enter with no row chosen in the
    // upload list takes nothing and keeps it open)
    reset(); CHECK(navigationKey(KEY_RETURN)); CHECK(!executed && state.navOpen);
    reset(); state.navMode=3;state.navActions={action,action,action};state.navEnabled={0,1,0};
    CHECK(navigationKey(KEY_DOWN));CHECK(state.navSelected==1);
    CHECK(navigationKey(KEY_UP));CHECK(state.navSelected==1);
    CHECK(navigationKey(KEY_RETURN));CHECK(executed==1 && closedBeforeAction);
    reset();state.navActions={action,action};state.navEnabled={0,0};
    CHECK(navigationKey(KEY_DOWN));CHECK(state.navSelected==-1 && !executed && state.navOpen);
    runNavigationChoice(100);CHECK(!executed && state.navOpen);
    runNavigationChoice(0);CHECK(!executed && state.navOpen);
    SessionBinding binding;
    binding.mConvs={{10},{20}}; binding.mQueued={{10,"Synthetic queued line"},{20,"Other queued line"}};
    binding.sessionIDUpdated(10,40);
    CHECK(binding.mConvs[0].session==40 && binding.mConvs[1].session==20);
    CHECK(binding.mQueued[0].first==40 && binding.mQueued[0].second=="Synthetic queued line" && binding.mQueued[1].first==20);
    CHECK(binding.mForce && binding.mMessagesPending && binding.mRevision==~uint64_t(0));
    CHECK(binding.mDrafts.from==10 && binding.mDrafts.to==40);
    binding.mForce=binding.mMessagesPending=false;
    binding.sessionIDUpdated(99,50);
    CHECK(!binding.mForce && !binding.mMessagesPending && binding.mQueued.size()==2);
    return 0;
}
""".replace("// FUNCTIONS", "\n".join(functions)).replace("// SESSION_REKEY", rekey)
    src, exe = os.path.join(directory, "navigation.cpp"), os.path.join(directory, "navigation")
    with open(src, "w", encoding="utf-8") as stream:
        stream.write(fixture)
    built = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", src, "-o", exe], capture_output=True, text=True)
    if built.returncode:
        return built.stdout + built.stderr
    ran = subprocess.run([exe], capture_output=True, text=True)
    return ran.stdout + ran.stderr if ran.returncode else ""


def run(ctx, result):
    if not os.path.exists(ctx.path(HEADER)):
        result.fail("%s is missing" % HEADER)
        return
    cxx = os.environ.get("CXX") or shutil.which("c++") or shutil.which("clang++")
    tested = False
    if not cxx:
        result.warn("no C++ compiler: window layout tests not run")
    else:
        with tempfile.TemporaryDirectory() as tmp:
            exe = os.path.join(tmp, "test_newui_window_layout")
            c = subprocess.run([cxx, "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-I" + ctx.path("indra/newview"),
                                ctx.path(TEST), "-o", exe], capture_output=True, text=True)
            if c.returncode:
                result.fail("compile failed:\n" + c.stdout + c.stderr)
                return
            r = subprocess.run([exe], capture_output=True, text=True)
            if r.returncode:
                result.fail(r.stdout + r.stderr)
                return
            tested = True
    if cxx:
        with tempfile.TemporaryDirectory() as tmp:
            failure = navigation_fixture(ctx, cxx, tmp)
        if failure:
            result.fail("actual navigation handler regression:\n" + failure)
            return
    bad = source_rules(ctx)
    for b in bad:
        result.fail(b)
    if not bad:
        result.summary = ("geometry + actual navigation/session tests pass; " if tested else "") + "kinds, documents, settings and wiring consistent"
