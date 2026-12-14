// #703 The new interface's stream: nearby chat over the world (see ssnewuistream.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuistream.h"

#include "llagent.h"
#include "llchat.h"
#include "llfloaterimcontainer.h"
#include "llfloaterimnearbychat.h"
#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llimview.h"
#include "llinstantmessage.h"
#include "llkeyboard.h"
#include "llmenugl.h"
#include "llnearbychatlog.h"
#include "ssnewui.h"
#include "ssnewuiavatar.h"
#include "ssnewuichatfeed.h"
#include "ssnewuichatsend.h"
#include "ssnewuifieldfocus.h"
#include "ssnewuikitstyle.h"
#include "ssnewuimenus.h"
#include "ssnewuiperson.h"
#include "ssnewuistreamdocs.h"
#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "llnotifications.h"
#include "llscreenchannel.h"
#include "llstartup.h"
#include "lltrans.h"
#include "llui.h"
#include "lluri.h"
#include "llviewerchat.h"
#include "llviewercontrol.h"
#include "llviewerwindow.h"
#include "llweb.h"
#include "lggcontactsets.h"
#include "rlvactions.h"
#include "sscamerachat.h"
#include "sschatfeed.h"
#include "sschatstream.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Event.h>
#include <algorithm>
#include <map>
#include <new>
#include <string>
#include <utility>
#include <vector>

namespace
{
using Entry = SSNewUIChatFeed::Entry;
// The rows as this document's model has them (its own type: RmlUi registers one per context, camera mode's
// document shares the context).
struct StreamRow : SSChatRow
{
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    SSNewUIChatFeed       feed{ sschatfeed::Host::Overlay }; // the lines (shared with camera mode's chat line)
    ssstream::Pointing    pointing;
    double                tickAt = -1.0;
    // the model
    std::vector<StreamRow> lines;
    bool                   grip = false;
    std::string            pill, gripTip;
    // the grip's drag
    ssstream::Drag drag;
    bool           pressed = false;
    // its place
    ssstream::Spot spot;
    float          shownW = 0.f, shownH = 0.f;
    std::string    placed;
    // a card or menu opened from it holds it (nothing leaves under what was opened from it)
    bool        personOpen = false, classicMenu = false;
    unsigned    gripMenu   = 0;
    LLHandle<LLView> objectMenu;
    std::string placeSetting; // UINewStreamPlace as last read (4 Hz; at once when the stream writes it)
    double      nextRead = 0.0, nextPresent = 0.0;
    bool        away = false; // play went away since the last sync (camera mode, Video Studio): what was said meanwhile stays out
    // the Chat panel's saved rect while it is closed (read with the place setting, 4 Hz)
    ssstream::Box savedChat;
    bool          savedChatKnown = false;
    bool        changed = true;
    // the line (openLine: Enter with the Chat panel closed, camera mode's T line)
    bool             lineOpen = false;
    std::string      lineText, lineTo, linePlaceholder, lineEnterKey, lineEscKey, lineSendWord, lineCloseWord;
    std::string      lineTabKey, lineTabWord; // "Tab reply" / "Tab next" while a conversation can be answered
    sscamchat::Field field;    // what was typed, kept while closed
    LLUUID           toId;     // the conversation it answers (null: nearby chat)
    std::string      toName;   // its name as the ring had it
    SSChatQueued     queue;    // pieces held until their conversation can take text
    double           openedAt = 0.0;
    bool             lineHadKeys = false; // the field had the keyboard since it opened
    // "Silicon Skies is online" lines this stream wrote, by their text: the friend they name (a system
    // line carries no sender), so a right click there gives that person's menu (here and in the Chat
    // panel's Nearby log). Kept small.
    std::map<std::string, LLUUID> presence;
};
State* gState = nullptr;

bool inWorld() { return LLStartUp::getStartupState() >= STATE_STARTED; }

float dpRatio(const State* s)
{
    const float r = s && s->context ? s->context->GetDensityIndependentPixelRatio() : 0.f;
    return r > 0.f ? r : 1.f;
}

ssstream::Area areaOf(const State* s)
{
    const float r = dpRatio(s);
    ssstream::Area a;
    a.w   = float(s->context->GetDimensions().x) / r;
    a.h   = float(s->context->GetDimensions().y) / r;
    a.top = SSNewUIWindows::instance().active() ? SSNewUIWindows::instance().screen().top : 0.f;
    return a;
}

void dirty(State* s, const char* variable)
{
    if (s->model)
        s->model.DirtyVariable(variable);
    s->changed = true;
}

// The document from the feed: its lines (oldest first), their opacity and count, the grip and the pill.
void publish(State* s, bool refresh)
{
    if (s->feed.publish(refresh, s->lineOpen ? s->toId : LLUUID::null) && ssAssignChatRows(s->lines, s->feed.rows()))
        dirty(s, "lines");
    std::string pill;
    if (const int n = s->feed.stream().waiting(); n > 0)
    {
        LLStringUtil::format_map_t args;
        args["[COUNT]"] = std::to_string(n);
        pill            = n == 1 ? LLTrans::getString("NewUIStreamNewOne") : LLTrans::getString("NewUIStreamNew", args);
    }
    if (pill != s->pill)
    {
        s->pill = pill;
        dirty(s, "pill");
    }
}

// The panel shows Nearby chat (rule 8.6): the native Chat panel, or the classic conversations window
// while the native one is off.
bool panelShowsNearby()
{
    if (ssNewUIChatShowsNearby())
        return true;
    if (SSNewUIWindows::instance().nativeOn("chat"))
        return false;
    auto* container = LLFloaterReg::findTypedInstance<LLFloaterIMContainer>("im_container");
    return container && container->isConversationVisible(LLUUID::null);
}

// The Chat panel as the stream follows it: showing (where it is docked or floats), or closed (its place:
// where it showed last, else its first place).
ssstream::Spot followSpot(State* s, const ssstream::Area& a)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !windows.nativeOn("chat"))
        return ssstream::follow(a, ssstream::Dock::Closed, {}, false, s->shownH);
    ssstream::Box  box;
    ssstream::Dock dock  = ssstream::Dock::Closed;
    bool           known = false;
    if (SSNewUIWindow* w = windows.find("chat"))
    {
        sswin::Rect r = windows.rectOf(w);
        const bool  showing = w->doc && w->doc->IsVisible() && !windows.collapsed(w) && !windows.hiddenTab(w);
        if (windows.collapsed(w))
            r = w->mOpenRect; // folded to its edge tab: its place is where it shows open
        else if (windows.hiddenTab(w))
            r = w->mDockRect;
        box   = { r.x, r.y, r.w, r.h };
        known = true;
        if (showing)
            switch (w->mSpot)
            {
                case sswin::Spot::None: dock = ssstream::Dock::Floating; break;
                case sswin::Spot::Left:
                case sswin::Spot::TopLeft:
                case sswin::Spot::BottomLeft: dock = ssstream::Dock::Left; break;
                case sswin::Spot::Right:
                case sswin::Spot::TopRight:
                case sswin::Spot::BottomRight: dock = ssstream::Dock::Right; break;
                case sswin::Spot::Bottom: dock = ssstream::Dock::Bottom; break;
            }
    }
    else
    {
        box   = s->savedChat;
        known = s->savedChatKnown;
        if (!known)
        {
            // its first place (ssnewuichat.cpp's kind: 24 dp in, 48 dp above the bottom edge, 428 x 288)
            const sswin::Screen sc = windows.screen();
            box   = { sc.left + 24.f, sc.bottom - 48.f - 288.f, 428.f, 288.f };
            known = true;
        }
    }
    return ssstream::follow(a, dock, box, known, s->shownH);
}

// UINewStreamPlace (per account): where the grip put it ("left bottom"), or empty while it follows the
// panel. Garbage reads as following and is left as it is.
void readPlace(State* s, double now)
{
    if (now < s->nextRead || !inWorld() || !gSavedPerAccountSettings.controlExists("UINewStreamPlace"))
        return;
    s->nextRead = now + 0.25; // (Reset the layout writes it)
    // the Chat panel's saved place, for while it is closed (read here at 4 Hz, not copied each frame)
    bool          known = false;
    ssstream::Box box;
    if (SSNewUIWindows::instance().active())
        for (const sswin::Saved& saved : SSNewUIWindows::instance().savedSnapshot())
            if (saved.key == "chat")
            {
                box   = { saved.rect.x, saved.rect.y, saved.rect.w, saved.rect.h };
                known = true;
            }
    s->savedChat      = box;
    s->savedChatKnown = known;
    const std::string v = gSavedPerAccountSettings.getString("UINewStreamPlace");
    if (v != s->placeSetting)
    {
        s->placeSetting = v;
        s->placed.clear();
    }
}
void writePlace(State* s, const std::string& v)
{
    if (gSavedPerAccountSettings.controlExists("UINewStreamPlace"))
        gSavedPerAccountSettings.setString("UINewStreamPlace", v);
    s->placeSetting = v;
    s->placed.clear();
    s->changed = true;
}

// Where the stream sits now: where the grip put it (or puts it, dragging), else beside the panel.
void place(State* s)
{
    const ssstream::Area a = areaOf(s);
    ssstream::Moved m;
    // its height as laid out last frame: the whole stream stays on the window
    if (Rml::Element* wrap = s->doc->GetElementById("stream"))
        s->shownH = wrap->GetOffsetHeight() / dpRatio(s);
    if (s->pressed && s->drag.dragging)
        s->spot = ssstream::at(a, s->drag.at(a, s->shownH), s->shownH);
    else if (ssstream::parseMoved(s->placeSetting, m))
        s->spot = ssstream::at(a, m, s->shownH);
    else
        s->spot = followSpot(s, a);
    const ssstream::Spot& p = s->spot;
    const std::string key = llformat("%d %d %d %d", int(std::lround(p.x)), int(std::lround(p.y)), p.right ? 1 : 0, p.top ? 1 : 0);
    if (key == s->placed)
        return;
    s->placed = key;
    if (Rml::Element* wrap = s->doc->GetElementById("stream"))
    {
        const std::string x = llformat("%ddp", int(std::lround(p.x))), y = llformat("%ddp", int(std::lround(p.y)));
        wrap->SetProperty(p.right ? "right" : "left", x);
        wrap->SetProperty(p.right ? "left" : "right", "auto");
        wrap->SetProperty(p.top ? "top" : "bottom", y);
        wrap->SetProperty(p.top ? "bottom" : "top", "auto");
        wrap->SetClass("r", p.right);
    }
    s->changed = true;
}

bool pointerDp(State* s, float& x, float& y)
{
    if (!s->context)
        return false;
    S32 px = 0, py = 0; // (UI units, y up: the windows' dp, as the notices' grip reads it)
    LLUI::getInstance()->getMousePositionScreen(&px, &py);
    x = float(px);
    y = float(s->context->GetDimensions().y) / dpRatio(s) - float(py);
    return true;
}

// The grip's drag, each frame while it is held: past 3 dp the stream follows the pointer; let go, it
// stays there (saved per account) and no longer follows the panel.
void followDrag(State* s)
{
    if (!s->pressed)
        return;
    const bool down = gViewerWindow && gViewerWindow->getLeftMouseDown();
    float      x = 0.f, y = 0.f;
    if (down && gFocusMgr.getAppHasFocus() && pointerDp(s, x, y))
    {
        if (s->drag.move(x, y) || s->drag.dragging)
            s->changed = true;
        return;
    }
    // let go (or the viewer lost the focus: alt-tab never leaves it stuck to the pointer)
    if (s->drag.dragging)
        writePlace(s, ssstream::formatMoved(s->drag.at(areaOf(s), s->shownH)));
    s->pressed = false;
    s->placed.clear();
    s->changed = true;
}

void openNearby()
{
    // Nearby chat in the Chat panel (the native one, or the classic window while it is off): the stream
    // empties (rule 8.6).
    LLFloaterIMContainer::getInstance()->showConversation(LLUUID::null);
}

// The grip's right-click menu: Follow the Chat panel (ticked while it follows).
void gripMenu(State* s, float xDp, float yDp)
{
    ssstream::Moved m;
    const bool following = !ssstream::parseMoved(s->placeSetting, m);
    std::vector<SSNewUIMenus::Action> rows(1);
    rows[0].label = LLTrans::getString("NewUIStreamFollow");
    rows[0].check = true;
    rows[0].on    = following;
    rows[0].run   = []
    {
        if (gState)
            writePlace(gState, std::string());
    };
    s->gripMenu = SSNewUIMenus::instance().showActions(std::move(rows), int(xDp), int(yDp), false);
}

// An object's line: its menu, as the Chat panel's (Mute this object first among its rows, rule 9.6).
bool objectMenu(State* s, const Entry& e, float xDp, float yDp)
{
    const LLNearbyChatLog::Line& l = e.line;
    if (l.fromID.isNull() || l.presentation.namesFiltered)
        return false;
    if (LLView* old = s->objectMenu.get())
        old->die();
    s->objectMenu.markDead();
    const auto query = LLURI(l.presentation.senderUrl).queryMap();
    LLSD       data;
    data["object_id"] = l.fromID;
    data["name"]      = l.from;
    data["owner_id"]  = query["owner"].asUUID();
    data["slurl"]     = LLWeb::escapeURL(query["slurl"].asString());
    LLMenuGL* menu    = LLViewerChat::createObjectContextMenu(data, l.fromID, l.from);
    if (!menu)
        return false;
    s->objectMenu = menu->getHandle();
    const ssstream::Area a = areaOf(s);
    SSNewUIMenus::instance().showClassicPopup(menu, std::max(8, int(a.w - xDp)), std::max(0, int(yDp)), "", {});
    s->classicMenu = true;
    return true;
}

// ---- the line

Rml::Element* lineInput(const State* s) { return s && s->doc ? s->doc->GetElementById("streaminput") : nullptr; }

// What the field holds now (its own value: the bound one follows it a frame later).
std::string lineValue(const State* s)
{
    if (Rml::Element* in = lineInput(s))
        return in->GetAttribute<Rml::String>("value", "");
    return s->lineText;
}

// The field lets go of the keyboard (Enter, Esc): the next key is the world's again, as after the classic chat bar.
// One that lost it already (a click elsewhere) leaves the keyboard where it went.
void letGo(State* s)
{
    Rml::Element* in  = lineInput(s);
    const bool    had = SSNewUI::instance().hasKeyboard(in);
    if (in && s->context && s->context->GetFocusElement() == in)
        ssnewui::leaveField(in);
    if (had)
        gFocusMgr.setKeyboardFocus(nullptr);
}

// The hints offer Tab while a conversation can be answered: "reply" from nearby chat, "next" from a conversation.
void tabHint(State* s)
{
    std::string word;
    if (s->lineOpen && !ssNewUIChatRing().empty())
        word = LLTrans::getString(s->toId.isNull() ? "NewUIStreamLineReply" : "NewUIStreamLineNext");
    if (word != s->lineTabWord)
    {
        s->lineTabWord = word;
        dirty(s, "lineTabWord");
    }
}

// Where the line goes: the "To:" chip ("To: Wren Halloway") and the placeholder ("Message nearby", "Reply").
void lineTarget(State* s, const LLUUID& to, const std::string& ringName = std::string())
{
    s->toId = to;
    std::string name = to.isNull() ? std::string() : ringName;
    if (to.notNull())
        if (const std::string now = SSNewUIChatFeed::conversationName(to); !now.empty())
            name = now; // (a name that came in since)
    s->toName = name;
    LLStringUtil::format_map_t args;
    args["[NAME]"] = name;
    const std::string chip = to.isNull() ? std::string() : LLTrans::getString("NewUIStreamLineTo", args);
    const std::string ph   = LLTrans::getString(to.isNull() ? "NewUIStreamLinePlaceholder" : "NewUIStreamLinePlaceholderTo");
    if (chip != s->lineTo)
    {
        s->lineTo = chip;
        dirty(s, "lineTo");
    }
    if (ph != s->linePlaceholder)
    {
        s->linePlaceholder = ph;
        dirty(s, "linePlaceholder");
    }
    tabHint(s);
    s->changed = true;
}

// Esc, or the keyboard went elsewhere: the line closes, what was typed kept (with where it went).
void closeLine(State* s)
{
    if (!s->lineOpen)
        return;
    s->field.set(lineValue(s));
    s->field.close();
    letGo(s);
    s->lineOpen = false;
    dirty(s, "lineOpen");
}

// Enter: through the Chat panel's send path (ssnewuichatsend.h: nearby chat as the chat bar sends it, a
// conversation as the classic conversation does, Ctrl / Shift / Alt on Enter as theirs), and the line closes
// with the next one on nearby chat (decision 6.8: Enter never follows the last conversation). Its conversation
// ended: nothing goes (a private line never goes to nearby chat instead); the line stays open on nearby chat.
void sendLine(State* s, MASK mask)
{
    s->field.set(lineValue(s));
    const bool alive = s->toId.notNull() && LLIMModel::instance().findIMSession(s->toId);
    const sschatfeed::SendTo to = sschatfeed::sendTo(s->toId.notNull(), alive);
    if (to == sschatfeed::SendTo::Nothing)
    {
        lineTarget(s, LLUUID::null);
        return;
    }
    std::string out;
    const bool  say     = s->field.send(out);
    const LLUUID session = s->toId;
    letGo(s);
    s->lineOpen = false;
    s->lineText.clear();
    dirty(s, "lineOpen");
    dirty(s, "lineText");
    lineTarget(s, LLUUID::null);
    if (!say)
        return;
    if (to == sschatfeed::SendTo::Nearby)
        ssNewUIChatSendNearby(out, mask); // (it comes back through nearby chat as "You")
    else if (ssNewUIChatSendIM(session, out, mask, s->queue))
        s->feed.addIM(session, gAgentID, std::string(), out); // (yours, in the stream: it went; "You", its tag)
}

// Tab (`back`: Shift+Tab): every open conversation, the one that wrote last first, nearby chat between the
// oldest and the newest (the Chat panel's ring and camera mode's).
void stepLine(State* s, bool back)
{
    const sschatfeed::Targets<LLUUID> ring = ssNewUIChatRing();
    const LLUUID to = sschatfeed::step(ring, s->toId, back, true);
    lineTarget(s, to, ring.name(to));
}

// Each frame: the line closes when play goes away or the keyboard goes elsewhere (a click in the world, a
// window's field), what was typed kept.
void syncLine(State* s, double now)
{
    if (!s->queue.empty())
        ssNewUIChatFlushIM(s->queue);
    if (!s->lineOpen)
        return;
    if (!s->doc->IsVisible())
    {
        closeLine(s);
        return;
    }
    if (SSNewUI::instance().hasKeyboard(lineInput(s)))
        s->lineHadKeys = true;
    else if (s->lineHadKeys || now - s->openedAt > 0.5)
        closeLine(s);
}

int lineUnder(Rml::Element* hover)
{
    for (Rml::Element* e = hover; e && e != e->GetOwnerDocument(); e = e->GetParentNode())
        if (const Rml::Variant* v = e->GetAttribute("line"))
            return v->Get<int>();
    return -1;
}
} // namespace

bool ssNewUIStreamRuns() { return SSNewUIStream::instance().active(); }

LLUUID ssNewUIStreamPresencePerson(const std::string& text)
{
    if (!gState)
        return LLUUID::null;
    const auto it = gState->presence.find(text);
    return it == gState->presence.end() ? LLUUID::null : it->second;
}

SSNewUIStream& SSNewUIStream::instance()
{
    static SSNewUIStream stream;
    return stream;
}

bool SSNewUIStream::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context = context;
        s->gripTip = LLTrans::getString("NewUIStreamGripTip");
        // (a friend's online line this stream wrote: their menu on a right click)
        s->feed.setPresencePerson([](const std::string& text) { return ssNewUIStreamPresencePerson(text); });
        Rml::DataModelConstructor m = context->CreateDataModel("stream");
        if (!m)
            throw std::bad_alloc();
        ssRegisterChatRow<StreamRow>(m); // (ssnewuichatrow.h: the members camera mode's rows have too)
        m.Bind("lines", &s->lines);
        m.Bind("grip", &s->grip);
        m.Bind("pill", &s->pill);
        m.Bind("gripTip", &s->gripTip);
        // the line (openLine)
        s->lineEnterKey  = LLTrans::getString("NewUIStreamLineEnterKey");
        s->lineEscKey    = LLTrans::getString("NewUIStreamLineEscKey");
        s->lineSendWord  = LLTrans::getString("NewUIStreamLineSend");
        s->lineCloseWord = LLTrans::getString("NewUIStreamLineClose");
        s->linePlaceholder = LLTrans::getString("NewUIStreamLinePlaceholder");
        m.Bind("lineOpen", &s->lineOpen);
        m.Bind("lineText", &s->lineText);
        m.Bind("lineTo", &s->lineTo);
        m.Bind("linePlaceholder", &s->linePlaceholder);
        m.Bind("lineEnterKey", &s->lineEnterKey);
        m.Bind("lineEscKey", &s->lineEscKey);
        m.Bind("lineSendWord", &s->lineSendWord);
        m.Bind("lineCloseWord", &s->lineCloseWord);
        s->lineTabKey = LLTrans::getString("NewUIStreamLineTabKey");
        m.Bind("lineTabKey", &s->lineTabKey);
        m.Bind("lineTabWord", &s->lineTabWord);
        // A press on the line's chip or hints: the field keeps the keyboard (RmlUi focused what was pressed).
        m.BindEventCallback("lineFocus", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (gState && gState->lineOpen)
                                    if (Rml::Element* in = lineInput(gState); in && gState->context->GetFocusElement() != in)
                                        in->Focus();
                            });
        // A click on a line (or its pill): Nearby chat in the panel.
        // A message to you: its conversation.
        // While the line is open: a click on a line answers its conversation there (nearby chat for a nearby
        // line), as camera mode's does; the field keeps the keyboard.
        m.BindEventCallback("open", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                const Entry* e = gState && !a.empty() ? gState->feed.shownAt(a[0].Get<int>()) : nullptr;
                                if (gState && gState->lineOpen)
                                {
                                    if (e)
                                        lineTarget(gState, e->session, e->conversation);
                                    if (Rml::Element* in = lineInput(gState))
                                        SSNewUI::instance().takeKeyboard(in);
                                    return;
                                }
                                if (e && e->session.notNull() && ssNewUIShowConversation(e->session))
                                    return;
                                openNearby();
                            });
        // The pill counting new lines: Nearby chat, whatever its line is.
        m.BindEventCallback("openPill", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&)
                            {
                                ev.StopPropagation();
                                openNearby();
                            });
        // A click on a name: the person's card (the click is the name's, not the line's, rule 7.9). Not a
        // handle ("You", an anonym, an object): the line's.
        m.BindEventCallback("chatwho", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList& a)
                            {
                                State* st = gState;
                                const Entry* e = st && !a.empty() ? st->feed.shownAt(a[0].Get<int>()) : nullptr;
                                if (!e || e->person.isNull())
                                    return;
                                ev.StopPropagation();
                                if (SSNewUIPerson::instance().openCard(e->person, ev.GetCurrentElement(), false, 0.f, ssperson::List::Chat))
                                    st->personOpen = true;
                            });
        // The grip: a press may start a drag; its click is not the line's.
        m.BindEventCallback("grip", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&)
                            {
                                State* st = gState;
                                float  x = 0.f, y = 0.f;
                                if (!st || ev.GetParameter<int>("button", 0) != 0 || !pointerDp(st, x, y))
                                    return;
                                ev.StopPropagation();
                                float w = 0.f, h = 0.f;
                                if (Rml::Element* wrap = st->doc ? st->doc->GetElementById("stream") : nullptr)
                                {
                                    // (its width: the widest line; its height: the lines')
                                    for (int i = 0, n = wrap->GetNumChildren(); i < n; ++i)
                                        if (Rml::Element* c = wrap->GetChild(i); c && c->IsVisible())
                                        {
                                            w = std::max(w, c->GetOffsetWidth() / dpRatio(st));
                                            h += c->GetOffsetHeight() / dpRatio(st) + 2.f;
                                        }
                                }
                                st->drag.press(x, y, st->spot, areaOf(st), w, h);
                                st->pressed = true;
                                st->changed = true;
                            });
        m.BindEventCallback("gripClick", [](Rml::DataModelHandle, Rml::Event& ev, const Rml::VariantList&) { ev.StopPropagation(); });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        if (s->model)
            context->RemoveDataModel("stream");
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIStreamDocs::streamRml(), "newui-stream.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None); // never focused (rule 9.1)
    s->doc->PushToBack(); // under the windows and every other surface
    return true;
}

bool SSNewUIStream::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIStreamDocs::streamRml(), "newui-stream.rml");
    if (!fresh)
        return false; // keep the old look rather than lose the stream
    const bool shown = s->doc && s->doc->IsVisible();
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (shown)
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    s->doc->PushToBack(); // (a fresh document loads in front: under the windows again)
    s->pressed = false;
    s->placed.clear();
    s->model.DirtyAllVariables();
    s->changed = true;
    return true;
}

void SSNewUIStream::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (LLView* menu = s->objectMenu.get())
        menu->die();
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("stream");
    delete s;
    gState = nullptr; // the classic nearby overlay shows again
}

bool SSNewUIStream::active() const { return gState != nullptr && gState->doc && !SSNewUI::abandoned(); }

bool SSNewUIStream::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

void SSNewUIStream::away()
{
    if (gState)
        gState->away = true;
}

bool SSNewUIStream::gripHeld() const { return gState && gState->pressed; }

void SSNewUIStream::endDrag()
{
    State* s = gState;
    if (!s || !s->pressed)
        return;
    s->pressed = false; // where it got to is not kept: it shows where it was
    s->placed.clear();
    s->changed = true;
}

bool SSNewUIStream::sync()
{
    State* s = gState;
    if (!s || !s->doc || SSNewUI::abandoned())
        return false;
    const double now = LLTimer::getTotalSeconds();
    const double dt  = s->tickAt < 0.0 ? 0.0 : now - s->tickAt;
    s->tickAt        = now;
    // What was said before it started, before login, while a panel showed Nearby chat (rule 8.6) or
    // while play was away (camera mode, Video Studio: their own stream showed it) stays in the panel.
    const bool nearby = panelShowsNearby();
    const bool away   = std::exchange(s->away, false) || !s->doc->IsVisible();
    // (a message to you stays while the panel shows Nearby chat, and goes once its conversation shows)
    if (!s->feed.empty())
        s->feed.erase([&](const Entry& e) { return e.session.isNull() ? nearby : ssNewUIChatShows(e.session); });
    // Nearby chat's new lines (LLNearbyChatLog, through the feed: camera mode's source too).
    s->feed.pullNearby(ssstream::skipBacklog(s->feed.started(), inWorld(), nearby, away), 64);
    // Held in place while pointed at (a short grace over the gaps), dragged, or while a card or menu it
    // opened is open (nothing leaves under what was opened from it).
    readPlace(s, now);
    followDrag(s);
    if (s->personOpen && !SSNewUIPerson::instance().isOpen())
        s->personOpen = false;
    if (s->classicMenu && SSNewUIMenus::instance().openPage() == SSNewUIMenus::Page::None)
        s->classicMenu = false;
    if (s->gripMenu && !SSNewUIMenus::instance().actionsOpen(s->gripMenu))
        s->gripMenu = 0;
    syncLine(s, now);
    // (the line open: new lines keep coming in, as replies are read while typing, and none ages away meanwhile,
    // as in camera mode; pointing at the line is not pointing at the lines)
    Rml::Element* hover = s->context->GetHoverElement();
    const bool    over  = hover && hover != s->doc && hover->GetOwnerDocument() == s->doc && !s->lines.empty() &&
                       !SSNewUIStream::instance().ownsLine(hover);
    const bool    held  = s->pointing.update(over, now) || s->pressed || s->personOpen || s->classicMenu || s->gripMenu != 0;
    const bool    wasHeld = s->feed.stream().held();
    const bool    lineOpen = s->lineOpen;
    s->feed.stream().hold(held && !lineOpen);
    s->feed.stream().tick(dt, held || lineOpen);
    const bool refresh = now >= s->nextPresent;
    if (refresh)
        s->nextPresent = now + 0.25;
    publish(s, refresh);
    const bool grip = (s->pointing.held() && !s->lines.empty()) || s->pressed;
    if (grip != s->grip)
    {
        s->grip = grip;
        dirty(s, "grip");
    }
    if (wasHeld != held)
        s->changed = true;
    place(s);
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}

bool SSNewUIStream::rightPress(Rml::Element* hover, float xDp, float yDp)
{
    State* s = gState;
    if (!s || !s->doc || !hover || hover == s->doc || hover->GetOwnerDocument() != s->doc)
        return false;
    for (Rml::Element* e = hover; e && e != s->doc; e = e->GetParentNode())
        if (e->GetId() == "sgrip")
        {
            gripMenu(s, xDp, yDp);
            return true;
        }
    const Entry* e = s->feed.shownAt(lineUnder(hover));
    if (!e)
        return true; // (nothing to offer there: the press stays on the stream)
    if (e->person.notNull())
    {
        if (SSNewUIPerson::instance().openMenu(e->person, xDp, yDp, ssperson::List::Chat, e->copy))
            s->personOpen = true;
    }
    else if (e->object)
        objectMenu(s, *e, xDp, yDp);
    return true;
}

// (`typing`: nothing more to do: the field has the keyboard before the typed letter's character comes, so it lands there)
bool SSNewUIStream::openLine(bool /*typing*/)
{
    State* s = gState;
    if (!s || !s->doc || !s->context || SSNewUI::abandoned() || !inWorld() || !s->doc->IsVisible())
        return false;
    if (!s->lineOpen)
    {
        // Nearby chat (decision 6.8), unless what was typed last time waits for its conversation (its chip shows)
        s->field.begin();
        s->lineText = s->field.text();
        const bool draftTo = !s->lineText.empty() && s->toId.notNull() && LLIMModel::instance().findIMSession(s->toId);
        lineTarget(s, draftTo ? s->toId : LLUUID::null, s->toName);
        s->lineOpen    = true;
        tabHint(s);
        s->lineHadKeys = false;
        s->openedAt    = LLTimer::getTotalSeconds();
        dirty(s, "lineOpen");
        dirty(s, "lineText");
        s->context->Update(); // (the field exists once the model has shown it)
    }
    Rml::Element* in = lineInput(s);
    if (!in || !SSNewUI::instance().takeKeyboard(in))
    {
        closeLine(s); // (a modal dialog up: the keys stay where they are)
        return false;
    }
    return true;
}

bool SSNewUIStream::lineOpen() const { return gState && gState->lineOpen; }

bool SSNewUIStream::ownsLine(const Rml::Element* field) const
{
    const State* s = gState;
    if (!s || !s->doc || !s->lineOpen || !field || field->GetOwnerDocument() != s->doc)
        return false;
    for (const Rml::Element* e = field; e && e != s->doc; e = e->GetParentNode())
        if (e->GetId() == "sline")
            return true;
    return false;
}

bool SSNewUIStream::lineKey(KEY key, MASK mask)
{
    State* s = gState;
    if (!s || !s->lineOpen)
        return false;
    const bool     repeat = gKeyboard && gKeyboard->getKeyRepeated(key);
    sscamchat::Key k      = sscamchat::Key::Other;
    switch (key)
    {
        case KEY_RETURN: k = sscamchat::Key::Enter; break;
        case KEY_ESCAPE: k = mask == MASK_NONE ? sscamchat::Key::Esc : sscamchat::Key::Other; break;
        case KEY_TAB:
            k = (mask & (MASK_CONTROL | MASK_ALT)) ? sscamchat::Key::Other
                : (mask & MASK_SHIFT)              ? sscamchat::Key::BackTab
                                                   : sscamchat::Key::Tab;
            break;
        case KEY_BACKSPACE: k = sscamchat::Key::Backspace; break;
        default: break;
    }
    switch (sscamchat::route(true, false, k, repeat, lineValue(s).empty(), s->toId.notNull()))
    {
        case sscamchat::Act::Send: sendLine(s, mask); break;
        case sscamchat::Act::Close: closeLine(s); break;
        case sscamchat::Act::Swallow: break;
        case sscamchat::Act::Next: stepLine(s, false); break;
        case sscamchat::Act::Prev: stepLine(s, true); break;
        case sscamchat::Act::Nearby: lineTarget(s, LLUUID::null); break;
        default: return false; // (the field's: it types, the caret moves)
    }
    s->changed = true;
    return true;
}

bool SSNewUIStream::takeIM(const LLUUID& session, const LLUUID& from, const std::string& name, const std::string& text)
{
    State* s = gState;
    if (!s || !s->doc || SSNewUI::abandoned() || session.isNull() || from.isNull() || text.empty())
        return false;
    if (!s->doc->IsVisible() || ssNewUIChatShows(session))
        return true; // (play is away, or it shows where you are reading: the counts and the sound say it)
    s->feed.addIM(session, from, name, text);
    tabHint(s); // (someone to answer now)
    s->changed = true;
    return true;
}

bool SSNewUIStream::takePresence(const LLNotificationPtr& n)
{
    if (!n || n->getName() != "FriendOnlineOffline" || !ssNewUIStreamRuns())
        return false;
    // Where the classic interface shows it (its toast, or its line in nearby chat), the stream does.
    const LLUUID who   = n->getPayload()["FROM_ID"].asUUID();
    const bool   toast = gSavedSettings.getBOOL("ChatOnlineNotification") ||
                       (gSavedSettings.getBOOL("FSContactSetsNotificationToast") && LGGContactSets::getInstance()->notifyForFriend(who));
    // (a toast is held back before the startup toast and in Do Not Disturb: then no line, as no toast)
    if (!ssstream::presenceShown(toast, n->canLogToChat() || n->isSendToChatForced(),
                                 LLNotificationsUI::LLScreenChannel::getStartUpToastShown(), gAgent.isDoNotDisturb()))
        return true;
    // The name by id, as every surface shows it: RLVa's @shownames gives the anonym (never the name the
    // notification carries), else the shared display-name policy.
    const LLSD        subs   = n->getSubstitutions();
    const bool        online = subs["STATUS"].asString() == LLTrans::getString("OnlineStatus");
    const bool        shown  = who.notNull() && RlvActions::canShowName(RlvActions::SNC_DEFAULT, who);
    std::string       name   = who.isNull() ? std::string() : shown ? ssnewui::newuiAvatarName(who) : SSNewUIPerson::anonym(who);
    if (shown && (name.empty() || name == "Loading..."))
        name = subs["NAME"].asString(); // (the name cache answered for the notice: its display name)
    const std::string text = ssstream::presenceText(name, online);
    if (text.empty())
        return true;
    if (LLFloaterIMNearbyChat* nearby = LLFloaterReg::getTypedInstance<LLFloaterIMNearbyChat>("nearby_chat"))
    {
        LLChat chat(text);
        chat.mSourceType       = CHAT_SOURCE_SYSTEM;
        chat.mFromName         = SYSTEM_FROM;
        chat.mFromID           = LLUUID::null;
        chat.mRlvNamesFiltered = !shown;
        if (State* s = gState; s && shown)
        {
            if (s->presence.size() >= 256)
                s->presence.clear();
            s->presence[text] = who;
        }
        nearby->addMessage(chat);
    }
    return true;
}
