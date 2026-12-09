/**
 * @file ssnativewindows.cpp
 * @brief Slipstream's native-only windows (#1669): see ssnativewindows.h.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * (LGPL v2.1, see ssnativewindows.h)
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "ssnativewindows.h"

#include "llfloater.h"
#include "llfloaterpopout.h" // #1013 a window out in an OS window of its own
#include "llfloaterreg.h"
#include "llgrabstrip.h"
#include "llfocusmgr.h"
#include "llframetimer.h"
#include "llkeyboard.h"     // gKeyboard: the wheel's modifiers
#include "llmodaldialog.h"
#include "ssnewui.h"
#include "ssnewuikit.h"
#include "ssnewuiwindowhead.h"
#include "ssnewuiwindowwhere.h" // the "where it lives" menu's rows (decision 3)
#include "llrender.h"
#include "ssrmluihost.h"   // ssRmlUiMode, ssRmlUiCursorType, the pop-out contexts
#include "lltooltip.h"
#include "llui.h"
#include "llview.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"  // gMenuHolder
#include "llviewerwindow.h"
#include "llwindow.h"
#include "vkgfx/vk_ui_texture_host.h" // slUIMarkExternalLayer

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/Core.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Input.h>
#include <algorithm>
#include <climits>
#include <cstdlib>
#include <deque>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
constexpr float kEdgeDp = 8.f;   // a window is kept this far inside the area floaters use

class InputView;

struct Entry
{
    SSNativeWindow* w = nullptr;
    std::string     name, title, wstatus;
    bool            open = false, placed = false;
    float           x = 0.f, y = 0.f, width = 0.f, height = 0.f;   // dp (UI units) from the root view's top left
    std::string     applied;                                       // the geometry last written to the document
    U32             raised = 0;                                    // when it last came up (z order among the windows)
    // #1013 out in an operating-system window of its own (decision 3's "Own window"): LLFloaterPopout's native
    // window holds a carrier floater, whose input view takes the pointer and keys there; the document lives in a
    // context of its own (ssrmluihost.h). Its in-viewer place (x .. height) is kept for its return.
    enum class Pop
    {
        None,   // in the viewer
        Want,   // to go out at the next LLFloaterPopout::update (`restore`: as saved from an earlier session)
        Out
    } pop = Pop::None;
    bool                restore = false;
    LLHandle<LLFloater> carrier;
    InputView*          carrierInput = nullptr; // the carrier's child (valid while `carrier` is)
    Rml::Context*       aux  = nullptr;         // the document's context while out (null: not made yet)
    U32                 slot = U32_MAX;         // its pop-out slot (< kRmlUiAuxSlots)
    U32                 theme = 0;              // the theme its document was loaded under, while out
    bool                resetPlace = false;     // "Back to its first place" chosen while out: done on its return
    bool                rectPending = false;    // its rect changed outside the viewer's UI scope: saved at the next sync
    // the "where it lives" menu while it is open (its rows, in the order drawn)
    std::vector<sswhere::Row> menu;
};

struct State
{
    std::deque<Entry>  wins;   // (a deque: the data models bind its members; adding never moves them)
    Rml::Context*      context = nullptr;
    bool               requested = false, changed = false, glass = false, fontsLoaded = false, hooked = false;
    U32                theme = 0;
    float              density = 0.f;
    InputView*         input = nullptr;
    LLView*            mainRoot = nullptr;   // the viewer's root view (LLFloaterPopout's scopes swap LLUI's for a while)
    // the keyboard: the field typing (its window), and Esc's "leave the field as it was" (one field types at a time,
    // in the viewer or in a window out in its own)
    Rml::Element* field = nullptr;
    size_t        fieldWin = 0;
    bool          fieldCancelled = false;
    U32           markedFrame = U32_MAX;
    U32           inputSerial = 0;   // presses, drags, releases and wheel turns on a window
    U32           raiseCounter = 0;
};
State gState;

int rmlModifiers(MASK mask)
{
    int m = 0;
    if (mask & MASK_CONTROL) m |= Rml::Input::KM_CTRL;
    if (mask & MASK_SHIFT) m |= Rml::Input::KM_SHIFT;
    if (mask & MASK_ALT) m |= Rml::Input::KM_ALT;
    return m;
}

bool within(Rml::Element* e, const char* id, Rml::Element* stop)
{
    for (; e && e != stop; e = e->GetParentNode())
        if (e->GetId() == id) return true;
    return false;
}

bool isTextField(Rml::Element* e)
{
    if (!e) return false;
    if (e->GetTagName() == "textarea") return true;
    if (e->GetTagName() != "input") return false;
    const Rml::String type = e->GetAttribute<Rml::String>("type", "text");
    return type == "text" || type == "password";
}

size_t indexOf(const Entry* e)
{
    for (size_t i = 0; i < gState.wins.size(); ++i)
        if (&gState.wins[i] == e) return i;
    return gState.wins.size();
}

Entry* find(const std::string& name)
{
    for (Entry& e : gState.wins)
        if (e.name == name) return &e;
    return nullptr;
}

// The window whose document holds `e` (or null).
Entry* entryOf(const Rml::Element* e)
{
    const Rml::ElementDocument* doc = e ? e->GetOwnerDocument() : nullptr;
    if (!doc) return nullptr;
    for (Entry& w : gState.wins)
        if (w.w->doc && w.w->doc == doc) return &w;
    return nullptr;
}

bool isOut(const Entry& e)
{
    return e.pop == Entry::Pop::Out;
}

// The context its document is (to be) made in.
Rml::Context* contextOf(const Entry& e)
{
    return isOut(e) ? e.aux : gState.context;
}

// Its document changed: the layer it is drawn in is captured again.
void touch(Entry& e)
{
    if (isOut(e)) e.w->repaint = true;
    else gState.changed = true;
}

// Up among the native windows (they are always above the classic floaters).
void raise(Entry* e)
{
    if (!e) return;
    e->raised = ++gState.raiseCounter;
    if (e->w->doc && contextOf(*e)) e->w->doc->PullToFront();
}

// Another native window shows above it (in the viewer: one out in its own window is never above).
bool behind(const Entry& e)
{
    for (const Entry& o : gState.wins)
        if (&o != &e && !isOut(o) && o.w->doc && o.w->doc->IsVisible() && o.raised > e.raised) return true;
    return false;
}

// The hosted documents (SSNativeDocument: Photo Studio's).
std::vector<SSNativeDocument>& hosted()
{
    static std::vector<SSNativeDocument> documents;
    return documents;
}

// A document shows in the main window's layer.
bool anyShown()
{
    for (const Entry& e : gState.wins)
        if (!isOut(e) && e.w->doc && e.w->doc->IsVisible()) return true;
    for (const SSNativeDocument& d : hosted())
        if (d.active && d.active()) return true;
    return false;
}

// The area classic floaters use (below the menu bar, beside the toolbars), dp from the root view's top
// left: left, top, right, bottom.
void screenArea(float& l, float& t, float& r, float& b)
{
    LLView* root = LLUI::getInstance()->getRootView();
    const S32 rootH = root ? root->getRect().getHeight() : 0;
    LLRect area = root ? root->getLocalRect() : LLRect();
    if (gFloaterView && root)
    {
        LLRect snap = gFloaterView->getSnapRect();
        LLRect inRoot;
        gFloaterView->localRectToOtherView(snap, &inRoot, root);
        if (inRoot.getWidth() > 0 && inRoot.getHeight() > 0) area = inRoot;
    }
    l = (float)area.mLeft;
    r = (float)area.mRight;
    t = (float)(rootH - area.mTop);
    b = (float)(rootH - area.mBottom);
}

// At least its minimum size (at most the area floaters use), and anywhere its grab strip stays on that area
// (#703 round 5, llgrabstrip.h: mostly off any edge, its header's height and 48 dp of it kept to drag it back).
void clampToScreen(Entry& e)
{
    float l = 0.f, t = 0.f, r = 0.f, b = 0.f;
    screenArea(l, t, r, b);
    const float aw = std::max(0.f, r - l - 2.f * kEdgeDp), ah = std::max(0.f, b - t - 2.f * kEdgeDp);
    e.width = std::min(std::max(e.width, e.w->minWidth()), std::max(aw, 1.f));
    e.height = std::min(std::max(e.height, e.w->minHeight()), std::max(ah, 1.f));
    float head = 33.f; // the kit's header (10 + 22 dp) and the window's top border, until it is laid out
    if (e.w->doc && gState.context)
    {
        const float d = gState.context->GetDensityIndependentPixelRatio();
        Rml::Element* h = e.w->doc->GetElementById("whead");
        if (d > 0.f && h && h->GetOffsetHeight() > 0.f)
            head = std::clamp((h->GetAbsoluteTop() + h->GetOffsetHeight() - e.w->doc->GetAbsoluteTop()) / d, 1.f, e.height);
    }
    llgrab::keepHeader(e.x, e.y, e.width, e.height, head, llgrab::kGrabDp + llgrab::kHeadButtonsDp, l, t, r, b);
}

std::string rectControl(const Entry& e)
{
    return LLFloaterReg::getRectControlName(e.name);
}

// Its first place: top right of the floater area, at its default size.
void placeDefault(Entry& e)
{
    float l = 0.f, t = 0.f, r = 0.f, b = 0.f;
    screenArea(l, t, r, b);
    e.width = e.w->defaultWidth();
    e.height = e.w->defaultHeight();
    e.x = r - kEdgeDp - e.width;
    e.y = t + kEdgeDp;
}

// The saved rect (the floater's rect control, root view UI units, y up), or the default: top right.
void place(Entry& e)
{
    LLView* root = LLUI::getInstance()->getRootView();
    const S32 rootH = root ? root->getRect().getHeight() : 0;
    LLControlGroup* group = LLFloater::getControlGroup();
    const std::string control = rectControl(e);
    // (declared as the floater registry declares a floater's: a rect loaded from the settings file keeps its value)
    if (group && !group->controlExists(control)) LLFloaterReg::declareRectControl(e.name);
    LLRect saved;
    if (group && group->controlExists(control)) saved = group->getRect(control);
    if (saved.getWidth() > 0 && saved.getHeight() > 0)
    {
        e.x = (float)saved.mLeft;
        e.y = (float)(rootH - saved.mTop);
        e.width = (float)saved.getWidth();
        e.height = (float)saved.getHeight();
    }
    else
        placeDefault(e);
    clampToScreen(e);
    e.placed = true;
}

void saveRect(Entry& e)
{
    LLView* root = LLUI::getInstance()->getRootView();
    LLControlGroup* group = LLFloater::getControlGroup();
    if (!root || !group) return;
    // (inside a pop-out window's UI scope the root is that window's: its height would misplace the saved rect)
    if (root != gState.mainRoot)
    {
        e.rectPending = true;
        return;
    }
    e.rectPending = false;
    const S32 rootH = root->getRect().getHeight();
    const std::string control = rectControl(e);
    if (!group->controlExists(control)) LLFloaterReg::declareRectControl(e.name);
    const S32 left = (S32)ll_round(e.x), top = rootH - (S32)ll_round(e.y);
    group->setRect(control, LLRect(left, top, left + (S32)ll_round(e.width), top - (S32)ll_round(e.height)));
}

// The window's geometry onto its document (only when it changed). Out in its own window, the document fills it.
void apply(Entry& e)
{
    if (!e.w->doc) return;
    const std::string key = isOut(e) ? std::string("out") : llformat("%.1f %.1f %.1f %.1f", e.x, e.y, e.width, e.height);
    if (key == e.applied) return;
    e.applied = key;
    if (isOut(e))
    {
        e.w->doc->SetProperty("left", "0dp");
        e.w->doc->SetProperty("top", "0dp");
        e.w->doc->SetProperty("width", "100%");
        e.w->doc->SetProperty("height", "100%");
    }
    else
    {
        e.w->doc->SetProperty("left", llformat("%.1fdp", e.x));
        e.w->doc->SetProperty("top", llformat("%.1fdp", e.y));
        e.w->doc->SetProperty("width", llformat("%.1fdp", e.width));
        e.w->doc->SetProperty("height", llformat("%.1fdp", e.height));
    }
    touch(e);
}

void markActive(Entry* active)
{
    for (Entry& e : gState.wins)
        if (e.w->doc && e.w->doc->IsClassSet("active") != (&e == active))
        {
            e.w->doc->SetClass("active", &e == active);
            touch(e);
        }
    gState.changed = true;
}

U32 currentTheme()
{
    return SSNewUIKit::themeSetting(SSNewUIKit::themeFromSetting(gSavedSettings.getU32("UIKitTheme")));
}

SSNewUIKit::Tokens tokens(U32 theme)
{
    return SSNewUIKit::tokens(SSNewUIKit::themeFromSetting(theme), true);
}

Rml::ElementDocument* load(Entry& e)
{
    Rml::Context* context = contextOf(e);
    if (!context) return nullptr;
    const U32 theme = currentTheme();
    if (isOut(e)) e.theme = theme;
    else gState.theme = theme;
    const std::string url = std::string("slnative-") + e.name + ".rml";
    Rml::ElementDocument* doc = context->LoadDocumentFromMemory(SSNewUIKit::themed(e.w->rml(), tokens(theme)), url);
    if (doc)
    {
        // (out in its own window: no world behind it to blur, and the OS frames it)
        doc->SetClass("glass", !isOut(e) && gState.glass);
        doc->SetClass("popped", isOut(e));
    }
    return doc;
}

bool create(Entry& e)
{
    SSNativeWindow* w = e.w;
    Rml::Context* context = contextOf(e);
    if (!context) return false;
    if (!gState.fontsLoaded && !SSNewUI::instance().active()) SSNewUIKit::loadFonts();
    gState.fontsLoaded = true;
    try
    {
        Rml::DataModelConstructor m = context->CreateDataModel(w->model());
        if (!m) return false;
        m.Bind("title", &e.title);
        m.Bind("wstatus", &e.wstatus);
        if (!w->bind(m))
        {
            context->RemoveDataModel(w->model());
            return false;
        }
        w->handle = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        context->RemoveDataModel(w->model());
        w->handle = Rml::DataModelHandle();
        return false;
    }
    w->doc = load(e);
    if (!w->doc)
    {
        context->RemoveDataModel(w->model());
        w->handle = Rml::DataModelHandle();
        return false;
    }
    e.applied.clear();
    return true;
}

// The field typing lets go: its window takes the text (Enter, a press elsewhere, focus lost), unless Esc.
void endField(bool blur)
{
    Rml::Element* f = gState.field;
    if (!f) return;
    gState.field = nullptr;
    const bool cancelled = std::exchange(gState.fieldCancelled, false);
    if (gState.fieldWin < gState.wins.size())
    {
        Entry& e = gState.wins[gState.fieldWin];
        SSNativeWindow* w = e.w;
        if (w->doc && f->GetOwnerDocument() == w->doc)
        {
            if (!cancelled) w->fieldDone(f);
            if (blur) f->Blur();
        }
        touch(e);
    }
    gState.changed = true;
}

void markLayer()
{
    const U32 frame = LLFrameTimer::getFrameCount();
    if (gState.markedFrame == frame) return;
    gState.markedFrame = frame;
    gGL.flush();
    slUIMarkExternalLayer();
}

// UIRenderer 0: the RmlUi layer's z slot in the classic draw, where the new interface puts it (before the
// menu holder; while a classic modal dialog is up, before the popup holder that draws it).
bool presentHook(LLView* v)
{
    if (!anyShown() || !gState.context) return false;
    if ((gMenuHolder && v == gMenuHolder) || (LLModalDialog::anyShown() && v->getName() == "popup_holder")) markLayer();
    return false;   // (never takes over an LLView)
}

void hookLayer(bool on)
{
    if (ssRmlUiMode() != 0)
    {
        // (UIRenderer 2 marks it itself; 1: the classic presenter's marks) A mark of ours left from mode 0 goes
        // (#703: the mode changes at login).
        if (LLView::sPresentHook == &presentHook) LLView::sPresentHook = nullptr;
        return;
    }
    if (on && !LLView::sPresentHook)
        LLView::sPresentHook = &presentHook;
    else if (!on && LLView::sPresentHook == &presentHook)
        LLView::sPresentHook = nullptr;
}

// ---- #1013 the "where it lives" menu (decision 3): Float, Own window, Back to its first place ----

// A window can go out in an OS window of its own: the Vulkan interface layer runs (LLFloaterPopout's surfaces
// and the pop-out contexts need it).
bool canPopOut()
{
    return ssRmlUiNativeWindowsUsable();
}

void closeMenu(Entry& e)
{
    if (e.menu.empty()) return;
    e.menu.clear();
    if (e.w->doc)
        if (Rml::Element* m = e.w->doc->GetElementById("wmenu"); m && m->GetParentNode())
            m->GetParentNode()->RemoveChild(m);
    touch(e);
}

// Under its more button, right edges aligned (the kit's showActions place, sswhere::menuAt), in its document.
void openMenu(Entry& e)
{
    Rml::ElementDocument* doc = e.w->doc;
    Rml::Element* button = doc ? doc->GetElementById("wwhere") : nullptr;
    Rml::Context* context = doc ? doc->GetContext() : nullptr;
    const float dp = context ? context->GetDensityIndependentPixelRatio() : 0.f;
    if (!button || dp <= 0.f) return;
    sswhere::Context c;
    c.canOwnWindow = canPopOut();
    c.ownWindow = isOut(e);
    const std::vector<sswhere::Row> rows = sswhere::rows(c);
    std::string rml;
    for (size_t i = 0; i < rows.size(); ++i)
    {
        const sswhere::Row& r = rows[i];
        if (r.lineAbove) rml += "<div class=\"sep\"></div>";
        rml += llformat("<div id=\"wm-%u\" class=\"opt%s\"><div class=\"mk\">", unsigned(i), r.off ? " off" : "");
        if (r.check) rml += std::string("<div class=\"ckb") + (r.on ? " on" : "") + "\"><div class=\"t\"></div></div>";
        rml += std::string("</div><div class=\"label\">") + SSNewUIKit::escapeText(r.label) + "</div></div>";
    }
    constexpr float kWidthDp = 232.f; // (SSNewUIMenus::showActions' width)
    // (positions in the document's padding box: its absolutely placed children's frame)
    const float docLeft = doc->GetAbsoluteLeft() + doc->GetClientLeft(), docTop = doc->GetAbsoluteTop() + doc->GetClientTop();
    const float docW = doc->GetClientWidth() / dp, docH = doc->GetClientHeight() / dp;
    const sswhere::MenuAt at = sswhere::menuAt((button->GetAbsoluteLeft() - docLeft + button->GetOffsetWidth()) / dp,
                                               (button->GetAbsoluteTop() - docTop) / dp,
                                               (button->GetAbsoluteTop() - docTop + button->GetOffsetHeight()) / dp, kWidthDp,
                                               float(rows.size()) * 28.f + 14.f, docW, docH);
    Rml::ElementPtr menu = doc->CreateElement("div");
    if (!menu) return;
    menu->SetId("wmenu");
    menu->SetClassNames("popover menu");
    menu->SetProperty("left", llformat("%.1fdp", at.x));
    menu->SetProperty(at.above ? "bottom" : "top", llformat("%.1fdp", at.above ? docH - at.y : at.y));
    menu->SetProperty("box-sizing", "border-box");   // (its padding and border inside the width: right edges aligned)
    menu->SetProperty("width", llformat("%.0fdp", kWidthDp));
    menu->SetInnerRML(rml);
    doc->AppendChild(std::move(menu));
    e.menu = rows;
    touch(e);
}

void requestWork()
{
    LLFloaterPopout::requestWork();
}

// Out in its own window: back in the viewer (LLFloaterPopout docks its carrier at its next update; the
// document follows in sContentUpdate). OS-close-like: the saved pop-out is dropped.
void requestBack(Entry& e)
{
    if (LLFloater* c = e.carrier.get(); c && LLFloater::sNativeWindowRequest) LLFloater::sNativeWindowRequest(c, false);
    requestWork();
}

void runWhere(Entry& e, sswhere::Choice choice)
{
    switch (choice)
    {
    case sswhere::Choice::OwnWindow:
        if (e.pop == Entry::Pop::None && e.open && canPopOut())
        {
            e.pop = Entry::Pop::Want;
            e.restore = false;
            requestWork();
        }
        break;
    case sswhere::Choice::Float:
        if (isOut(e)) requestBack(e);
        break;
    case sswhere::Choice::ResetPlace:
        if (isOut(e))
        {
            // (its first place is the viewer's: worked out on its return, in the viewer's UI scope)
            e.resetPlace = true;
            requestBack(e);
            break;
        }
        placeDefault(e);
        clampToScreen(e);
        e.placed = true;
        saveRect(e);
        apply(e);
        break;
    default:
        break;
    }
}

// Frontmost in the root view: the pointer over a window's document is the window's, the rest goes on. A window
// out in its own OS window has one of its own, the only child of its carrier floater there (`mOut`): the pointer
// and keys of that window reach it through LLFloaterPopout's dispatch, in that window's UI units.
class InputView final : public LLView
{
public:
    InputView(const LLView::Params& p, Entry* out) : LLView(p), mOut(out) {}

    // The pointer: what one surface (the viewer's layer, or one OS window) last told its context.
    struct Pointer
    {
        S32           lastX = S32_MIN, lastY = S32_MIN, rootH = 0;
        Rml::Element* lastHover = nullptr;
        bool          pressed = false;      // a left press taken by a window: its release too
        bool          otherPressed = false; // a right / middle press taken: its release too
        bool          custom = false;       // the left press a window's own control took (SSNativeWindow::press)
        size_t        customWin = 0;
        enum class Drag
        {
            None,
            Move,
            Resize
        } drag = Drag::None;
        size_t dragWin = 0;
        S32    dragX = 0, dragY = 0;
        float  fromX = 0.f, fromY = 0.f, fromW = 0.f, fromH = 0.f;
    } p;

    Entry* out() const { return mOut; }

    // The context this surface's documents are in, and its framebuffer pixels per UI unit.
    Rml::Context* ctx() const { return mOut ? mOut->aux : gState.context; }
    float density() const
    {
        // (out: inside LLFloaterPopout's scope of that window, whose display scale this is)
        if (mOut) return gViewerWindow ? gViewerWindow->getDisplayScale().mV[VX] : 0.f;
        return gState.density;
    }
    bool shows() const
    {
        if (!mOut) return anyShown();
        const LLFloater* c = mOut->carrier.get();
        return isOut(*mOut) && c && c->isNativePopout() && mOut->w->doc && mOut->w->doc->IsVisible();
    }
    void mark()
    {
        if (mOut) mOut->w->repaint = true;
        else gState.changed = true;
    }

    // The pointer to RmlUi; true when it is over a native window's document (its element under it).
    bool toRml(S32 x, S32 y, MASK mask)
    {
        Rml::Context* c = ctx();
        const float d = density();
        if (!c || d <= 0.f || !shows()) return false;
        // An open classic menu (of this window's root) and, in the viewer, a classic modal dialog are drawn above the layer.
        if (gMenuHolder && gMenuHolder->hasVisibleMenu()) return false;
        if (!mOut && LLModalDialog::anyShown()) return false;
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        if (x != p.lastX || y != p.lastY || rootH != p.rootH)
        {
            p.lastX = x;
            p.lastY = y;
            p.rootH = rootH;
            c->ProcessMouseMove(int((float)x * d), int((float)(rootH - y) * d), rmlModifiers(mask));
        }
        Rml::Element* hover = c->GetHoverElement();
        if (hover != p.lastHover)
        {
            p.lastHover = hover;
            mark();   // :hover styles
        }
        Entry* e = entryOf(hover);
        return e && e->w->doc->IsVisible() && (!mOut || e == mOut);
    }

    // A press on an open "where it lives" menu runs its row; anywhere else closes it. True when taken.
    bool menuPress(Entry* e, Rml::Element* hover)
    {
        // the menus of this surface's other windows close
        for (Entry& o : gState.wins)
            if (&o != e && !o.menu.empty() && (mOut ? &o == mOut : !isOut(o))) closeMenu(o);
        if (!e || e->menu.empty()) return false;
        Rml::ElementDocument* doc = e->w->doc;
        for (Rml::Element* h = hover; h && h != doc; h = h->GetParentNode())
        {
            const Rml::String& id = h->GetId();
            if (id.rfind("wm-", 0) == 0)
            {
                const size_t row = size_t(std::strtoul(id.c_str() + 3, nullptr, 10));
                if (row < e->menu.size() && !e->menu[row].off)
                {
                    const sswhere::Choice choice = e->menu[row].choice;
                    closeMenu(*e);
                    runWhere(*e, choice);
                }
                return true;
            }
            if (id == "wmenu") return true;   // (between its rows)
        }
        closeMenu(*e);
        return within(hover, "wwhere", doc);   // (the more button again: closed, nothing else)
    }

    bool press(S32 x, S32 y, MASK mask)
    {
        State& s = gState;
        if (!toRml(x, y, mask))
        {
            menuPress(nullptr, nullptr);
            return false;
        }
        Rml::Context* c = ctx();
        Rml::Element* hover = c->GetHoverElement();
        Entry* e = entryOf(hover);
        if (!e) return false;
        const size_t index = indexOf(e);
        Rml::ElementDocument* doc = e->w->doc;
        raise(e);
        markActive(e);
        if (menuPress(e, hover))
        {
            p.pressed = true;   // (its release is ours too)
            gFocusMgr.setMouseCapture(this);
            return true;
        }
        if (within(hover, "wclose", doc))
        {
            SSNativeWindows::close(e->name);
            p.pressed = true;   // (its release is ours too)
            gFocusMgr.setMouseCapture(this);
            return true;
        }
        if (within(hover, "wwhere", doc))
        {
            endField(true);
            openMenu(*e);
            p.pressed = true;
            gFocusMgr.setMouseCapture(this);
            return true;
        }
        // (out in its own window, the OS frame moves and resizes it)
        const bool grip = !mOut && within(hover, "wgrip", doc);
        float hx = 0.f, hy = 0.f;
        toPx(x, y, hx, hy);
        // the shared header's band, anything in it but a control (#703 round 5, ssnewuiwindowhead.h)
        if (grip || (!mOut && sswinhead::isHeaderPress(doc, hover, hx, hy)))
        {
            endField(true);
            p.drag = grip ? Pointer::Drag::Resize : Pointer::Drag::Move;
            p.dragWin = index;
            p.dragX = x;
            p.dragY = y;
            p.fromX = e->x;
            p.fromY = e->y;
            p.fromW = e->width;
            p.fromH = e->height;
            p.pressed = true;
            gFocusMgr.setMouseCapture(this);
            return true;
        }
        {
            float px = 0.f, py = 0.f;
            toPx(x, y, px, py);
            if (e->w->press(hover, px, py, mask))
            {
                endField(true);
                ++s.inputSerial;
                p.custom = true;
                p.customWin = index;
                p.pressed = true;
                gFocusMgr.setMouseCapture(this);
                mark();
                return true;
            }
        }
        ++s.inputSerial;
        c->ProcessMouseButtonDown(0, rmlModifiers(mask));
        Rml::Element* now = c->GetFocusElement();
        // A press elsewhere ends the field typing (its window takes the text); a field pressed types.
        if (s.field && now != s.field) endField(false);
        if (isTextField(now) && entryOf(now))
        {
            // (the keyboard first: another surface's view letting it go ends its own field, not this one)
            if (gFocusMgr.getKeyboardFocus() != this) gFocusMgr.setKeyboardFocus(this);
            s.field = now;
            s.fieldWin = indexOf(entryOf(now));
            applyTextInput();
        }
        else if (gFocusMgr.getKeyboardFocus() == this)
            gFocusMgr.setKeyboardFocus(nullptr);
        p.pressed = true;
        gFocusMgr.setMouseCapture(this);   // (a slider dragged off the window still follows; the release is ours)
        mark();
        return true;
    }

    bool handleMouseDown(S32 x, S32 y, MASK mask) override
    {
        if (press(x, y, mask)) return true;
        // the world or a classic view: no native window is the active one
        bool any = false;
        for (Entry& e : gState.wins)
            any |= e.w->doc && e.w->doc->IsClassSet("active");
        if (any) markActive(nullptr);
        return false;
    }
    bool handleDoubleClick(S32 x, S32 y, MASK mask) override { return press(x, y, mask); }
    bool handleMouseUp(S32 x, S32 y, MASK mask) override
    {
        State& s = gState;
        if (!p.pressed) return false;
        p.pressed = false;
        if (p.custom)
        {
            p.custom = false;
            float px = 0.f, py = 0.f;
            toPx(x, y, px, py);
            ++s.inputSerial;
            if (p.customWin < s.wins.size()) s.wins[p.customWin].w->release(px, py, mask);
        }
        else if (p.drag != Pointer::Drag::None)
        {
            follow(x, y);
            if (p.dragWin < s.wins.size()) saveRect(s.wins[p.dragWin]);
            p.drag = Pointer::Drag::None;
        }
        else if (Rml::Context* c = ctx())
        {
            toRml(x, y, mask);
            ++s.inputSerial;
            c->ProcessMouseButtonUp(0, rmlModifiers(mask));
        }
        if (hasMouseCapture()) gFocusMgr.setMouseCapture(nullptr);
        mark();
        return true;
    }
    // Right and middle presses over a window: nothing (no world menu through it); their release too.
    bool other(S32 x, S32 y, MASK mask, bool down)
    {
        if (down)
        {
            p.otherPressed = toRml(x, y, mask);
            return p.otherPressed;
        }
        return std::exchange(p.otherPressed, false);
    }
    bool handleRightMouseDown(S32 x, S32 y, MASK mask) override { return other(x, y, mask, true); }
    bool handleRightMouseUp(S32 x, S32 y, MASK mask) override { return other(x, y, mask, false); }
    bool handleMiddleMouseDown(S32 x, S32 y, MASK mask) override { return other(x, y, mask, true); }
    bool handleMiddleMouseUp(S32 x, S32 y, MASK mask) override { return other(x, y, mask, false); }

    // A move or resize follows the pointer (kept on the screen).
    void follow(S32 x, S32 y)
    {
        State& s = gState;
        if (p.drag == Pointer::Drag::None || p.dragWin >= s.wins.size()) return;
        Entry& e = s.wins[p.dragWin];
        const float dx = (float)(x - p.dragX), dy = (float)(p.dragY - y);   // dp, y down
        if (p.drag == Pointer::Drag::Move)
        {
            e.x = p.fromX + dx;
            e.y = p.fromY + dy;
        }
        else
        {
            e.width = p.fromW + dx;
            e.height = p.fromH + dy;
        }
        clampToScreen(e);
        apply(e);
    }

    // A view point (UI units, bottom left) in window pixels (RmlUi's, top left).
    void toPx(S32 x, S32 y, float& px, float& py) const
    {
        const S32 rootH = LLUI::getInstance()->getRootView()->getRect().getHeight();
        const float d = density();
        px = (float)x * d;
        py = (float)(rootH - y) * d;
    }
    bool handleHover(S32 x, S32 y, MASK mask) override
    {
        State& s = gState;
        if (p.custom && p.pressed && p.customWin < s.wins.size())
        {
            float px = 0.f, py = 0.f;
            toPx(x, y, px, py);
            ++s.inputSerial;
            s.wins[p.customWin].w->drag(px, py, mask);
            getWindow()->setCursor(UI_CURSOR_ARROW);
            return true;
        }
        if (p.drag != Pointer::Drag::None)
        {
            follow(x, y);
            getWindow()->setCursor(p.drag == Pointer::Drag::Move ? UI_CURSOR_SIZEALL : UI_CURSOR_SIZENWSE);
            return true;
        }
        const bool over = toRml(x, y, mask);
        if (p.pressed)
        {
            ++s.inputSerial;    // (a slider dragged)
            mark();             // (it moves under the pointer)
        }
        if (over || p.pressed)
        {
            getWindow()->setCursor(ssRmlUiCursorType());   // the cursor its RCSS asks for (the I-beam over a field)
            return true;
        }
        return false;
    }
    bool handleScrollWheel(S32 x, S32 y, S32 clicks) override
    {
        const MASK mask = gKeyboard ? gKeyboard->currentMask(false) : MASK_NONE;
        if (!toRml(x, y, mask)) return false;
        ++gState.inputSerial;
        Rml::Context* c = ctx();
        Rml::Element* hover = c->GetHoverElement();
        if (Entry* e = entryOf(hover); e && e->w->wheel(hover, clicks, mask))
        {
            mark();
            return true;
        }
        c->ProcessMouseWheel(float(clicks), 0);
        mark();
        return true;
    }
    bool handleToolTip(S32 x, S32 y, MASK mask) override
    {
        if (p.drag != Pointer::Drag::None) return true;
        if (!toRml(x, y, mask)) return false;
        // (out in its own window: its tooltip view is not drawn by the document's recorder; none rather than a stale one)
        if (mOut) return true;
        for (Rml::Element* e = ctx()->GetHoverElement(); e; e = e->GetParentNode())
        {
            const Rml::String text = e->GetAttribute<Rml::String>("title", "");
            if (!text.empty())
            {
                LLToolTipMgr::instance().show(text);
                return true;
            }
        }
        return true;   // (no world or classic tooltip through a window)
    }
    void onMouseCaptureLost() override
    {
        State& s = gState;
        if (p.drag != Pointer::Drag::None && p.dragWin < s.wins.size()) saveRect(s.wins[p.dragWin]);
        p.drag = Pointer::Drag::None;
        if (p.custom)
        {
            p.custom = false;
            p.pressed = false;
            if (p.customWin < s.wins.size()) s.wins[p.customWin].w->captureLost();
        }
        if (p.pressed)
            if (Rml::Context* c = ctx()) c->ProcessMouseButtonUp(0, 0);
        p.pressed = false;
    }
    // A window's document went (hidden, closed, out, back): this surface's pointer forgets it.
    void forget(Entry& e)
    {
        const size_t index = indexOf(&e);
        if (p.drag != Pointer::Drag::None && p.dragWin == index) p.drag = Pointer::Drag::None;
        if (p.custom && p.customWin == index)
        {
            p.custom = false;
            e.w->captureLost();
        }
        p.lastHover = nullptr;
    }
    void reset()
    {
        p = Pointer();
    }

    // ---- the keyboard: only while a window's text field types ----
    bool handleKeyHere(KEY key, MASK mask) override
    {
        State& s = gState;
        Rml::Element* f = s.field;
        Rml::Context* fc = f ? f->GetContext() : nullptr;
        if (!f || !fc || s.fieldWin >= s.wins.size()) return false;
        Entry& e = s.wins[s.fieldWin];
        SSNativeWindow* w = e.w;
        if (w->fieldKey(f, key, mask)) { touch(e); return true; }
        if (key == KEY_RETURN)
        {
            gFocusMgr.setKeyboardFocus(nullptr);   // (onFocusLost: the window takes the text)
            return true;
        }
        if (key == KEY_ESCAPE)
        {
            s.fieldCancelled = true;               // left as it was: the window shows its value again
            gFocusMgr.setKeyboardFocus(nullptr);
            return true;
        }
        Rml::Input::KeyIdentifier ki = Rml::Input::KI_UNKNOWN;
        switch (key)
        {
            case KEY_BACKSPACE: ki = Rml::Input::KI_BACK; break;
            case KEY_DELETE: ki = Rml::Input::KI_DELETE; break;
            case KEY_LEFT: ki = Rml::Input::KI_LEFT; break;
            case KEY_RIGHT: ki = Rml::Input::KI_RIGHT; break;
            case KEY_HOME: ki = Rml::Input::KI_HOME; break;
            case KEY_END: ki = Rml::Input::KI_END; break;
            default: break;
        }
        // The standard editing keys: select all, copy, cut, paste (the viewer's clipboard, ssrmluihost.cpp).
        static const std::pair<KEY, Rml::Input::KeyIdentifier> kEditKeys[] = {
            { 'A', Rml::Input::KI_A }, { 'C', Rml::Input::KI_C }, { 'X', Rml::Input::KI_X }, { 'V', Rml::Input::KI_V } };
        if (ki == Rml::Input::KI_UNKNOWN && (mask & MASK_CONTROL))
        {
            for (const auto& [letter, id] : kEditKeys)
                if (key == letter) ki = id;
            if (ki == Rml::Input::KI_UNKNOWN) return false;   // (another Ctrl shortcut: the viewer's)
        }
        if (ki != Rml::Input::KI_UNKNOWN) fc->ProcessKeyDown(ki, rmlModifiers(mask));
        touch(e);
        // The field's keys and the typing keys are the field's (no walking while typing); Alt and function
        // keys go on to the viewer's shortcuts.
        const bool typingKey = key >= 0x20 && key < 0x7f && !(mask & (MASK_CONTROL | MASK_ALT));
        return ki != Rml::Input::KI_UNKNOWN || typingKey;
    }
    bool handleUnicodeCharHere(llwchar uni_char) override
    {
        State& s = gState;
        Rml::Context* fc = s.field ? s.field->GetContext() : nullptr;
        if (!fc || uni_char < 0x20) return false;
        fc->ProcessTextInput(static_cast<Rml::Character>(uni_char));
        if (s.fieldWin < s.wins.size()) touch(s.wins[s.fieldWin]);
        return true;
    }
    // The window's text input for the field: password text input (characters arrive, no input method
    // composes, learns or suggests) for an <input type="password">, plain text input otherwise.
    void applyTextInput()
    {
        if (gFocusMgr.getKeyboardFocus() != this || !getWindow()) return;
        Rml::Element* f = gState.field;
        const bool password = f && f->GetTagName() == "input" && f->GetAttribute<Rml::String>("type", "text") == "password";
        getWindow()->setTextInputMode(nullptr, password ? LLWindow::ETextInputMode::Password : LLWindow::ETextInputMode::Text);
    }
    void onFocusReceived() override
    {
        applyTextInput();   // (a press sets the field after the keyboard: applied again there)
        LLView::onFocusReceived();
    }
    void onFocusLost() override
    {
        getWindow()->allowLanguageTextInput(nullptr, false);
        endField(true);
        LLView::onFocusLost();
    }

private:
    Entry* mOut = nullptr;
};

// The surfaces' input views: the viewer's, and each window's out in its own.
template <typename F> void eachInput(F&& f)
{
    if (gState.input) f(*gState.input);
    for (Entry& e : gState.wins)
        if (e.carrierInput && !e.carrier.isDead()) f(*e.carrierInput);
}

void ensureInput()
{
    State& s = gState;
    if (s.input) return;
    LLView* root = LLUI::getInstance()->getRootView();
    if (!root) return;
    s.mainRoot = root;
    LLView::Params p;
    p.name = "sl_native_windows_input";
    p.rect = root->getLocalRect();
    p.follows.flags = FOLLOWS_ALL;
    p.mouse_opaque = false;
    s.input = new (std::nothrow) InputView(p, nullptr);
    if (s.input) root->addChild(s.input);   // front: first to see the pointer
}

// The keyboard focus is one of the surfaces' input views.
bool inputHasKeyboard()
{
    bool has = false;
    eachInput([&](InputView& v) { has |= gFocusMgr.getKeyboardFocus() == &v; });
    return has;
}

void hide(Entry& e)
{
    State& s = gState;
    if (s.field && s.fieldWin < s.wins.size() && &s.wins[s.fieldWin] == &e)
    {
        if (inputHasKeyboard()) gFocusMgr.setKeyboardFocus(nullptr);
        else endField(true);
    }
    closeMenu(e);
    eachInput([&](InputView& v) { v.forget(e); });
    if (e.w->doc && e.w->doc->IsVisible()) e.w->doc->Hide();
    touch(e);
    s.changed = true;
}

// The document and its data model leave their context (the window moves to another one).
void dropDocument(Entry& e)
{
    Rml::Context* context = contextOf(e);
    if (e.w->doc) e.w->doc->Close();
    if (context) context->RemoveDataModel(e.w->model());
    e.w->doc = nullptr;
    e.w->handle = Rml::DataModelHandle();
    e.applied.clear();
}

// ---- #1013 out in an OS window of its own ----

// The floater LLFloaterPopout carries into the OS window: no chrome of its own (the document draws everything,
// LLFloaterPopout::sContentRender), its input view the only thing in it. Outside the registry; saved under the
// window's name (LLFloaterPopout's NativeFloaterWindows: "popped", the OS window's size, place and monitor).
class Carrier final : public LLFloater
{
public:
    Carrier(const std::string& name, const LLFloater::Params& p) : LLFloater(LLSD(name), p), mName(name) {}
    void draw() override {}   // (never in the viewer: popped out in the same update that made it)
    // Ctrl+W or Close All in its OS window: the native window closes (LLFloaterPopout keeps it saved as out).
    void onClose(bool app_quitting) override
    {
        if (!app_quitting) SSNativeWindows::close(mName);
    }

private:
    std::string mName;
};

Entry* entryOfCarrier(const LLFloater* floater)
{
    if (!floater) return nullptr;
    for (Entry& e : gState.wins)
        if (e.carrier.get() == floater) return &e;
    return nullptr;
}

void destroyCarrier(LLFloater* c)
{
    if (!c) return;
    if (LLView* parent = c->getParent()) parent->removeChild(c);
    c->die(); // (LLFloater::destroy() is this plus a registry removal; it has no registry entry)
}

U32 freeSlot()
{
    for (U32 slot = 0; slot < kRmlUiAuxSlots; ++slot)
    {
        bool used = false;
        for (const Entry& e : gState.wins)
            used |= isOut(e) && e.slot == slot;
        if (!used) return slot;
    }
    return U32_MAX;
}

// Its document in its own context (made by the host while its RmlUi session runs), shown filling the window.
bool startOut(Entry& e)
{
    if (!isOut(e) || e.slot >= kRmlUiAuxSlots) return false;
    if (!e.aux) e.aux = ssRmlUiAuxContext(e.slot);
    if (!e.aux) return false;
    if (!e.w->doc && !create(e)) return false;
    apply(e);
    if (e.w->handle) e.w->handle.DirtyAllVariables();
    if (e.open)
    {
        e.w->sync(LLTimer::getTotalSeconds());
        e.w->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    }
    e.w->repaint = true;
    return true;
}

// Out now: a carrier floater, LLFloaterPopout's OS window around it, the document moved to its own context.
bool popNow(Entry& e)
{
    const U32 slot = freeSlot();
    if (slot == U32_MAX || !gFloaterView) return false;
    if (!e.placed) place(e);
    LLFloater::Params p = LLFloater::getDefaultParams();
    p.name = "sl_native_popout";
    p.title = e.title;
    p.rect = LLRect(0, S32(ll_round(e.height)), S32(ll_round(e.width)), 0);
    p.min_width = S32(ll_round(e.w->minWidth()));
    p.min_height = S32(ll_round(e.w->minHeight()));
    p.can_pop_out = true;
    p.can_minimize = false;
    p.can_tear_off = false;
    p.can_resize = false;
    p.can_dock = false;
    p.can_close = true;
    p.reuse_instance = true;
    p.save_rect = false;
    p.save_visibility = false;
    p.header_height = 0;
    p.visible = true;
    Carrier* c = new (std::nothrow) Carrier(e.name, p);
    if (!c) return false;
    LLView::Params ip;
    ip.name = "sl_native_popout_input";
    ip.rect = c->getLocalRect();
    ip.follows.flags = FOLLOWS_ALL;
    ip.mouse_opaque = false;
    InputView* input = new (std::nothrow) InputView(ip, &e);
    if (!input)
    {
        c->die();
        return false;
    }
    c->addChild(input);   // front: its OS window's pointer
    gFloaterView->addChild(c);
    if (!LLFloaterPopout::popOut(c, e.restore))
    {
        destroyCarrier(c);
        return false;
    }
    // out: the document leaves the viewer's layer for the window's own context
    hide(e);
    dropDocument(e);
    e.carrier = c->getHandle();
    e.carrierInput = input;
    e.slot = slot;
    e.pop = Entry::Pop::Out;
    e.aux = nullptr;
    if (!startOut(e))
        LL_INFOS("RmlUi") << "The native window " << e.name << " is out; its document follows when the interface layer is up" << LL_ENDL;
    return true;
}

// Back in the viewer (its carrier was docked: its OS close button, Close All, quit, a failed surface; or closed).
void back(Entry& e)
{
    State& s = gState;
    if (s.field && s.fieldWin < s.wins.size() && &s.wins[s.fieldWin] == &e)
    {
        if (inputHasKeyboard()) gFocusMgr.setKeyboardFocus(nullptr);
        else endField(true);
    }
    closeMenu(e);
    eachInput([&](InputView& v) { v.forget(e); });
    LLFloater* c = e.carrier.get();
    if (c && e.carrierInput && (gFocusMgr.getMouseCapture() == e.carrierInput || gFocusMgr.getKeyboardFocus() == e.carrierInput))
    {
        if (gFocusMgr.getMouseCapture() == e.carrierInput) gFocusMgr.setMouseCapture(nullptr);
        if (gFocusMgr.getKeyboardFocus() == e.carrierInput) gFocusMgr.setKeyboardFocus(nullptr);
    }
    const U32 slot = e.slot;
    // the document again in the viewer's context first (a new one, made while the old one still exists, so a window
    // that wires its document by address sees a new one); shown by documents() at the host's next frame
    e.w->doc = nullptr;
    e.w->handle = Rml::DataModelHandle();
    e.aux = nullptr;
    e.pop = Entry::Pop::None;
    e.applied.clear();
    if (std::exchange(e.resetPlace, false))
    {
        placeDefault(e);
        clampToScreen(e);
        e.placed = true;
        saveRect(e);
    }
    if (e.open && gState.context && !create(e))
    {
        LL_WARNS("RmlUi") << "The native window " << e.name << " could not load in the viewer; it is closed" << LL_ENDL;
        e.open = false;
        e.w->closed();
    }
    if (slot < kRmlUiAuxSlots) ssRmlUiAuxRelease(slot);   // (its context and the document there go)
    e.slot = U32_MAX;
    e.carrier = LLHandle<LLFloater>();
    e.carrierInput = nullptr;
    destroyCarrier(c);
    s.changed = true;
}

// A classic floater opened from the window's own callbacks while out (Pose Studio's "Pose other...", "Open classic"):
// LLFloaterPopout's scope made it a child of that OS window's floater view, where nothing draws it (the window shows
// its document only). It goes to the viewer, as LLFloaterPopout::dock moves a window's dependents.
void rehome(LLFloater* carrier)
{
    LLView* holder = carrier ? carrier->getParent() : nullptr;
    if (!holder || !gFloaterView || holder == gFloaterView) return;
    const auto children = *holder->getChildList();
    for (LLView* child : children)
    {
        LLFloater* f = dynamic_cast<LLFloater*>(child);
        if (!f || f == carrier || f->isDead()) continue;
        holder->removeChild(f);
        gFloaterView->addChild(f);
        gFloaterView->adjustToFitScreen(f, false);
        if (f->getVisible()) f->setFrontmost(true);
    }
}

// LLFloaterPopout::sContentUpdate: at the end of its update (outside event propagation, root traversal and draw),
// and at the end of its prepareForQuit (`quitting`: every window was docked; nothing new goes out).
bool contentUpdate(bool quitting)
{
    bool pending = false;
    for (Entry& e : gState.wins)
    {
        if (isOut(e))
        {
            LLFloater* c = e.carrier.get();
            if (!c || c->isDead() || !c->isNativePopout())
            {
                back(e);
                continue;
            }
            if (quitting) continue;
            rehome(c);
            if (!canPopOut())
                requestBack(e);   // (the interface layer is gone for the session: nothing can draw it there)
            else if (!e.aux && gState.context && !startOut(e))
            {
                LL_WARNS("RmlUi") << "The native window " << e.name << " could not load in its own window; it comes back" << LL_ENDL;
                requestBack(e);
            }
            else if (!e.aux)
                pending = true;   // (the host's RmlUi session restarts: its document again when it is up)
        }
        else if (e.pop == Entry::Pop::Want)
        {
            if (quitting || !e.open || !canPopOut())
                e.pop = Entry::Pop::None;
            else if (!gState.context)
                pending = true;   // (RmlUi not up yet: the host's first frame)
            else if (!popNow(e))
            {
                if (!e.restore)
                    LL_WARNS("RmlUi") << "The native window " << e.name << " could not get a window of its own" << LL_ENDL;
                e.pop = Entry::Pop::None;
                gState.changed = true;
            }
        }
    }
    return pending;
}

// LLFloaterPopout::sContentRender: a carrier's document into its OS window, inside that window's UI scope.
int contentRender(LLFloater* floater, U64 surface, F32 scale)
{
    Entry* e = entryOfCarrier(floater);
    if (!e) return -1;
    if (!isOut(*e) || !e->aux || !e->w->doc) return 0;
    // a theme switch: the document again under the new tokens (its model, menu closed, field let go)
    if (e->theme != currentTheme())
    {
        if (gState.field && gState.fieldWin == indexOf(e))
        {
            if (inputHasKeyboard()) gFocusMgr.setKeyboardFocus(nullptr);
            else endField(true);
        }
        closeMenu(*e);
        const bool shown = e->w->doc->IsVisible();
        if (Rml::ElementDocument* fresh = load(*e))
        {
            e->w->doc->Close();
            e->w->doc = fresh;
            e->applied.clear();
            if (e->carrierInput) e->carrierInput->forget(*e);
            if (e->w->handle) e->w->handle.DirtyAllVariables();
            if (shown) fresh->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        }
        e->w->repaint = true;
    }
    apply(*e);
    bool changed = std::exchange(e->w->repaint, false);
    if (e->open && e->w->doc->IsVisible()) changed |= e->w->sync(LLTimer::getTotalSeconds());
    changed |= std::exchange(e->w->repaint, false);
    return ssRmlUiAuxRender(e->slot, surface, scale, changed) ? 1 : 0;
}

void installHooks()
{
    if (gState.hooked) return;
    gState.hooked = true;
    LLFloaterPopout::sContentUpdate = &contentUpdate;
    LLFloaterPopout::sContentRender = &contentRender;
}
} // namespace

void SSNativeWindow::dirty(const char* variable)
{
    if (handle) handle.DirtyVariable(variable);
    gState.changed = true;
    repaint = true;
}

void SSNativeWindow::changed()
{
    gState.changed = true;
    repaint = true;
}

void SSNativeWindows::add(SSNativeWindow* window)
{
    if (!window || find(window->name())) return;
    Entry e;
    e.w = window;
    e.name = window->name();
    e.title = window->title();
    gState.wins.push_back(e);
}

bool SSNativeWindows::has(const std::string& name)
{
    return find(name) != nullptr;
}

bool SSNativeWindows::open(const std::string& name)
{
    Entry* e = find(name);
    if (!e) return false;
    installHooks();
    if (e->open)
    {
        raise(e);
        markActive(e);
        // out in its own window: that window comes up
        if (LLFloater* c = e->carrier.get(); c && isOut(*e) && LLFloater::sNativeWindowOpened) LLFloater::sNativeWindowOpened(c);
        return true;
    }
    e->open = true;
    gState.requested = true;
    ssRmlUiRequestNativeWindows();   // (the host installs itself and starts the document at its next frame)
    // #1013 out in its own window when it was closed there (LLFloaterPopout's saved "popped"; refused if its monitor is gone)
    if (e->pop == Entry::Pop::None && canPopOut() && LLFloaterPopout::placement(name)["popped"].asBoolean())
    {
        e->pop = Entry::Pop::Want;
        e->restore = true;
        requestWork();
    }
    e->w->opened();
    gState.changed = true;
    return true;
}

void SSNativeWindows::close(const std::string& name)
{
    Entry* e = find(name);
    if (!e || !e->open) return;
    hide(*e);   // (a field typing gives its text first)
    e->open = false;
    if (e->placed && !isOut(*e)) saveRect(*e);   // (out, its in-viewer place is unchanged)
    if (e->pop == Entry::Pop::Want) e->pop = Entry::Pop::None;
    // out in its own window: that window goes; LLFloaterPopout keeps it saved as out, so it opens there again
    if (LLFloater* c = e->carrier.get(); c && isOut(*e))
    {
        c->setVisible(false);
        requestWork();
    }
    e->w->closed();
}

// As the classic Floater.ToggleOrBringToFront: open and in front, it closes; open behind another native
// window, it comes up; closed, it opens. (In front is the z order, not the focus: the press on the toolbar
// button or the menu that runs this has taken the focus away already.) Out in its own window, it closes.
void SSNativeWindows::toggle(const std::string& name)
{
    const Entry* e = find(name);
    if (!e) return;
    const bool under = e->open && !isOut(*e) && e->w->doc && e->w->doc->IsVisible() && behind(*e);
    if (isOpen(name) && !under) close(name);
    else open(name);
}

bool SSNativeWindows::isOpen(const std::string& name)
{
    const Entry* e = find(name);
    return e && e->open;
}

void SSNativeWindows::popOut(const std::string& name, bool out)
{
    Entry* e = find(name);
    if (!e) return;
    installHooks();
    runWhere(*e, out ? sswhere::Choice::OwnWindow : sswhere::Choice::Float);
}

bool SSNativeWindows::isPoppedOut(const std::string& name)
{
    const Entry* e = find(name);
    return e && e->pop != Entry::Pop::None;
}

U32 SSNativeWindows::inputSerial()
{
    return gState.inputSerial;
}

bool SSNativeWindows::requested()
{
    return gState.requested;
}

bool SSNativeWindows::busy()
{
    for (const Entry& e : gState.wins)
        if (e.open || (e.w->doc && e.w->doc->IsVisible())) return true;
    for (const SSNativeDocument& d : hosted())
        if ((d.wanted && d.wanted()) || (d.active && d.active())) return true;
    return false;
}

void SSNativeWindows::addDocument(const SSNativeDocument& document)
{
    hosted().push_back(document);
}

void SSNativeWindows::documents(Rml::Context* context)
{
    State& s = gState;
    if (!context) return;
    if (context != s.context)
    {
        release();
        s.context = context;
    }
    for (Entry& e : s.wins)
    {
        if (e.pop != Entry::Pop::None) continue;   // #1013 out in its own window (or about to go): its own context
        if (e.open && !e.w->doc && !create(e))
        {
            LL_WARNS("RmlUi") << "The native window " << e.name << " could not load; it is closed" << LL_ENDL;
            e.open = false;
            e.w->closed();
            continue;
        }
        if (e.open && !e.w->doc->IsVisible())
        {
            if (!e.placed) place(e);
            clampToScreen(e);
            e.applied.clear();
            apply(e);
            if (e.w->handle) e.w->handle.DirtyAllVariables();
            e.w->sync(LLTimer::getTotalSeconds());
            e.w->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
            raise(&e);
            markActive(&e);
            ensureInput();
            s.changed = true;
        }
        else if (!e.open && e.w->doc && e.w->doc->IsVisible())
            hide(e);
    }
    // the hosted documents: started while a window of theirs is open, hidden when none is
    for (const SSNativeDocument& d : hosted())
    {
        const bool want = d.wanted && d.wanted(), shows = d.active && d.active();
        if (want && !shows && d.start)
        {
            if (!d.start(context))
                LL_WARNS("RmlUi") << "A native document could not load" << LL_ENDL;
            s.changed = true;
        }
        else if (!want && shows && d.stop)
        {
            d.stop();
            s.changed = true;
        }
    }
    hookLayer(anyShown());
}

bool SSNativeWindows::sync(float density, bool glass)
{
    State& s = gState;
    if (!s.context) return false;
    // (the host's frame: the viewer's UI scope) its root, and the rects changed inside a pop-out window's scope
    if (LLView* root = LLUI::getInstance()->getRootView()) s.mainRoot = root;
    for (Entry& e : s.wins)
        if (e.rectPending && !isOut(e)) saveRect(e);
    if (density != s.density)
    {
        s.density = density;
        if (s.input) s.input->p.lastX = s.input->p.lastY = S32_MIN;
        s.changed = true;
    }
    // A theme switch: the documents again under the new tokens (models, places and state stay). (Out in their own
    // windows: in contentRender, at their windows' pace.)
    const U32 theme = currentTheme();
    if (theme != s.theme)
    {
        for (Entry& e : s.wins)
        {
            if (!e.w->doc || isOut(e)) continue;
            if (s.field && s.fieldWin < s.wins.size() && &s.wins[s.fieldWin] == &e) hide(e);
            closeMenu(e);
            const bool shown = e.w->doc->IsVisible();
            Rml::ElementDocument* fresh = load(e);
            if (!fresh) continue;   // (the old look rather than no window)
            e.w->doc->Close();
            e.w->doc = fresh;
            e.applied.clear();
            apply(e);
            if (e.w->handle) e.w->handle.DirtyAllVariables();
            if (shown) fresh->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        }
        s.theme = theme;
        if (s.input) s.input->p.lastHover = nullptr;
        s.changed = true;
    }
    if (glass != s.glass)
    {
        s.glass = glass;
        for (Entry& e : s.wins)
            if (e.w->doc && !isOut(e)) e.w->doc->SetClass("glass", glass);
        s.changed = true;
    }
    const F64 now = LLTimer::getTotalSeconds();
    for (Entry& e : s.wins)
    {
        if (isOut(e) || !e.w->doc || !e.w->doc->IsVisible()) continue;
        if (!e.open)
        {
            hide(e);   // (an overlay mode showed it again after it was closed meanwhile)
            continue;
        }
        if (!s.input || s.input->p.drag == InputView::Pointer::Drag::None)
        {
            clampToScreen(e);   // the window size, the UI scale or the toolbars changed
            apply(e);
        }
        if (e.w->sync(now)) s.changed = true;
    }
    for (const SSNativeDocument& d : hosted())
        if (d.active && d.active() && d.sync && d.sync(density)) s.changed = true;
    hookLayer(anyShown());
    return std::exchange(s.changed, false);
}

void SSNativeWindows::rehook()
{
    hookLayer(anyShown());
}

void SSNativeWindows::release()
{
    State& s = gState;
    for (Entry& e : s.wins)
    {
        e.w->doc = nullptr;
        e.w->handle = Rml::DataModelHandle();
        e.applied.clear();
        e.menu.clear();
        // (out in its own window: its context goes with the session (ssrmluihost.cpp); the window stays out and its
        // document comes back with the next session, contentUpdate)
        e.aux = nullptr;
    }
    s.context = nullptr;
    s.field = nullptr;
    s.fieldCancelled = false;
    s.fontsLoaded = false;
    s.density = 0.f;
    // (after the field is forgotten: the view letting the keyboard go makes no RmlUi call)
    if (inputHasKeyboard()) gFocusMgr.setKeyboardFocus(nullptr);
    eachInput([](InputView& v)
              {
                  if (v.hasMouseCapture()) gFocusMgr.setMouseCapture(nullptr);
                  v.reset();
              });
    if (LLView::sPresentHook == &presentHook) LLView::sPresentHook = nullptr;
    for (const SSNativeDocument& d : hosted())
        if (d.release) d.release();
}
