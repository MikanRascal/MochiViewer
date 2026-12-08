// #703 The new interface's modal surface (see ssnewuiconfirm.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiconfirm.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does

#include "llclipboard.h"
#include "llfocusmgr.h"
#include "llkeyboard.h"
#include "ssnewui.h"
#include "ssnewuiconfirmdocs.h"
#include "ssnewuidialogrules.h"
#include "llnotifications.h"
#include "llstartup.h"
#include "lltimer.h"
#include "llurlregistry.h"
#include "lluri.h"
#include "llviewercontrol.h"
#include "llweb.h"
#include "sscameramode.h"
#include "slvideostudio.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/StringUtilities.h>
#include <algorithm>
#include <deque>
#include <new>

namespace
{
using Card = SSNewUIConfirm::Card;

constexpr F64 kDefaultDelay = 0.5; // Enter waits as long as the classic alert's default button (DEFAULT_BUTTON_DELAY)

// A button as the card draws it: in the order shown (ssdialog::plan: the others, the safe one, the action last),
// `index` its place in the form; primary: filled (Enter); bad: a destructive answer (the bad colour, never filled).
struct ViewButton
{
    std::string label;
    bool        primary = false, off = false, bad = false;
    int         index   = 0;
};

// A queued question: a classic alert (n) or a dialog's card.
struct Entry
{
    LLNotificationPtr        n;
    SSNewUIConfirm::CardPtr  card;
    bool                     modal = true;
    const void* id() const { return n ? static_cast<const void*>(n.get()) : static_cast<const void*>(card.get()); }
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    std::deque<Entry>     modals, alerts; // a modal question goes before the alerts; the front one shows
    const void*           showingId = nullptr;

    // the model
    bool                     shown = false, blocking = false, web = false, fromWeb = false;
    std::string              title, message, host, url, copyLabel = "Copy";
    std::vector<std::string> paras; // the message's paragraphs (RmlUi draws no empty line)
    std::vector<std::string> segments, choices;
    int                      segment = 0, choice = 0, maxChars = 254;
    bool                     fieldShown = false, password = false, choicesShown = false, toggleShown = false, toggleOn = false;
    std::string              text, placeholder, toggleLabel, choiceLabel;
    std::vector<ViewButton>  buttons;

    // the showing question
    bool                     hasField = false, asciiOnly = false, ignorable = false;
    int                      fieldOn = -1, choiceOn = -1, enterIndex = -1, cancelIndex = -1; // Enter, Esc (ssdialog::plan)
    std::string              fieldName;
    std::vector<std::string> names;     // its form's button names, by index
    std::vector<bool>        needsText; // by index
    std::vector<Card::Button> cardButtons;

    F64  shownAt = 0.0, copiedUntil = 0.0;
    bool wantFocus = false, changed = false;
};
State* gState = nullptr;
// The classic alert handlers' toasts (set at their construction, before the surface starts).
SSNewUIConfirm::ClassicShow gClassicModal, gClassicAlert;

void dirtyAll(State* s)
{
    s->paras.clear();
    for (size_t at = 0; at <= s->message.size();)
    {
        size_t end = s->message.find("\n\n", at);
        if (end == std::string::npos)
            end = s->message.size();
        if (end > at)
            s->paras.push_back(s->message.substr(at, end - at));
        at = end + 2;
    }
    s->model.DirtyAllVariables();
    s->changed = true;
}

bool held() { return SSCameraMode::active() || SLVideoStudio::active(); }

bool gone(const Entry& e)
{
    if (e.n)
        return !e.n->isActive() || e.n->isRespondedTo();
    return !e.card;
}

Entry* front(State* s)
{
    for (auto* q : { &s->modals, &s->alerts })
    {
        while (!q->empty() && gone(q->front()))
            q->pop_front(); // (answered or cancelled elsewhere)
        if (!q->empty())
            return &q->front();
    }
    return nullptr;
}

// Removes the entry `id` from the queue (a copy goes back: the caller answers it after).
bool removeEntry(State* s, const void* id, Entry* out = nullptr)
{
    for (auto* q : { &s->modals, &s->alerts })
        for (auto it = q->begin(); it != q->end(); ++it)
            if (it->id() == id)
            {
                if (out)
                    *out = *it;
                q->erase(it);
                return true;
            }
    return false;
}

std::string trimmed(std::string v)
{
    LLStringUtil::trim(v);
    return v;
}

// A notification's message as the card's text: SLURLs and the registry's other links as their labels
// (names, places, items), the <nolink> and <icon> marks gone, its lines kept. Bound as text, never as markup.
std::string modalText(const std::string& text)
{
    const size_t     scan = LLUrlRegistry::getUrlScanLength(text);
    std::string      rest = text.substr(0, scan), out;
    LLUrlSearchState state;
    LLUrlMatch       match;
    unsigned         count = 0;
    while (count++ < 100 && LLUrlRegistry::instance().findUrl(rest, match, &LLUrlRegistryNullCallback, false, false, &state))
    {
        const size_t first = match.getStart(), end = size_t(match.getEnd()) + 1;
        if (first > rest.size() || end <= first || end > rest.size())
            break;
        out += rest.substr(0, first) + match.getLabel();
        rest.erase(0, end);
        state.advance(end);
    }
    std::string s = out + rest + text.substr(scan);
    for (const char* tag : { "<nolink>", "</nolink>" })
        for (size_t at; (at = s.find(tag)) != std::string::npos;)
            s.erase(at, std::char_traits<char>::length(tag));
    for (size_t at; (at = s.find("<icon>")) != std::string::npos;)
    {
        const size_t end = s.find("</icon>", at);
        if (end == std::string::npos)
            break;
        s.erase(at, end + 7 - at);
    }
    // at most one empty line between paragraphs, none at either end
    std::string clean;
    int         newlines = 0;
    for (char c : s)
    {
        if (c == '\r')
            continue;
        if (c == '\n')
        {
            ++newlines;
            continue;
        }
        if (newlines && !clean.empty())
            clean.append(size_t(std::min(newlines, 2)), '\n');
        newlines = 0;
        clean += c;
    }
    return trimmed(clean);
}

// The label of "Don't show again" for the classic ignore types that show one (LLCheckBoxToastPanel::setCheckBoxes).
bool ignoreLabel(const LLNotificationFormPtr& form, std::string& label)
{
    switch (form ? form->getIgnoreType() : LLNotificationForm::IGNORE_NO)
    {
        case LLNotificationForm::IGNORE_CHECKBOX_ONLY:
            label = form->getIgnoreMessage();
            if (label.empty())
                label = LLNotifications::instance().getGlobalString("alwayschoose");
            return true;
        case LLNotificationForm::IGNORE_WITH_DEFAULT_RESPONSE:
            label = LLNotifications::instance().getGlobalString("skipnexttime");
            return true;
        case LLNotificationForm::IGNORE_WITH_DEFAULT_RESPONSE_SESSION_ONLY:
            label = LLNotifications::instance().getGlobalString("skipnexttimesessiononly");
            return true;
        case LLNotificationForm::IGNORE_WITH_LAST_RESPONSE:
            label = LLNotifications::instance().getGlobalString("alwayschoose");
            return true;
        default:
            return false;
    }
}

// The buttons planned (ssdialog::plan): Enter the action unless it destroys, Esc the safe answer, and the order shown:
// the others in the form's order, the safe one, then the action last; a destructive one in the bad colour, unfilled.
void planButtons(State* s, const std::vector<ssdialog::Button>& form, bool firstIsDefault)
{
    const ssdialog::Plan p = ssdialog::plan(form, firstIsDefault);
    s->enterIndex  = p.enter;
    s->cancelIndex = p.esc;
    s->buttons.clear();
    for (int i : p.order)
        s->buttons.push_back({ form[size_t(i)].label, i == p.enter, false, form[size_t(i)].destructive, i });
}

void fromNotification(State* s, const LLNotificationPtr& n)
{
    LLNotificationFormPtr    form = n->getForm();
    std::vector<ssdialog::Button> buttons;
    if (form)
        for (S32 i = 0, count = std::min(form->getNumElements(), 64); i < count; ++i)
        {
            const LLSD        e    = form->getElement(i);
            const std::string type = e["type"].asString();
            if (type == "button")
            {
                s->names.push_back(e["name"].asString());
                buttons.push_back({ e["name"].asString(), e["text"].asString(), e["default"].asBoolean() });
            }
            else if (type == "text" || type == "password")
            {
                s->hasField  = true;
                s->password  = type == "password";
                s->fieldName = e["name"].asString();
                s->text      = e["value"].asString();
                const S32 max = e["max_length_chars"].asInteger();
                s->maxChars   = max > 0 ? max : 254; // (the classic line editor: STD_STRING_STR_LEN - 1)
            }
        }
    if (s->names.empty())
    {
        // no buttons: the classic alert's implicit Close
        s->names.push_back("close");
        buttons.push_back({ "close", LLNotifications::instance().getGlobalString("implicitclosebutton") });
    }
    // Enter the default (else the first, as the classic alert) unless it destroys; Esc Cancel / Close, else No, else
    // the safe answer (ssdialog::plan)
    for (ssdialog::Button& b : buttons)
        b.destructive = ssdialog::destructive(n->getName(), b);
    s->needsText.assign(s->names.size(), false);
    planButtons(s, buttons, true);

    const std::string& name = n->getName();
    s->web     = name == "WebLaunchExternalTarget" || name == "WebLaunchExternalTargetFromWeb";
    s->fromWeb = name == "WebLaunchExternalTargetFromWeb";
    if (s->web)
    {
        s->url = n->getPayload()["url"].asString();
        const std::string host = LLURI(s->url).hostName();
        s->host = host.empty() ? s->url : host;
    }
    s->title   = s->web ? std::string() : n->getLabel();
    s->message = modalText(n->getMessage());
    if (s->hasField)
    {
        // the classic alert's validation of these names (LLToastAlertPanel)
        s->asciiOnly = name == "SaveOutfitAs" || name == "SaveSettingAs" || name == "CreateLandmarkFolder" || name == "CreateSubfolder" ||
                       name == "SaveMaterialAs";
        if (name == "OfferTeleport")
            s->maxChars = gSavedSettings.getS32("teleport_offer_invitation_max_length");
    }
    s->ignorable   = ignoreLabel(form, s->toggleLabel);
    s->toggleShown = s->ignorable;
}

void fromCard(State* s, const Card& c)
{
    s->title     = c.title;
    s->message   = c.message;
    s->hasField  = c.hasField;
    s->asciiOnly = c.asciiOnly;
    s->maxChars  = c.maxChars > 0 ? c.maxChars : 254;
    s->fieldOn   = c.fieldOn;
    s->text      = c.text;
    s->placeholder = c.placeholder;
    s->segments  = c.segments;
    s->segment   = c.segment;
    s->choices   = c.choices;
    s->choice    = c.choice;
    s->choiceOn  = c.choiceOn;
    s->choiceLabel = c.choiceLabel;
    s->toggleShown = c.hasToggle;
    s->toggleOn    = c.toggle;
    s->toggleLabel = c.toggleLabel;
    s->cardButtons = c.buttons;
    std::vector<ssdialog::Button> buttons;
    for (const Card::Button& b : c.buttons)
    {
        buttons.push_back({ "", b.label, b.primary, b.cancel, b.destructive });
        s->needsText.push_back(b.needsText);
    }
    planButtons(s, buttons, false);
}

// What depends on what is typed or picked: the field's and the list's segment, the buttons that need text.
bool refreshDerived(State* s)
{
    bool       dirty     = false;
    const bool field     = s->hasField && (s->fieldOn < 0 || s->fieldOn == s->segment);
    const bool choices   = !s->choices.empty() && (s->choiceOn < 0 || s->choiceOn == s->segment);
    if (field != s->fieldShown || choices != s->choicesShown)
    {
        s->fieldShown   = field;
        s->choicesShown = choices;
        s->wantFocus    = field && s->blocking;
        dirty           = true;
    }
    if (s->asciiOnly)
    {
        std::string ascii;
        for (char c : s->text)
            if (static_cast<unsigned char>(c) < 0x80)
                ascii += c;
        if (ascii != s->text)
        {
            s->text = ascii;
            dirty   = true;
        }
    }
    const bool empty = trimmed(s->text).empty();
    for (ViewButton& b : s->buttons)
    {
        // (a button that needs the field only while the field shows: Replace needs none)
        const bool off = b.index < int(s->needsText.size()) && s->needsText[size_t(b.index)] && field && empty;
        if (off != b.off)
        {
            b.off = off;
            dirty = true;
        }
    }
    return dirty;
}

// The keyboard back from the card's field (it goes, or another question shows).
void releaseKeyboard(State* s)
{
    Rml::Element* focus = s->context ? s->context->GetFocusElement() : nullptr;
    if (focus && s->doc && focus->GetOwnerDocument() == s->doc)
    {
        ssnewui::leaveField(focus);
        if (LLView* view = dynamic_cast<LLView*>(gFocusMgr.getKeyboardFocus()); view && view->getName() == "new_ui_input")
            gFocusMgr.setKeyboardFocus(nullptr);
    }
}

// The front question on the card (or the card gone when none is left, or held).
void present(State* s, bool force = false)
{
    Entry*      e    = held() ? nullptr : front(s);
    const void* id   = e ? e->id() : nullptr;
    const bool  show = e != nullptr;
    if (id == s->showingId && !force && show == s->shown)
        return;
    if (id != s->showingId || !show)
        releaseKeyboard(s);
    s->showingId = id;
    // reset the showing question
    s->hasField = s->asciiOnly = s->ignorable = s->password = s->web = s->fromWeb = false;
    s->fieldOn = s->choiceOn = -1;
    s->enterIndex = s->cancelIndex = -1;
    s->fieldName.clear();
    s->names.clear();
    s->needsText.clear();
    s->cardButtons.clear();
    s->segments.clear();
    s->choices.clear();
    s->segment = s->choice = 0;
    s->maxChars = 254;
    s->title.clear();
    s->message.clear();
    s->text.clear();
    s->placeholder.clear();
    s->toggleLabel.clear();
    s->choiceLabel.clear();
    s->toggleShown = s->toggleOn = false;
    s->fieldShown = s->choicesShown = false;
    s->copyLabel   = "Copy";
    s->copiedUntil = 0.0;
    s->buttons.clear();
    if (show)
    {
        s->blocking = e->modal;
        if (e->n)
            fromNotification(s, e->n);
        else
            fromCard(s, *e->card);
        s->shownAt = LLTimer::getTotalSeconds();
        refreshDerived(s);
        s->wantFocus = s->fieldShown && s->blocking;
    }
    if (show != s->shown && s->doc)
    {
        if (show)
            s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        else
            s->doc->Hide();
    }
    if (show && s->blocking && !(e->card && e->card->passKeys)) // (a dialog that records keys keeps its focus)
        gFocusMgr.setKeyboardFocus(nullptr); // (its keys are its own: a field under it does not type on; its own field takes them in sync)
    s->shown = show;
    dirtyAll(s);
}

// Answers the showing question with the button at form index `index`.
void answer(State* s, int index)
{
    Entry* e = front(s);
    if (!e || e->id() != s->showingId || index < 0)
        return;
    for (const ViewButton& b : s->buttons)
        if (b.index == index && b.off)
            return; // (a button off until the field has text)
    Entry taken = *e;
    if (taken.n)
    {
        if (index >= int(s->names.size()))
            return;
        removeEntry(s, taken.id());
        const LLNotificationPtr& n = taken.n;
        if (n->isActive() && !n->isRespondedTo())
        {
            LLSD response = n->getResponseTemplate();
            if (s->hasField)
                response[s->fieldName] = s->text;
            if (LLNotificationFormPtr form = n->getForm(); form && form->getIgnoreType() != LLNotificationForm::IGNORE_NO)
            {
                if (s->ignorable)
                    n->setIgnored(s->toggleOn);
                response["ignore"] = n->isIgnored();
            }
            response[s->names[size_t(index)]] = true;
            // a declared URL on this button opens (LLToastAlertPanel::onButtonPressed)
            if (index == n->getURLOption() && !n->getURL().empty())
            {
                if (n->getURLOpenExternally())
                    LLWeb::loadURLExternal(n->getURL());
                else
                    LLWeb::loadURL(n->getURL());
            }
            present(s); // (the next question first: the response may ask another)
            n->respond(response);
        }
        present(s);
        return;
    }
    if (index >= int(s->cardButtons.size()))
        return;
    Card::Answer a;
    a.button  = index;
    a.text    = s->text;
    a.segment = s->segment;
    a.choice  = s->choicesShown ? s->choice : -1;
    a.toggle  = s->toggleOn;
    const SSNewUIConfirm::CardPtr card = taken.card; // (alive through its callback)
    const bool done = !card->onAnswer || card->onAnswer(a);
    if (gState != s)
        return;
    if (removeEntry(s, card.get()) && !done)
    {
        // asked again after what its answer raised (an alert saying why), with what was typed and picked
        card->text    = a.text;
        card->segment = a.segment;
        card->choice  = a.choice >= 0 ? a.choice : card->choice;
        card->toggle  = a.toggle;
        s->modals.push_back({ nullptr, card, true });
    }
    present(s);
}
}

SSNewUIConfirm& SSNewUIConfirm::instance()
{
    static SSNewUIConfirm self;
    return self;
}

bool SSNewUIConfirm::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context = context;
        Rml::DataModelConstructor m = context->CreateDataModel("confirm");
        if (!m)
            throw std::bad_alloc();
        m.RegisterArray<std::vector<std::string>>();
        if (auto b = m.RegisterStruct<ViewButton>())
        {
            b.RegisterMember("label", &ViewButton::label);
            b.RegisterMember("primary", &ViewButton::primary);
            b.RegisterMember("off", &ViewButton::off);
            b.RegisterMember("bad", &ViewButton::bad);
            b.RegisterMember("index", &ViewButton::index);
        }
        m.RegisterArray<std::vector<ViewButton>>();
        m.Bind("shown", &s->shown);
        m.Bind("blocking", &s->blocking);
        m.Bind("title", &s->title);
        m.Bind("message", &s->message);
        m.Bind("paras", &s->paras);
        m.Bind("web", &s->web);
        m.Bind("fromWeb", &s->fromWeb);
        m.Bind("host", &s->host);
        m.Bind("url", &s->url);
        m.Bind("copyLabel", &s->copyLabel);
        m.Bind("segments", &s->segments);
        m.Bind("segment", &s->segment);
        m.Bind("fieldShown", &s->fieldShown);
        m.Bind("password", &s->password);
        m.Bind("text", &s->text);
        m.Bind("maxChars", &s->maxChars);
        m.Bind("placeholder", &s->placeholder);
        m.Bind("choicesShown", &s->choicesShown);
        m.Bind("choices", &s->choices);
        m.Bind("choiceLabel", &s->choiceLabel);
        m.Bind("choice", &s->choice);
        m.Bind("toggleShown", &s->toggleShown);
        m.Bind("toggleOn", &s->toggleOn);
        m.Bind("toggleLabel", &s->toggleLabel);
        m.Bind("buttons", &s->buttons);
        m.BindEventCallback("answer", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) answer(gState, a[0].Get<int>()); });
        m.BindEventCallback("toggleFlip", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState) return;
                                gState->toggleOn = !gState->toggleOn;
                                if (Entry* e = front(gState); e && e->card && e->id() == gState->showingId && e->card->onToggle)
                                {
                                    const SSNewUIConfirm::CardPtr card = e->card;
                                    card->onToggle(gState->toggleOn);
                                }
                                dirtyAll(gState);
                            });
        m.BindEventCallback("segmentPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(gState->segments.size()) || i == gState->segment) return;
                                gState->segment = i;
                                refreshDerived(gState);
                                dirtyAll(gState);
                            });
        m.BindEventCallback("choicePick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            {
                                if (!gState || a.empty()) return;
                                const int i = a[0].Get<int>();
                                if (i < 0 || i >= int(gState->choices.size())) return;
                                gState->choice = i;
                                dirtyAll(gState);
                            });
        m.BindEventCallback("catcher", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (gState && !a.empty()) SSNewUIConfirm::instance().pointer(0, a[0].Get<bool>(), gKeyboard ? gKeyboard->currentMask(true) : MASK_NONE); });
        m.BindEventCallback("copy", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                            {
                                if (!gState || gState->url.empty()) return;
                                const LLWString text = utf8str_to_wstring(gState->url);
                                LLClipboard::instance().copyToClipboard(text, 0, S32(text.length()));
                                gState->copyLabel   = "Copied";
                                gState->copiedUntil = LLTimer::getTotalSeconds() + 1.5;
                                dirtyAll(gState);
                            });
        s->model = m.GetModelHandle();
    }
    catch (const std::bad_alloc&)
    {
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIConfirmDocs::kConfirmRml, "newui-confirm.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    return true;
}

bool SSNewUIConfirm::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIConfirmDocs::kConfirmRml, "newui-confirm.rml");
    if (!fresh)
        return false;
    releaseKeyboard(s);
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    if (s->shown)
    {
        s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
        s->wantFocus = s->fieldShown && s->blocking;
    }
    dirtyAll(s);
    return true;
}

void SSNewUIConfirm::stop()
{
    State* s = gState;
    if (!s)
        return;
    releaseKeyboard(s);
    // Nothing unanswered is lost: an alert goes back to the classic toast, a dialog's card is the dialog's
    // own cancel (they run after the surface is gone, so nothing they open comes back here).
    std::deque<Entry> pending;
    for (auto* q : { &s->modals, &s->alerts })
        for (Entry& e : *q)
            pending.push_back(e);
    s->modals.clear();
    s->alerts.clear();
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("confirm");
    delete s;
    gState = nullptr;
    for (const Entry& e : pending)
    {
        if (e.n && e.n->isActive() && !e.n->isRespondedTo())
        {
            const ClassicShow& show = e.modal ? gClassicModal : gClassicAlert;
            if (show)
                show(e.n);
        }
        else if (e.card && e.card->onDismiss)
            e.card->onDismiss();
    }
}

bool SSNewUIConfirm::active() const { return gState != nullptr; }

bool SSNewUIConfirm::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

bool SSNewUIConfirm::isOpen() const { return gState && gState->shown; }

bool SSNewUIConfirm::isBlocking() const { return gState && gState->shown && gState->blocking; }

bool SSNewUIConfirm::canShow() const
{
    return gState && gState->doc && !held() && !SSNewUI::abandoned() && LLStartUp::getStartupState() >= STATE_STARTED;
}

bool SSNewUIConfirm::take(const LLNotificationPtr& notification, bool modal)
{
    State* s = gState;
    if (!notification || !canShow() || has(notification))
        return has(notification);
    (modal ? s->modals : s->alerts).push_back({ notification, nullptr, modal });
    present(s);
    return true;
}

bool SSNewUIConfirm::has(const LLNotificationPtr& notification) const
{
    if (!gState || !notification)
        return false;
    for (const auto* q : { &gState->modals, &gState->alerts })
        for (const Entry& e : *q)
            if (e.n == notification)
                return true;
    return false;
}

void SSNewUIConfirm::refresh(const LLNotificationPtr& notification)
{
    if (gState && notification && gState->showingId == notification.get())
        present(gState, true);
}

bool SSNewUIConfirm::show(const CardPtr& card)
{
    State* s = gState;
    if (!card || !canShow())
        return false;
    s->modals.push_back({ nullptr, card, true });
    present(s);
    return true;
}

void SSNewUIConfirm::withdraw(const Card* card)
{
    State* s = gState;
    if (!s || !card)
        return;
    if (removeEntry(s, card))
        present(s);
}

void SSNewUIConfirm::setClassicShow(bool modal, ClassicShow show)
{
    (modal ? gClassicModal : gClassicAlert) = std::move(show);
}

bool SSNewUIConfirm::sync()
{
    State* s = gState;
    if (!s)
        return false;
    // a dialog that went takes its card with it; one that changed (its message) shows that
    if (Entry* e = held() ? nullptr : front(s); e && e->card && e->card->live)
    {
        const SSNewUIConfirm::CardPtr card = e->card;
        if (!card->live(*card))
            removeEntry(s, card.get());
        else if (e->id() == s->showingId && (card->message != s->message || card->title != s->title || card->hasToggle != s->toggleShown))
        {
            s->message     = card->message;
            s->title       = card->title;
            s->toggleShown = card->hasToggle;
            dirtyAll(s);
        }
    }
    // camera mode or Video Studio came up over it: hidden, still asking (back when they close); answered or
    // cancelled elsewhere: the next one
    present(s);
    if (s->shown)
    {
        if (refreshDerived(s))
            dirtyAll(s);
        if (s->wantFocus && s->doc)
        {
            Rml::Element* field = s->doc->GetElementById(s->password ? "mpass" : "mfield");
            if (field && field->IsVisible(true) && SSNewUI::instance().takeKeyboard(field))
            {
                if (auto* input = dynamic_cast<Rml::ElementFormControlInput*>(field))
                    input->SetSelectionRange(0, int(Rml::StringUtilities::LengthUTF8(s->text)));
                s->wantFocus = false;
                s->changed   = true;
            }
        }
        if (s->copiedUntil > 0.0 && LLTimer::getTotalSeconds() >= s->copiedUntil)
        {
            s->copyLabel   = "Copy";
            s->copiedUntil = 0.0;
            dirtyAll(s);
        }
        if (s->doc && s->doc->IsVisible())
            s->doc->PullToFront(); // above every window and card, whatever opened since
    }
    const bool changed = s->changed;
    s->changed = false;
    return changed;
}

bool SSNewUIConfirm::handleKey(KEY key, MASK mask)
{
    State* s = gState;
    if (!s || !s->shown || !s->blocking)
        return false; // (a non-modal alert never takes the world's keys)
    if (Entry* e = front(s); e && e->card && e->card->passKeys)
        return false; // the dialog records them (Set key binding)
    if (key == KEY_RETURN && mask == MASK_NONE)
    {
        if (LLTimer::getTotalSeconds() >= s->shownAt + kDefaultDelay)
            answer(s, s->enterIndex); // (none while the action destroys: Enter never deletes)
        return true;
    }
    if (key == KEY_ESCAPE)
    {
        answer(s, s->cancelIndex);
        return true;
    }
    // its field types: the editing keys go on to it (the input view has the keyboard)
    Rml::Element* focus = s->context ? s->context->GetFocusElement() : nullptr;
    LLView*       view  = dynamic_cast<LLView*>(gFocusMgr.getKeyboardFocus());
    if (focus && focus->GetOwnerDocument() == s->doc && focus->GetTagName() == "input" && view && view->getName() == "new_ui_input")
        return false;
    return true; // every other key is held while it asks
}

void SSNewUIConfirm::pointer(int button, bool down, MASK mask)
{
    State* s = gState;
    if (!s || !s->shown || !s->blocking)
        return;
    if (Entry* e = front(s); e && e->card && e->card->onPointer && e->id() == s->showingId)
    {
        const SSNewUIConfirm::CardPtr card = e->card;
        card->onPointer(button, down, mask);
    }
}
