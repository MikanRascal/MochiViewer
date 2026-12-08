// #703 The world menu (decision 14, board 14; see ssnewuiworldmenu.h).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiworldmenu.h"

#include "llagent.h"
#include "llavatarnamecache.h"
#include "lllogchat.h"
#include "llmenugl.h"
#include "ssnewui.h"
#include "ssnewuiavatarnames.h"
#include "ssnewuimenus.h"
#include "ssnewuimenustate.h"
#include "ssnewuiperson.h"
#include "ssnewuitools.h"
#include "ssnewuiworldmenudocs.h"
#include "llparcel.h"
#include "llpermissions.h"
#include "llresmgr.h"
#include "llselectmgr.h"
#include "llstartup.h"
#include "lltrans.h"
#include "llviewercontrol.h"
#include "llviewermenu.h"
#include "llviewerobject.h"
#include "llviewerobjectlist.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llvoavatarself.h"
#include "piemenu.h"
#include "pieslice.h"
#include "rlvactions.h"
#include "sscameramode.h"
#include "slvideostudio.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/ElementDocument.h>
#include <algorithm>
#include <cmath>
#include <map>
#include <new>
#include <string>
#include <vector>

namespace
{
constexpr F64   kNamePeriod = 0.5;  // the first line's names asked again while open (they arrive late)
constexpr F64   kRowsPeriod = 0.5;  // the classic entries read again while open (a shown classic menu is live)
constexpr float kTopBarDp   = 36.f; // the top bar (28 dp) and its 8 dp: the menu keeps clear of it
constexpr char  kGoHere[]   = "@Go Here"; // the land pie's Go here slice (ssnewuiworldrows.h names it so)

using ssworld::Row;
using ssworld::RowType;

// The document's rows and levels (the menu, then each submenu open beside it).
struct LevelRow
{
    std::string label, tip;
    int         li = 0, ri = 0; // its level and its place in it (what a click or pointing names)
    bool        note = false;   // a muted line that runs nothing (what a friend allows you)
    bool        on = true, sep = false, sub = false, bad = false, checked = false, open = false;
    bool operator==(const LevelRow& o) const
    {
        return label == o.label && tip == o.tip && li == o.li && ri == o.ri && note == o.note && on == o.on && sep == o.sep && sub == o.sub && bad == o.bad &&
               checked == o.checked && open == o.open;
    }
};
struct Level
{
    std::vector<LevelRow> rows;
    std::string           left = "0dp", top = "0dp", z = "1";
    std::string           title, caption; // the first line (the menu's own level)
    bool                  cap = false, marks = false;
    bool operator==(const Level& o) const
    {
        return rows == o.rows && left == o.left && top == o.top && z == o.z && title == o.title && caption == o.caption && cap == o.cap &&
               marks == o.marks;
    }
};

struct State
{
    Rml::Context*         context = nullptr;
    Rml::ElementDocument* doc     = nullptr;
    Rml::DataModelHandle  model;
    bool                  isOpen = false;
    // A picked row, run at the next sync, never inside the click: performing it closes the menu (its rows,
    // the click's own element) and its action may open a window, which updates the context there and
    // then -- the clicked row and its event expression were destroyed while RmlUi still ran that
    // expression (Rml::DataExpression::Run spun on the freed program: a profile from the world menu hung).
    std::vector<Row> pending;
    ssworld::Kind         kind   = ssworld::Kind::Object;
    LLUUID                who, object;
    std::vector<Row>      rows; // the menu (ssnewuiworldrows.h)
    std::vector<int>      open; // the row opened at each depth (its submenu shows beside it)
    std::map<std::string, LLHandle<LLView>> items; // the classic entries by their path (what a row runs)
    LLHandle<LLView>      goHere; // the land pie's Go here slice
    std::vector<Level>    levels;
    std::vector<ssperson::Rect> rects; // where each level was placed (dp)
    ssperson::Pos         at;           // the pointer (dp)
    std::string           title, caption;
    Rml::Vector2i         dims{ 0, 0 };
    float                 ratio = 0.f;
    bool                  placed = false, changed = true, raise = false;
    F64                   nextNames = 0;
    // What a shown classic menu keeps (2026-11-29): the selection it acts on, held here while open. The
    // classic menu holder's handles (gMenuHolder->setObjectSelection) go on any hideMenus(), e.g. its
    // right-button release away from a menu it did not show, and LLViewerWindow deselects a selection
    // nobody holds (LLSelectMgr::deselectUnused) on the next frame.
    LLObjectSelectionHandle heldObjects;
    LLParcelSelectionHandle heldParcel;
    // The classic menu read again while open: its rules follow the selection, whose properties (owner,
    // permissions: Edit, Take, Delete ...) arrive after the right-click.
    LLHandle<LLView>      menu;
    bool                  hasHistory = false; // (checked once when it opened: it reads the disk)
    bool                  stale      = false; // the selection's properties changed (LLSelectMgr mUpdateSignal)
    F64                   nextRows   = 0;
    boost::signals2::scoped_connection selectionUpdate;
};
State* gState = nullptr;

bool alive(const State* s) { return s && s->doc && !SSNewUI::abandoned(); }
bool inWorld() { return LLStartUp::getStartupState() >= STATE_STARTED; }

float ratioOf(const State* s)
{
    const float r = s && s->context ? s->context->GetDensityIndependentPixelRatio() : 1.f;
    return r > 0.f ? r : 1.f;
}

// The screen the menu keeps inside (dp): the window less the top bar and the bottom pin bar's strip (the
// person menu's).
ssperson::Screen screenOf(State* s)
{
    const float r = ratioOf(s);
    const float w = float(s->context->GetDimensions().x) / r, h = float(s->context->GetDimensions().y) / r;
    const bool  atBottom = gSavedSettings.getBOOL("UINewBarAtBottom");
    float       bottom   = h - (SSNewUITools::instance().active() ? float(SSNewUITools::instance().bottomStripDp()) : 0.f);
    if (atBottom)
        bottom -= kTopBarDp;
    return { 0.f, atBottom ? 0.f : kTopBarDp, w, std::max(bottom, kTopBarDp + 100.f) };
}

std::string dpText(float v) { return std::to_string(int(std::lround(v))) + "dp"; }

// ---- reading the classic menu ----

// Every entry of a classic menu, its callbacks run (visible, enabled, checked: as opening it does), by
// its path from the menu's root; what each runs kept by handle.
void readMenu(State* s, LLMenuGL* menu, const std::string& prefix, std::vector<ssworld::Entry>& out, int depth)
{
    if (!menu || depth > 6)
        return;
    for (U32 i = 0, n = menu->getItemCount(); i < n; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item)
            continue;
        ssworld::Entry e;
        std::string    name = item->getName();
        std::replace(name.begin(), name.end(), '/', '_');
        e.path = prefix.empty() ? name : prefix + "/" + name;
        if (dynamic_cast<LLMenuItemSeparatorGL*>(item))
        {
            e.sep = true;
            e.path += "#" + std::to_string(i);
            out.push_back(std::move(e));
            continue;
        }
        LLMenuGL* branch = nullptr;
        if (auto* b = dynamic_cast<LLMenuItemBranchGL*>(item))
            branch = b->getBranch();
        else if (auto* cb = dynamic_cast<LLContextMenuBranch*>(item))
            branch = cb->getBranch();
        e.label = item->getLabel();
        if (branch)
        {
            e.branch  = true;
            e.visible = item->getVisible();
            const std::string path = e.path;
            out.push_back(std::move(e));
            readMenu(s, branch, path, out, depth + 1);
            continue;
        }
        if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
            call->buildDrawLabel(); // its visibility, enabled and checked state, as opening its menu does
        else
            continue; // (nothing that runs)
        e.visible = item->getVisible();
        e.enabled = item->getEnabled();
        if (dynamic_cast<LLMenuItemCheckGL*>(item))
        {
            e.check   = true;
            e.checked = item->getValue().asBoolean();
        }
        s->items[e.path] = item->getHandle();
        out.push_back(std::move(e));
    }
}

ssworld::Entry* entry(std::vector<ssworld::Entry>& all, const char* leaf)
{
    for (ssworld::Entry& e : all)
        if (!e.sep && ssworld::detail::leaf(e.path) == leaf)
            return &e;
    return nullptr;
}

LLParcel* pickedParcel()
{
    LLParcelSelectionHandle selection = LLViewerParcelMgr::getInstance()->getParcelSelection();
    return selection.notNull() ? selection->getParcel() : nullptr;
}

// What the classic menu cannot say: the words for an entry's state now, why it is greyed (rule 6.2),
// whether an entry absent when off applies here all the same. Where classic gives no reason, none.
void explain(State* s, std::vector<ssworld::Entry>& all, LLViewerObject* object)
{
    if (ssworld::Entry* sit = entry(all, "Sit stand"))
        sit->labelNow = isAgentAvatarValid() && gAgentAvatarp->isSitting() ? "Stand up" : "Sit down";
    if (ssworld::Entry* fly = entry(all, "Fly land"))
    {
        fly->labelNow = gAgent.getFlying() ? "Stop flying" : "Fly";
        if (!fly->enabled && RlvActions::canFly() && !gAgent.canFly())
        {
            LLViewerRegion* region = gAgent.getRegion();
            LLParcel*       parcel = LLViewerParcelMgr::getInstance()->getAgentParcel();
            if (region && region->getBlockFly())
                fly->reason = "This region does not allow flying";
            else if (parcel && !parcel->getName().empty())
                fly->reason = parcel->getName() + " does not allow flying";
            else
                fly->reason = "This place does not allow flying";
        }
    }
    if (s->kind == ssworld::Kind::Land)
    {
        LLParcel* parcel = pickedParcel();
        if (ssworld::Entry* build = entry(all, "Create"); build && !build->enabled && parcel &&
                                                          !LLViewerParcelMgr::getInstance()->allowAgentBuild(parcel))
            build->reason = parcel->getAllowGroupModify() ? "Only the owner\xE2\x80\x99s group may build here" : "Building is not allowed here";
        if (ssworld::Entry* buy = entry(all, "Land Buy"); buy && parcel && parcel->getForSale() && parcel->getSalePrice() > 0)
            buy->labelNow = "Buy this land (L$" + LLResMgr::getInstance()->getMonetaryString(parcel->getSalePrice()) + ")...";
    }
    // Touch and Pay apply where the object has a touch or a pay script: off there (RLVa), greyed, not absent
    LLViewerObject* root = object ? object->getRootEdit() : nullptr;
    const bool      touch = object && (object->flagHandleTouch() || (root && root->flagHandleTouch()));
    const bool      pay   = object && (object->flagTakesMoney() || (root && root->flagTakesMoney()));
    for (const char* leaf : { "Object Touch", "Attachment Object Touch" })
        if (ssworld::Entry* e = entry(all, leaf); e && touch)
            e->applies = ssworld::Applies::Yes;
    if (ssworld::Entry* e = entry(all, "Pay..."); e && pay && s->kind == ssworld::Kind::Object)
        e->applies = ssworld::Applies::Yes;
}

// The person rows' words (the person menu's own) and Call's reason.
void finish(std::vector<Row>& rows, const LLUUID& who)
{
    for (Row& r : rows)
    {
        if (r.type == RowType::Person)
        {
            r.label = r.note ? SSNewUIPerson::allows(who) : SSNewUIPerson::label(r.act); // (a friend's note: what they allow you)
            if (r.act == ssperson::Act::Call && !r.on && !gSavedSettings.getBOOL("EnableVoiceChat"))
                r.reason = "Voice chat is off in Settings";
        }
        else if (r.type == RowType::Sub && r.act == ssperson::Act::Permissions)
            r.label = SSNewUIPerson::label(r.act);
        finish(r.sub, who);
    }
}

// The first line: what was clicked, and whose (an object), where (something you wear) or what (someone's
// attachment). Asked again while open: names arrive late.
void names(State* s)
{
    std::string title, caption;
    switch (s->kind)
    {
        case ssworld::Kind::Person:
        case ssworld::Kind::PersonAttachment:
            title = SSNewUIPerson::shownName(s->who);
            if (s->kind == ssworld::Kind::PersonAttachment)
                if (LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->getFirstRootNode())
                    caption = node->mName;
            break;
        case ssworld::Kind::Self:
            title = "You";
            break;
        case ssworld::Kind::Land:
            if (LLParcel* parcel = pickedParcel())
                title = parcel->getName();
            if (title.empty())
                title = "Land";
            break;
        case ssworld::Kind::Object:
        case ssworld::Kind::OwnAttachment:
        {
            LLSelectNode* node = LLSelectMgr::getInstance()->getSelection()->getFirstRootNode();
            title              = node && !node->mName.empty() ? node->mName : std::string("Object");
            if (s->kind == ssworld::Kind::OwnAttachment)
            {
                LLViewerObject* object = gObjectList.findObject(s->object);
                std::string     point;
                if (object && isAgentAvatarValid() && gAgentAvatarp->getAttachedPointName(object->getAttachmentItemID(), point))
                {
                    std::string shown; // (the point's name as the viewer translates it: "Skull")
                    caption = LLTrans::findString(shown, point) ? shown : point;
                }
            }
            else if (node && node->mPermissions && !node->mPermissions->isGroupOwned())
            {
                const LLUUID owner = node->mPermissions->getOwner();
                LLAvatarName av;
                if (owner == gAgentID)
                    caption = "yours";
                else if (owner.notNull() && !RlvActions::canShowName(RlvActions::SNC_DEFAULT, owner))
                    caption = ssworld::possessive(SSNewUIPerson::anonym(owner));
                else if (owner.notNull() && LLAvatarNameCache::get(owner, &av))
                    caption = ssworld::possessive(ssnewui::newuiAvatarName(av, false));
            }
            break;
        }
    }
    if (title != s->title || caption != s->caption)
    {
        s->title   = title;
        s->caption = caption;
        if (!s->levels.empty())
        {
            s->levels[0].title   = title;
            s->levels[0].caption = caption;
            s->model.DirtyVariable("levels");
            s->changed = true;
        }
    }
}

// ---- the levels shown ----

void layout(State* s)
{
    std::vector<Level> before;
    before.swap(s->levels);
    s->rects.clear();
    const ssperson::Screen screen = screenOf(s);
    for (size_t d = 0; d < ssworld::kMaxDepth; ++d)
    {
        const std::vector<Row>* rows = ssworld::rowsAt(s->rows, s->open, d);
        if (!rows || rows->empty())
            break;
        Level lv;
        lv.cap = d == 0;
        if (lv.cap)
        {
            lv.title   = s->title;
            lv.caption = s->caption;
        }
        for (size_t i = 0; i < rows->size(); ++i)
        {
            const Row& r = (*rows)[i];
            LevelRow   row;
            row.label   = r.label;
            row.li      = int(d);
            row.ri      = int(i);
            row.tip     = r.on ? std::string() : r.reason;
            row.on      = r.on;
            row.sep     = r.lineAbove;
            row.sub     = r.type == RowType::Sub;
            row.bad     = r.bad;
            row.checked = r.check && r.checked;
            row.note    = r.note;
            row.open    = d < s->open.size() && s->open[d] == int(i);
            lv.marks    = lv.marks || r.check;
            lv.rows.push_back(std::move(row));
        }
        const float h = ssworld::menuHeight(*rows, lv.cap);
        ssperson::Pos p;
        if (d == 0)
            p = ssperson::placeMenu(s->at.x, s->at.y, ssworld::kMenuW, h, screen);
        else
        {
            const std::vector<Row>* parent = ssworld::rowsAt(s->rows, s->open, d - 1);
            const ssperson::Rect&   from   = s->rects[d - 1];
            p = ssperson::placeSub(from, from.y + ssworld::rowTop(*parent, size_t(s->open[d - 1]), d == 1), ssworld::kMenuW, h, screen);
        }
        s->rects.push_back({ p.x, p.y, ssworld::kMenuW, h });
        lv.left = dpText(p.x);
        lv.top  = dpText(p.y);
        lv.z    = std::to_string(d + 1);
        s->levels.push_back(std::move(lv));
    }
    if (s->open.size() >= s->levels.size())
        s->open.resize(s->levels.empty() ? 0 : s->levels.size() - 1);
    s->placed = true;
    if (!(s->levels == before))
    {
        s->model.DirtyVariable("levels");
        s->changed = true;
    }
}

// The menu closed: the classic menu holder's selections dropped, as hiding a classic menu does
// (LLViewerMenuHolderGL::hideMenus), unless a classic menu shows now.
void closeAll(State* s, bool release = true)
{
    if (!s->isOpen)
        return;
    s->isOpen = false;
    s->rows.clear();
    s->open.clear();
    s->items.clear();
    s->goHere = LLHandle<LLView>();
    s->levels.clear();
    s->rects.clear();
    s->model.DirtyVariable("levels");
    s->changed = true;
    s->menu    = LLHandle<LLView>();
    s->stale   = false;
    if (release) // (a row's action holds them until it ran: perform)
    {
        s->heldObjects = nullptr;
        s->heldParcel  = nullptr;
    }
    if (release && gMenuHolder && !gMenuHolder->hasVisibleMenu())
    {
        gMenuHolder->setParcelSelection(nullptr);
        gMenuHolder->setObjectSelection(nullptr);
    }
}

// Runs `row` (by value: closing clears the rows it came from): the classic entry's own commit after its
// enable rule is asked again; the person menu's action; the land pie's Go here.
void perform(State* s, Row row)
{
    const LLUUID            who = s->who;
    LLObjectSelectionHandle keepObjects = s->heldObjects; // (the action runs on the selection; let go after it)
    LLParcelSelectionHandle keepParcel  = s->heldParcel;
    s->heldObjects                      = nullptr;
    s->heldParcel                       = nullptr;
    if (row.type == RowType::Person && row.check) // a friend's permission: switched in place, the menu stays
    {
        s->heldObjects = keepObjects;
        s->heldParcel  = keepParcel;
        SSNewUIPerson::run(ssperson::actionId(row.act), who, ssperson::List::Chat);
        s->stale = true; // (its tick follows the grant: the rows read again)
        return;
    }
    if (row.type == RowType::Person)
    {
        closeAll(s);
        SSNewUIPerson::run(ssperson::actionId(row.act), who, ssperson::List::Chat);
        return;
    }
    LLHandle<LLView> handle = row.path == kGoHere ? s->goHere : (s->items.count(row.path) ? s->items[row.path] : LLHandle<LLView>());
    closeAll(s, false);
    if (auto* slice = dynamic_cast<PieSlice*>(handle.get()))
    {
        slice->updateEnabled();
        if (slice->getEnabled())
            slice->onCommit();
    }
    else if (auto* item = dynamic_cast<LLMenuItemGL*>(handle.get()))
    {
        if (auto* call = dynamic_cast<LLMenuItemCallGL*>(item))
            call->buildDrawLabel();
        if (ssnewuiMenuItemAvailable<LLMenuGL>(item))
            item->onCommit(); // the classic entry's own action, as a click on it
    }
    if (gMenuHolder && !gMenuHolder->hasVisibleMenu())
    {
        gMenuHolder->setParcelSelection(nullptr);
        gMenuHolder->setObjectSelection(nullptr);
    }
}

bool readRows(State* s);
void refreshRows(State* s);

const Row* rowAt(State* s, int li, int ri)
{
    if (li < 0 || ri < 0)
        return nullptr;
    const std::vector<Row>* rows = ssworld::rowsAt(s->rows, s->open, size_t(li));
    return rows && size_t(ri) < rows->size() ? &(*rows)[size_t(ri)] : nullptr;
}

// Pointing at a row: its submenu opens beside it, any deeper one closes.
void point(int li, int ri)
{
    State* s = gState;
    const Row* r = s && s->isOpen ? rowAt(s, li, ri) : nullptr;
    if (!r)
        return;
    std::vector<int> open(s->open.begin(), s->open.begin() + std::min(s->open.size(), size_t(li)));
    if (r->type == RowType::Sub && size_t(li) + 1 < ssworld::kMaxDepth)
        open.push_back(ri);
    if (open != s->open)
    {
        s->open = std::move(open);
        layout(s);
    }
}

void pick(int li, int ri)
{
    State* s = gState;
    const Row* r = s && s->isOpen ? rowAt(s, li, ri) : nullptr;
    if (!r)
        return;
    if (r->type == RowType::Sub)
    {
        point(li, ri);
        return;
    }
    if (r->on)
        s->pending.push_back(*r);   // (performed at the next sync, after the click's dispatch: see State::pending)
}
} // namespace

SSNewUIWorldMenu& SSNewUIWorldMenu::instance()
{
    static SSNewUIWorldMenu menu;
    return menu;
}

bool SSNewUIWorldMenu::start(Rml::Context* context, const DocumentLoader& load)
{
    if (gState || !context)
        return gState != nullptr;
    State* s = new (std::nothrow) State();
    if (!s)
        return false;
    try
    {
        s->context                  = context;
        Rml::DataModelConstructor m = context->CreateDataModel("worldmenu");
        if (!m)
            throw std::bad_alloc();
        if (auto r = m.RegisterStruct<LevelRow>())
        {
            r.RegisterMember("label", &LevelRow::label);
            r.RegisterMember("tip", &LevelRow::tip);
            r.RegisterMember("li", &LevelRow::li);
            r.RegisterMember("ri", &LevelRow::ri);
            r.RegisterMember("note", &LevelRow::note);
            r.RegisterMember("on", &LevelRow::on);
            r.RegisterMember("sep", &LevelRow::sep);
            r.RegisterMember("sub", &LevelRow::sub);
            r.RegisterMember("bad", &LevelRow::bad);
            r.RegisterMember("checked", &LevelRow::checked);
            r.RegisterMember("open", &LevelRow::open);
        }
        m.RegisterArray<std::vector<LevelRow>>();
        if (auto l = m.RegisterStruct<Level>())
        {
            l.RegisterMember("rows", &Level::rows);
            l.RegisterMember("left", &Level::left);
            l.RegisterMember("top", &Level::top);
            l.RegisterMember("z", &Level::z);
            l.RegisterMember("title", &Level::title);
            l.RegisterMember("caption", &Level::caption);
            l.RegisterMember("cap", &Level::cap);
            l.RegisterMember("marks", &Level::marks);
        }
        m.RegisterArray<std::vector<Level>>();
        m.Bind("levels", &s->levels);
        m.BindEventCallback("pick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (a.size() >= 2) pick(a[0].Get<int>(), a[1].Get<int>()); });
        m.BindEventCallback("point", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                            { if (a.size() >= 2) point(a[0].Get<int>(), a[1].Get<int>()); });
        s->model = m.GetModelHandle();
        // the selection's properties arrived (dialog_refresh_all): the open menu reads its classic rules again
        s->selectionUpdate = LLSelectMgr::getInstance()->mUpdateSignal.connect([]() { if (gState) gState->stale = true; });
    }
    catch (const std::bad_alloc&)
    {
        if (s->model)
            context->RemoveDataModel("worldmenu");
        delete s;
        return false;
    }
    gState = s;
    s->doc = load(SSNewUIWorldMenuDocs::kWorldMenuRml, "newui-worldmenu.rml");
    if (!s->doc)
    {
        stop();
        return false;
    }
    // Always shown (the menus show only while open); never focused.
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    return true;
}

bool SSNewUIWorldMenu::reload(const DocumentLoader& load)
{
    State* s = gState;
    if (!s)
        return false;
    Rml::ElementDocument* fresh = load(SSNewUIWorldMenuDocs::kWorldMenuRml, "newui-worldmenu.rml");
    if (!fresh)
        return false; // keep the old look
    if (s->doc)
        s->doc->Close();
    s->doc = fresh;
    s->doc->Show(Rml::ModalFlag::None, Rml::FocusFlag::None);
    closeAll(s);
    s->model.DirtyAllVariables();
    return true;
}

void SSNewUIWorldMenu::stop()
{
    State* s = gState;
    if (!s)
        return;
    if (s->doc)
        s->doc->Close();
    if (s->context)
        s->context->RemoveDataModel("worldmenu");
    delete s;
    gState = nullptr;
}

bool SSNewUIWorldMenu::active() const { return gState != nullptr; }

bool SSNewUIWorldMenu::ownsDocument(const Rml::ElementDocument* doc) const { return gState && doc && doc == gState->doc; }

bool SSNewUIWorldMenu::isOpen() const { return alive(gState) && gState->isOpen; }

void SSNewUIWorldMenu::close()
{
    if (alive(gState))
        closeAll(gState);
}

bool SSNewUIWorldMenu::handleKey(KEY key, MASK mask)
{
    State* s = gState;
    if (!alive(s) || !s->isOpen || mask != MASK_NONE)
        return false;
    if (key == KEY_ESCAPE || (key == KEY_LEFT && !s->open.empty()))
    {
        if (!s->open.empty())
        {
            s->open.pop_back();
            layout(s);
        }
        else
            closeAll(s);
        return true;
    }
    return false;
}

bool SSNewUIWorldMenu::open(ssworld::Kind kind, LLMenuGL* menu, S32 x, S32 y, const LLUUID& who, LLViewerObject* object)
{
    State* s = gState;
    if (!alive(s) || !menu || !SSNewUI::instance().active() || !inWorld() || SSCameraMode::active() || SLVideoStudio::active() ||
        gSavedSettings.getBOOL("UsePieMenu"))
        return false;
    const LLRect root = LLUI::getInstance()->getRootView()->getRect();
    if (root.getWidth() <= 0 || root.getHeight() <= 0)
        return false;
    closeAll(s, false);
    SSNewUIPerson::instance().close(); // one menu at a time
    if (SSNewUIMenus::instance().contextOpen())
        SSNewUIMenus::instance().close();
    s->kind   = kind;
    s->who    = who;
    s->object = object ? object->getID() : LLUUID::null;
    s->menu   = menu->getHandle();
    const bool person = kind == ssworld::Kind::Person || kind == ssworld::Kind::PersonAttachment;
    s->hasHistory     = person && LLLogChat::isTranscriptExist(who); // (once: it reads the disk)
    if (!readRows(s))
    {
        s->items.clear();
        s->menu        = LLHandle<LLView>();
        s->heldObjects = nullptr; // (a menu open before this one: let go)
        s->heldParcel  = nullptr;
        return false; // nothing to show: the classic menu (it shows nothing either)
    }
    // the selection the menu acts on, held while it is open (as gMenuHolder holds it for a classic menu)
    s->heldObjects = LLSelectMgr::getInstance()->getSelection();
    s->heldParcel  = kind == ssworld::Kind::Land ? LLViewerParcelMgr::getInstance()->getParcelSelection() : LLParcelSelectionHandle();
    s->stale       = false;
    s->nextRows    = LLTimer::getTotalSeconds() + kRowsPeriod;
    // the pointer in dp (the UI's units to the context's pixels, then dp)
    const float ratio = ratioOf(s);
    const float sx = float(s->context->GetDimensions().x) / float(root.getWidth()), sy = float(s->context->GetDimensions().y) / float(root.getHeight());
    s->at       = { float(x) * sx / ratio, float(root.getHeight() - y) * sy / ratio };
    s->isOpen   = true;
    s->open.clear();
    s->title.clear();
    s->caption.clear();
    names(s);
    s->nextNames = LLTimer::getTotalSeconds() + kNamePeriod;
    s->ratio     = ratio;
    s->dims      = s->context->GetDimensions();
    layout(s);
    s->raise = true;
    return true;
}

namespace
{
// The classic menu's entries after its callbacks ran (and the land pie's Go here), as rows. False when
// it offers nothing.
bool readRows(State* s)
{
    LLMenuGL* menu = dynamic_cast<LLMenuGL*>(s->menu.get());
    if (!menu)
        return false;
    const ssworld::Kind kind   = s->kind;
    LLViewerObject*     object = s->object.notNull() ? gObjectList.findObject(s->object) : nullptr;
    std::map<std::string, LLHandle<LLView>> shown; // (the rows shown keep what they run should this read fail)
    shown.swap(s->items);
    const LLHandle<LLView> shownGoHere = s->goHere;
    s->goHere                          = LLHandle<LLView>();
    std::vector<ssworld::Entry> all;
    readMenu(s, menu, std::string(), all, 0);
    if (kind == ssworld::Kind::Land && gPieMenuLand)
        if (PieSlice* slice = gPieMenuLand->findChild<PieSlice>("Go Here", true))
        {
            slice->updateVisible();
            slice->updateEnabled();
            ssworld::Entry go;
            go.path    = kGoHere;
            go.label   = slice->getLabel();
            go.visible = slice->getVisible();
            go.enabled = slice->getEnabled();
            all.push_back(go);
            s->goHere = slice->getHandle();
        }
    explain(s, all, object);
    const bool      person = kind == ssworld::Kind::Person || kind == ssworld::Kind::PersonAttachment;
    ssperson::Facts facts;
    if (person)
        facts = SSNewUIPerson::facts(s->who, ssperson::List::Chat, s->hasHistory);
    std::vector<Row> rows = ssworld::menu(kind, all, person ? &facts : nullptr);
    finish(rows, s->who);
    if (rows.empty())
    {
        s->items.swap(shown);
        s->goHere = shownGoHere;
        return false;
    }
    s->rows = std::move(rows);
    return true;
}

// The open menu's rows read again (the selection's properties arrived, or a while passed): the submenus
// that are still there stay open; placed again only where something changed.
void refreshRows(State* s)
{
    if (!readRows(s))
        return; // (the classic menu offers nothing now: the rows shown stay, each asks again when picked)
    while (!s->open.empty() && !ssworld::rowsAt(s->rows, s->open, s->open.size()))
        s->open.pop_back();
    layout(s);
}
} // namespace

bool SSNewUIWorldMenu::sync()
{
    State* s = gState;
    if (!alive(s))
        return false;
    if (!s->pending.empty())   // the rows picked since the last sync, outside any event dispatch
    {
        std::vector<Row> picked;
        picked.swap(s->pending);
        for (const Row& row : picked)
            perform(s, row);
    }
    if (s->isOpen && (!inWorld() || SSCameraMode::active() || SLVideoStudio::active()))
        closeAll(s);
    if (s->isOpen)
    {
        // the window resized or the UI scale changed: placed again (at the same place in dp)
        if (const Rml::Vector2i dims = s->context->GetDimensions(); dims != s->dims || ratioOf(s) != s->ratio)
        {
            s->dims   = dims;
            s->ratio  = ratioOf(s);
            s->placed = false;
        }
        const F64 now = LLTimer::getTotalSeconds();
        if (s->stale || now >= s->nextRows)
        {
            s->stale    = false;
            s->nextRows = now + kRowsPeriod;
            refreshRows(s);
        }
        if (now >= s->nextNames)
        {
            s->nextNames = now + kNamePeriod;
            names(s);
        }
        if (!s->placed)
            layout(s);
        if (s->raise)
        {
            s->raise = false;
            s->doc->PullToFront(); // over the windows and the cards; never focused
        }
    }
    const bool changed = s->changed;
    s->changed         = false;
    return changed;
}
