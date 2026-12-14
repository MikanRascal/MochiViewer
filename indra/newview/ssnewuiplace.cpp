// #703 The place field (ssnewuiplace.h; board 1c, decision 1.1).
#include "llviewerprecompiledheaders.h"
#include "ssnewuiplace.h"
#include "ssnewuifieldfocus.h" // leaving a field as a click elsewhere does
#include "ssnewuiplacelist.h"

#include "llagent.h"
#include "llagentui.h"
#include "llclipboard.h"
#include "llfavoritesbar.h"     // LLFavoritesOrderStorage: the favourites' order
#include "llfloaterreg.h"
#include "llfocusmgr.h"
#include "llinventorymodel.h"
#include "llinventoryfunctions.h" // LLIsType
#include "llinventoryobserver.h"
#include "llkeyboard.h"
#include "lllandmark.h"
#include "lllandmarkactions.h"
#include "lllandmarklist.h"
#include "llnavigationbar.h"
#include "llparcel.h"
#include "ssnewuikitvalues.h"
#include "ssnewuinotices.h"
#include "llslurl.h"
#include "llstartup.h"
#include "llteleporthistorystorage.h"
#include "llviewerinventory.h"
#include "llviewerparcelmgr.h"
#include "llviewerregion.h"
#include "llfloaterworldmap.h"
#include "llworldmap.h"
#include "llworldmapmessage.h"
#include "rlvactions.h"
#include "slkeycommands.h"

#include <RmlUi/Core/Context.h>
#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Element.h>
#include <RmlUi/Core/ElementDocument.h>
#include <RmlUi/Core/Elements/ElementFormControlInput.h>
#include <RmlUi/Core/StringUtilities.h>

#include <algorithm>
#include <map>
#include <new>
#include <set>
#include <vector>

namespace
{
// A row as the document draws it (ssplace::Row with its icon).
struct PlacePart
{
    std::string text;
    bool        hit = false;
};
struct PlaceRow
{
    int                    kind = 0; // ssplace::Kind
    std::string            label, icon = "none", path; // a bound decorator is never empty ('decorator: ;')
    std::vector<PlacePart> parts;
};

constexpr size_t kMaxIndexed   = 50000; // landmarks and favourites read per index (review I5: far past any real inventory)
constexpr size_t kMaxVisited   = 200;  // places visited looked at for the ranked list, newest first
constexpr double kIndexGap     = 2.0;  // s between two indexes while the field is open
constexpr double kRegionDelay  = 0.35; // s after the last letter before the grid is asked for a region
constexpr double kRegionWait   = 4.0;  // s the grid's answer is waited for
constexpr double kStarHold     = 10.0; // s the star shows what a click did while the inventory catches up
constexpr int    kMenuNone = 0, kMenuChip = 1, kMenuRow = 2;

// The inventory changes that can change the index or the star (ssplace::indexMayChange): marks them.
struct LandmarkWatch final : public LLInventoryObserver
{
    void changed(U32 mask) override;
};

struct Indexed
{
    std::string name, path;
    LLUUID      item, asset;
};

struct State
{
    Rml::DataModelHandle  model;
    Rml::ElementDocument* doc   = nullptr;
    LLFocusableElement*   input = nullptr;
    LandmarkWatch*        watch = nullptr;
    // the document's variables
    bool                  shown = false; // placeOpen
    std::string           text;          // placeText (the field's value)
    std::vector<PlaceRow> view;          // placeRows
    int                   sel   = -1;    // placeSel
    int                   star  = 1;     // placeStar: ssplace::Star as int (0 hidden, 1 hollow, 2 filled)
    std::string           starTip = "Add this place to your favourites";
    bool                  menuShown = false;
    std::vector<std::string> menuRows;
    // the field
    std::string               original, lastText, query;
    std::vector<ssplace::Row> rows;
    bool                      chosen = false, showAll = false, focusWanted = false, focused = false, changed = false;
    ssplace::Slurl            slurl;
    bool                      isSlurl = false;
    // the index (landmarks, favourites) and the places visited (read on open)
    bool                      favDirty = true, lmDirty = true; // marked by the inventory (favourites / landmarks)
    double                    indexedAt = -1.0;
    std::vector<Indexed>      favourites, landmarks;
    std::vector<ssplace::Place> favPlaces, lmPlaces, visited;
    std::vector<LLVector3d>   visitedPos;
    // the grid's region names for the typed text
    std::string               regionAsked, regionWanted;
    double                    regionAt = 0.0, regionSince = 0.0;
    bool                      regionPending = false;
    std::vector<ssplace::Place> regions;
    // the star
    ssplace::StarGate         gate;
    S32                       parcelLocalId = -1;
    U64                       regionHandle  = 0;
    bool                      favouriteHere = false;
    double                    starHeldUntil = 0.0;
    // the star's last click while its result is held (review I3): what the star shows, the favourite it
    // made (known once the inventory answers) or moved, and where a moved one came from (for its return)
    bool                      heldFilled = false;
    LLUUID                    heldItem, heldParent, heldTo;
    S32                       heldOrder = -1;
    bool                      favoriteCreatePending = false; // accepted unknown ID never expires into another create
    U32                       clickToken = 0; // each star click's own: a late create / copy answer of an older click is not adopted
    double                    nextSlow      = 0.0;
    // the open menu
    int                       menuKind = kMenuNone, menuRow = -1;
    // where the field, the list and the menu stand (bound styles, "12dp"): set before they are shown
    std::string               placeFieldL = "0dp", placeFieldT = "0dp", placeFieldW = "0dp";
    std::string               placePopL = "0dp", placePopW = "0dp", placePopT = "0dp", placePopB = "auto";
    std::string               placeMenuL = "0dp", placeMenuT = "0dp";
    bool                      atBottom = false;
};
State* gPlace = nullptr;

void LandmarkWatch::changed(U32 mask)
{
    State* s = gPlace;
    if (!s || (s->favDirty && s->lmDirty && s->gate.dirty))
        return; // (marked already)
    const bool internalOnly = !(mask & ~(LLInventoryObserver::INTERNAL | LLInventoryObserver::REBUILD | LLInventoryObserver::SORT));
    const bool labelOnly    = !(mask & (LLInventoryObserver::ADD | LLInventoryObserver::REMOVE | LLInventoryObserver::STRUCTURE));
    if (internalOnly)
        return;
    const LLUUID landmarks = gInventory.findCategoryUUIDForType(LLFolderType::FT_LANDMARK);
    const LLUUID favorites = gInventory.findCategoryUUIDForType(LLFolderType::FT_FAVORITE);
    for (const LLUUID& id : gInventory.getChangedIDs())
    {
        bool item = false, folder = false, gone = false;
        if (const LLViewerInventoryItem* it = gInventory.getItem(id))
            item = it->getType() == LLAssetType::AT_LANDMARK;
        else if (gInventory.getCategory(id))
            folder = id == landmarks || id == favorites || gInventory.isObjectDescendentOf(id, landmarks) ||
                     gInventory.isObjectDescendentOf(id, favorites);
        else
            gone = (mask & LLInventoryObserver::REMOVE) != 0;
        if (ssplace::indexMayChange(item, folder, gone, labelOnly, false))
        {
            s->favDirty = s->lmDirty = true;
            s->gate.mark();
            return;
        }
    }
}

const char* iconOf(ssplace::Kind kind)
{
    switch (kind)
    {
        case ssplace::Kind::Favourite: return "llimage(NewUI_StarFilled_Icon solid)";
        case ssplace::Kind::Landmark:  return "llimage(NewUI_Place_Icon solid)";
        case ssplace::Kind::Recent:    return "llimage(NewUI_Recent_Icon solid)";
        case ssplace::Kind::Region:    return "llimage(NewUI_Region_Icon solid)";
        case ssplace::Kind::Search:    return "llimage(NewUI_Search_Icon solid)";
        case ssplace::Kind::Slurl:     return "llimage(NewUI_ArrowRight_Icon solid)";
        case ssplace::Kind::More:      return "llimage(NewUI_ChevronDown_Icon solid)";
        case ssplace::Kind::Heading:   break;
    }
    return "none";
}

void dirty(State* s, const char* name)
{
    s->model.DirtyVariable(name);
    s->changed = true;
}

// The rows as drawn, the highlight kept on its row (a region came, the index changed).
void publish(State* s, std::vector<ssplace::Row> rows, int highlight)
{
    s->rows = std::move(rows);
    s->sel  = highlight;
    s->view.clear();
    for (const ssplace::Row& r : s->rows)
    {
        PlaceRow v;
        v.kind  = int(r.kind);
        v.label = r.label;
        v.icon  = iconOf(r.kind);
        v.path = r.path;
        for (const slcmd::Part& p : r.parts)
            v.parts.push_back({ p.text, p.hit });
        s->view.push_back(std::move(v));
    }
    dirty(s, "placeRows");
    dirty(s, "placeSel");
}

std::string hereRegion()
{
    LLViewerRegion* region = gAgent.getRegion();
    return region ? region->getName() : std::string();
}

void setStar(State* s, ssplace::Star star)
{
    const int value = int(star);
    if (value == s->star)
        return;
    s->star    = value;
    s->starTip = star == ssplace::Star::Filled ? "This place is a favourite (click to move it to Landmarks)" : "Add this place to your favourites";
    dirty(s, "placeStar");
    dirty(s, "placeStarTip");
}

// The favourites that are where you are (their landmark's position in your parcel), each with its squared
// distance from you, in the favourites' order. A landmark whose position has not loaded yet is asked for
// (gLandmarkList) and counted on a later look.
struct Here
{
    LLUUID item;
    double distance2 = 0.0;
};
std::vector<Here> favouritesHere(const State* s)
{
    std::vector<Here> out;
    const LLVector3d me = gAgent.getPositionGlobal();
    for (const Indexed& f : s->favourites)
        if (LLLandmark* lm = gLandmarkList.getAsset(f.asset))
        {
            LLVector3d pos;
            if (lm->getGlobalPos(pos) && LLViewerParcelMgr::getInstance()->inAgentParcel(pos))
                out.push_back({ f.item, (pos - me).magVecSquared() });
        }
    return out;
}

bool held(const State* s, double now) { return s->favoriteCreatePending || now < s->starHeldUntil; }

void starLook(State* s, double now)
{
    if (held(s, now))
        return;
    s->favouriteHere = !favouritesHere(s).empty();
    setStar(s, ssplace::starOf(RlvActions::canShowLocation(), s->favouriteHere));
}

// An item moved out of a folder: where it was, to send it back (Undo, a click on the hollow star while
// held) in its place in the favourites' order (review m10).
struct Moved
{
    LLUUID item, parent, to; // the item, the folder it came from, the folder the unstar put it in
    S32    order = -1;
};

// Where an item is now, for ssplace::mayMove: in Favorites (or a folder under it), directly in `landmarks`,
// in the Trash.
void whereIs(const LLViewerInventoryItem* item, const LLUUID& landmarks, bool& inFavourites, bool& directlyInLandmarks, bool& inTrash)
{
    const LLUUID favourites = gInventory.findCategoryUUIDForType(LLFolderType::FT_FAVORITE);
    const LLUUID trash      = gInventory.findCategoryUUIDForType(LLFolderType::FT_TRASH);
    const LLUUID parent     = item->getParentUUID();
    inFavourites        = favourites.notNull() && (parent == favourites || gInventory.isObjectDescendentOf(item->getUUID(), favourites));
    directlyInLandmarks = landmarks.notNull() && parent == landmarks;
    inTrash             = trash.notNull() && (parent == trash || gInventory.isObjectDescendentOf(item->getUUID(), trash));
}

// An unstar: `id` into the Landmarks folder, only while it is a favourite (ssplace::mayMove; fix round 2:
// a favourite the person filed elsewhere or deleted meanwhile is left alone). False, and nothing moved,
// when the folder or the item is missing or it may not move (no note then claims a move).
bool moveTo(const LLUUID& id, LLFolderType::EType type, Moved& was)
{
    const LLUUID           folder = gInventory.findCategoryUUIDForType(type);
    LLViewerInventoryItem* item   = gInventory.getItem(id);
    if (folder.isNull() || !gInventory.getCategory(folder) || !item || item->getParentUUID() == folder)
        return false;
    bool inFavourites = false, directly = false, inTrash = false;
    whereIs(item, folder, inFavourites, directly, inTrash);
    if (!ssplace::mayMove(ssplace::Move::Unstar, inFavourites, directly, inTrash))
        return false;
    was.item   = id;
    was.parent = item->getParentUUID();
    was.to     = folder;
    was.order  = LLFavoritesOrderStorage::instance().getSortIndex(id);
    gInventory.changeItemParent(item, folder, false);
    return true;
}

// Back where it was (Undo, a click on the held hollow star): its old folder and its old place in the
// favourites' order, only while it is still exactly where the unstar put it (ssplace::mayMove: never out
// of a folder the person moved it to, never out of the Trash). False when it stays.
bool moveBack(const Moved& was)
{
    LLViewerInventoryItem* item = gInventory.getItem(was.item);
    if (!item || was.parent.isNull() || was.to.isNull() || !gInventory.getCategory(was.parent))
        return false;
    bool inFavourites = false, directly = false, inTrash = false;
    whereIs(item, was.to, inFavourites, directly, inTrash);
    if (!ssplace::mayMove(ssplace::Move::Back, inFavourites, directly, inTrash))
        return false;
    gInventory.changeItemParent(item, was.parent, false);
    if (was.order >= 0)
        LLFavoritesOrderStorage::instance().setSortIndex(item, was.order);
    return true;
}

// The note's Undo: back, or a note that it stayed (the person moved it on meanwhile).
void undoNote(const Moved& was, const std::string& name)
{
    if (!moveBack(was))
        SSNewUINotices::instance().note("place-undo", "\xe2\x80\x9c" + name + "\xe2\x80\x9d was moved since; it stays where it is");
}

// Teleports to a region's name (with a position), as the classic location field does: the grid looks
// the name up, then the agent teleports (RLVa's restrictions there).
void goToRegion(const std::string& region, const LLVector3& at)
{
    if (region.empty())
        return;
    LLNavigationBar::getInstance()->navigateTo(LLSLURL(region, at).getSLURLString());
}

bool plausibleRegion(const std::string& q)
{
    if (q.size() < 3 || q.size() > 64)
        return false;
    for (char c : q)
        if (c == '/' || c == ':' || static_cast<unsigned char>(c) < 0x20)
            return false;
    return true;
}

// The field over the chip to the left pill's end (Home, the star and the pins covered, nothing moves;
// 22 dp, centred in the pill), the list under the pill (4 dp below it, above it at the bottom edge), as
// wide as the pill and at least 320 dp, on the window (board 1c).
void place(State* s)
{
    Rml::Element* chip = s->doc ? s->doc->GetElementById("place") : nullptr;
    Rml::Element* pill = s->doc ? s->doc->GetElementById("left") : nullptr;
    Rml::Context* ctx  = s->doc ? s->doc->GetContext() : nullptr;
    const float   dp   = ctx ? ctx->GetDensityIndependentPixelRatio() : 0.f;
    if (!chip || !pill || dp <= 0.f)
        return;
    const float pillL = pill->GetAbsoluteLeft() / dp, pillT = pill->GetAbsoluteTop() / dp;
    const float pillW = pill->GetOffsetWidth() / dp, pillH = pill->GetOffsetHeight() / dp;
    const float rootW = float(ctx->GetDimensions().x) / dp, rootH = float(ctx->GetDimensions().y) / dp;
    const int   fl    = int(chip->GetAbsoluteLeft() / dp + 0.5f);
    const int   ft    = int(pillT + (pillH - float(sskit::kControlDp)) * 0.5f + 0.5f);
    const int   fw    = std::max(60, int(pillL + pillW - float(sskit::kBarInsetDp) - float(fl) + 0.5f));
    const int   pw    = int(std::min(std::max(pillW, 320.f), std::max(200.f, rootW - 8.f)) + 0.5f);
    const int   pl    = int(std::clamp(pillL, 4.f, std::max(4.f, rootW - float(pw) - 4.f)) + 0.5f);
    const int   pt    = s->atBottom ? int(rootH - pillT + 4.f + 0.5f) : int(pillT + pillH + 4.f + 0.5f);
    const auto  set   = [s](std::string& var, const std::string& value, const char* name)
    {
        if (var != value)
        {
            var = value;
            dirty(s, name);
        }
    };
    const auto dpOf = [](int v) { return std::to_string(v) + "dp"; };
    set(s->placeFieldL, dpOf(fl), "placeFieldL");
    set(s->placeFieldT, dpOf(ft), "placeFieldT");
    set(s->placeFieldW, dpOf(fw), "placeFieldW");
    set(s->placePopL, dpOf(pl), "placePopL");
    set(s->placePopW, dpOf(pw), "placePopW");
    set(s->placePopT, s->atBottom ? std::string("auto") : dpOf(pt), "placePopT");
    set(s->placePopB, s->atBottom ? dpOf(pt) : std::string("auto"), "placePopB");
}
} // namespace

SSNewUIPlace& SSNewUIPlace::instance()
{
    static SSNewUIPlace place;
    return place;
}

void SSNewUIPlace::bind(Rml::DataModelConstructor& bar)
{
    if (!gPlace)
        gPlace = new (std::nothrow) State();
    State* s = gPlace;
    if (!s)
        return;
    if (auto p = bar.RegisterStruct<PlacePart>())
    {
        p.RegisterMember("text", &PlacePart::text);
        p.RegisterMember("hit", &PlacePart::hit);
    }
    bar.RegisterArray<std::vector<PlacePart>>();
    if (auto r = bar.RegisterStruct<PlaceRow>())
    {
        r.RegisterMember("kind", &PlaceRow::kind);
        r.RegisterMember("label", &PlaceRow::label);
        r.RegisterMember("icon", &PlaceRow::icon);
        r.RegisterMember("path", &PlaceRow::path);
        r.RegisterMember("parts", &PlaceRow::parts);
    }
    bar.RegisterArray<std::vector<PlaceRow>>();
    bar.Bind("placeOpen", &s->shown);
    bar.Bind("placeText", &s->text);
    bar.Bind("placeRows", &s->view);
    bar.Bind("placeSel", &s->sel);
    bar.Bind("placeStar", &s->star);
    bar.Bind("placeStarTip", &s->starTip);
    bar.Bind("placeMenuOpen", &s->menuShown);
    bar.Bind("placeMenuRows", &s->menuRows);
    bar.Bind("placeFieldL", &s->placeFieldL);
    bar.Bind("placeFieldT", &s->placeFieldT);
    bar.Bind("placeFieldW", &s->placeFieldW);
    bar.Bind("placePopL", &s->placePopL);
    bar.Bind("placePopW", &s->placePopW);
    bar.Bind("placePopT", &s->placePopT);
    bar.Bind("placePopB", &s->placePopB);
    bar.Bind("placeMenuL", &s->placeMenuL);
    bar.Bind("placeMenuT", &s->placeMenuT);
    bar.BindEventCallback("placePick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                          { if (!a.empty()) SSNewUIPlace::instance().pick(a[0].Get<int>()); });
    bar.BindEventCallback("placeClose", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSNewUIPlace::instance().close(); });
    bar.BindEventCallback("placeStarClick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&) { SSNewUIPlace::instance().starClick(); });
    bar.BindEventCallback("placeMenuPick", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList& a)
                          { if (!a.empty()) SSNewUIPlace::instance().menuPick(a[0].Get<int>()); });
    bar.BindEventCallback("placeMenuClose", [](Rml::DataModelHandle, Rml::Event&, const Rml::VariantList&)
                          {
                              if (State* st = gPlace)
                              {
                                  st->menuShown = false;
                                  st->menuKind  = kMenuNone;
                                  dirty(st, "placeMenuOpen");
                              }
                          });
}

void SSNewUIPlace::start(const Rml::DataModelHandle& bar, LLFocusableElement* input)
{
    State* s = gPlace;
    if (!s)
        return;
    s->model = bar;
    s->input = input;
    s->favDirty = s->lmDirty = true;
    s->gate  = ssplace::StarGate();
    if (!s->watch)
    {
        s->watch = new (std::nothrow) LandmarkWatch();
        if (s->watch)
            gInventory.addObserver(s->watch);
    }
}

void SSNewUIPlace::stop()
{
    State* s = gPlace;
    if (!s)
        return;
    if (s->watch)
    {
        gInventory.removeObserver(s->watch);
        delete s->watch;
    }
    delete s;
    gPlace = nullptr;
}

void SSNewUIPlace::setDocument(Rml::ElementDocument* bar)
{
    if (State* s = gPlace)
    {
        if (s->shown)
            close();
        s->doc = bar;
    }
}

bool SSNewUIPlace::isOpen() const { return gPlace && gPlace->shown; }

bool SSNewUIPlace::takesKey(KEY key, MASK mask)
{
    return key != KEY_NONE && SLKeyCommands::instance().matches("place_field", key, mask);
}

// The landmarks and favourites read again: names, folders and asset ids only (no asset loads). Called on
// open and while open when the inventory marked it, at most every kIndexGap; never per keystroke.
void SSNewUIPlace::reindex(bool withLandmarks)
{
    State* s = gPlace;
    if (!s)
        return;
    try
    {
        std::vector<Indexed> favourites, landmarks;
        const LLUUID         favFolder = gInventory.findCategoryUUIDForType(LLFolderType::FT_FAVORITE);
        const LLUUID         lmFolder  = gInventory.findCategoryUUIDForType(LLFolderType::FT_LANDMARK);
        LLIsType             isLandmark(LLAssetType::AT_LANDMARK);
        if (favFolder.notNull())
        {
            LLInventoryModel::cat_array_t  cats;
            LLInventoryModel::item_array_t items;
            gInventory.collectDescendentsIf(favFolder, cats, items, LLInventoryModel::EXCLUDE_TRASH, isLandmark);
            std::vector<std::pair<S32, LLViewerInventoryItem*>> ordered;
            for (const auto& item : items)
                if (item && !item->getIsLinkType() && ordered.size() < kMaxIndexed) // (a link is not a landmark: decision 1.1)
                    ordered.emplace_back(LLFavoritesOrderStorage::instance().getSortIndex(item->getUUID()), item.get());
            std::stable_sort(ordered.begin(), ordered.end(), [](const auto& a, const auto& b) { return a.first < b.first; });
            for (const auto& [order, item] : ordered)
                favourites.push_back({ item->getName(), "Favourites", item->getUUID(), item->getAssetUUID() });
        }
        if (withLandmarks && lmFolder.notNull())
        {
            LLInventoryModel::cat_array_t  cats;
            LLInventoryModel::item_array_t items;
            gInventory.collectDescendentsIf(lmFolder, cats, items, LLInventoryModel::EXCLUDE_TRASH, isLandmark);
            std::map<LLUUID, std::string> paths; // each folder's path, found once
            for (const auto& item : items)
            {
                if (landmarks.size() >= kMaxIndexed)
                    break;
                if (!item || item->getIsLinkType())
                    continue;
                const LLUUID parent = item->getParentUUID();
                auto         found  = paths.find(parent);
                if (found == paths.end())
                {
                    std::vector<std::string> chain;
                    for (LLUUID at = parent; at.notNull() && at != lmFolder && chain.size() < 8;)
                    {
                        const LLViewerInventoryCategory* cat = gInventory.getCategory(at);
                        if (!cat)
                            break;
                        chain.insert(chain.begin(), cat->getName());
                        at = cat->getParentUUID();
                    }
                    found = paths.emplace(parent, slcmd::landmarkPath(chain, false)).first;
                }
                landmarks.push_back({ item->getName(), found->second, item->getUUID(), item->getAssetUUID() });
            }
        }
        // the names folded once here, not per keystroke (review I5); a place's target for the dedupe of a
        // favourite and the landmark it came from (review m6)
        const auto placeOf = [](const Indexed& i)
        {
            ssplace::Place p;
            p.name   = i.name;
            p.path   = i.path;
            p.key    = i.item.asString();
            p.target = i.asset.asString();
            p.folded     = ssplace::foldName(i.name);
            p.foldedPath = ssplace::foldName(i.path);
            return p;
        };
        s->favourites.swap(favourites);
        s->favPlaces.clear();
        for (const Indexed& f : s->favourites)
            s->favPlaces.push_back(placeOf(f));
        s->favDirty = false;
        if (withLandmarks)
        {
            s->landmarks.swap(landmarks);
            s->lmPlaces.clear();
            for (const Indexed& l : s->landmarks)
                s->lmPlaces.push_back(placeOf(l));
            s->lmDirty = false;
        }
        ssplace::markShadowed(s->favPlaces, s->lmPlaces); // a favourite's original once, here, not per key
        s->indexedAt = LLTimer::getTotalSeconds();
    }
    catch (const std::bad_alloc&)
    {
        // keep the previous index
    }
}

// `e` is the field, its list, its menu or the menu's scrim (whose own click closes the menu alone).
static bool inPlace(const State* s, Rml::Element* e)
{
    for (; s && e && e->GetOwnerDocument() == s->doc && e != s->doc; e = e->GetParentNode())
    {
        const std::string& id = e->GetId();
        if (id == "placefield" || id == "placepop" || id == "placemenu" || id == "placemenuscrim")
            return true;
    }
    return false;
}

bool SSNewUIPlace::open(const std::string& name)
{
    State* s = gPlace;
    if (!s || !s->doc || !RlvActions::canShowLocation())
        return false; // RLVa hides the location: the field does not open (decision 1.1)
    // not before login (final A-I2): LLTeleportHistoryStorage made now has no account's path; it would
    // outlive the login and overwrite the account's teleport_history.txt at the first location change
    if (LLStartUp::getStartupState() < STATE_STARTED)
        return false;
    if (s->favDirty || s->lmDirty)
        reindex(true); // the landmarks only now the field opens (review m8)
    // the places visited, newest first (the persistent teleport history), each marked when it is here
    s->visited.clear();
    s->visitedPos.clear();
    const auto& items = LLTeleportHistoryStorage::getInstance()->getItems();
    for (auto it = items.rbegin(); it != items.rend() && s->visited.size() < kMaxVisited; ++it)
    {
        ssplace::Place p;
        p.name = it->mTitle;
        p.path = "Teleport history";
        p.key  = std::to_string(s->visitedPos.size());
        p.here = LLViewerParcelMgr::getInstance()->inAgentParcel(it->mGlobalPos);
        s->visited.push_back(std::move(p));
        s->visitedPos.push_back(it->mGlobalPos);
    }
    s->shown        = true;
    s->original     = name;
    s->text         = name;
    s->lastText     = name;
    s->query.clear();
    s->chosen       = false;
    s->showAll      = false;
    s->isSlurl      = false;
    s->focusWanted  = true;
    s->focused      = false;
    s->regions.clear();
    s->regionPending = false;
    s->regionWanted.clear();
    s->menuShown = false;
    s->menuKind  = kMenuNone;
    publish(s, ssplace::emptyList(s->favPlaces, s->visited, false), -1);
    place(s); // where it stands from its first frame
    // over every document loaded after the bar's (a docked People, a card, a window): its list and its
    // scrim are seen and take the presses outside it (final A-I1)
    s->doc->PullToFront();
    dirty(s, "placeOpen");
    dirty(s, "placeText");
    dirty(s, "placeMenuOpen");
    return true;
}

bool SSNewUIPlace::typing() const
{
    const State* s = gPlace;
    if (!s || !s->shown || !s->doc || !s->input || gFocusMgr.getKeyboardFocus() != s->input)
        return false;
    Rml::Context*       context = s->doc->GetContext();
    const Rml::Element* focus   = context ? context->GetFocusElement() : nullptr;
    return focus && focus->GetOwnerDocument() == s->doc && focus->GetId() == "address";
}

bool SSNewUIPlace::closeUnless(Rml::Element* hover)
{
    State* s = gPlace;
    if (!s || !s->shown || inPlace(s, hover))
        return false;
    close();
    return true;
}

void SSNewUIPlace::close()
{
    State* s = gPlace;
    if (!s || !s->shown)
        return;
    s->shown       = false;
    s->focusWanted = false;
    s->focused     = false;
    s->text        = s->original; // the name back
    s->regionPending = false;
    s->menuShown = false;
    s->menuKind  = kMenuNone;
    if (s->doc)
        if (Rml::Element* field = s->doc->GetElementById("address"))
            ssnewui::leaveField(field);
    if (s->input && gFocusMgr.getKeyboardFocus() == s->input)
        gFocusMgr.setKeyboardFocus(nullptr); // the keys back to the world
    dirty(s, "placeOpen");
    dirty(s, "placeText");
    dirty(s, "placeMenuOpen");
}

// The list for the field's text as it is now: the short list, a SLURL's row or the ranked list (rows
// from the index and the history read on open; no inventory walk here).
void SSNewUIPlace::textChanged()
{
    State* s = gPlace;
    if (!s)
        return;
    s->lastText = s->text;
    s->query    = ssplace::queryOf(s->text, s->original);
    s->chosen   = false;
    s->regions.clear();
    s->regionPending = false;
    s->regionWanted.clear();
    s->isSlurl = !s->query.empty() && ssplace::parseSlurl(s->query, s->slurl);
    if (s->query.empty())
        publish(s, ssplace::emptyList(s->favPlaces, s->visited, s->showAll), -1);
    else if (s->isSlurl)
        publish(s, ssplace::slurlList(s->slurl, hereRegion()), 0);
    else
    {
        auto rows = ssplace::typedList(s->query, s->favPlaces, s->lmPlaces, s->visited, s->regions);
        const int first = ssplace::initialHighlight(rows, true);
        publish(s, std::move(rows), first);
        if (plausibleRegion(s->query) && gAgent.getRegion())
        {
            s->regionWanted  = s->query;
            s->regionAt      = LLTimer::getTotalSeconds() + kRegionDelay;
            s->regionPending = true; // (until it answers, Enter on the search row with no place matched goes to the region by name)
        }
    }
}

// The list again with the same text (a region came, the index changed): the highlight stays on its row.
void SSNewUIPlace::refresh()
{
    State* s = gPlace;
    if (!s || !s->shown)
        return;
    std::vector<ssplace::Row> rows;
    if (s->query.empty())
        rows = ssplace::emptyList(s->favPlaces, s->visited, s->showAll);
    else if (s->isSlurl)
        rows = ssplace::slurlList(s->slurl, hereRegion());
    else
        rows = ssplace::typedList(s->query, s->favPlaces, s->lmPlaces, s->visited, s->regions);
    // on its row; a late region that matches in full takes the light while the arrows were not used
    const int kept = ssplace::highlightAfter(s->rows, s->sel, s->chosen, rows, s->query);
    publish(s, std::move(rows), kept);
}

void SSNewUIPlace::pick(int row)
{
    State* s = gPlace;
    if (!s || !s->shown || row < 0 || size_t(row) >= s->rows.size())
        return;
    const ssplace::Row r = s->rows[size_t(row)];
    switch (r.kind)
    {
        case ssplace::Kind::Heading:
            return;
        case ssplace::Kind::More:
            s->showAll = true; // the list grows; the field keeps the keyboard (the press on the row took its focus)
            refresh();
            if (s->doc)
                if (Rml::Element* field = s->doc->GetElementById("address"))
                    field->Focus();
            return;
        case ssplace::Kind::Favourite:
        case ssplace::Kind::Landmark:
        {
            LLViewerInventoryItem* item = gInventory.getItem(LLUUID(r.key));
            const LLUUID           asset = item && item->getType() == LLAssetType::AT_LANDMARK ? item->getAssetUUID() : LLUUID::null;
            close();
            if (asset.notNull())
                gAgent.teleportViaLandmark(asset); // RLVa's @tplm checked inside
            return;
        }
        case ssplace::Kind::Recent:
        {
            const size_t i = size_t(std::max(0, std::atoi(r.key.c_str())));
            const bool   ok = i < s->visitedPos.size();
            const LLVector3d at = ok ? s->visitedPos[i] : LLVector3d();
            close();
            if (ok)
                gAgent.teleportViaLocation(at); // RLVa's @tploc checked inside
            return;
        }
        case ssplace::Kind::Region:
        {
            const std::string name = r.key;
            close();
            goToRegion(name, LLVector3(128.f, 128.f, 0.f));
            return;
        }
        case ssplace::Kind::Slurl:
        {
            const ssplace::Slurl at     = s->slurl;
            const std::string    region = at.here ? hereRegion() : at.region;
            close();
            goToRegion(region, LLVector3(at.x, at.y, at.z));
            return;
        }
        case ssplace::Kind::Search:
        {
            const std::string text = s->query;
            close();
            LLFloaterReg::showInstance("search", LLSD().with(0, std::string()).with(1, text));
            return;
        }
    }
}

bool SSNewUIPlace::key(KEY key, MASK mask)
{
    State* s = gPlace;
    if (!s || !s->shown)
        return false;
    if (s->menuShown && key == KEY_ESCAPE)
    {
        s->menuShown = false;
        s->menuKind  = kMenuNone;
        dirty(s, "placeMenuOpen");
        return true;
    }
    switch (key)
    {
        case KEY_ESCAPE:
            close(); // the field and its list are one level (rule 2.7)
            return true;
        case KEY_UP:
        case KEY_DOWN:
        {
            if (mask & (MASK_CONTROL | MASK_ALT))
                return true;
            const int next = ssplace::step(s->rows, s->sel, key == KEY_DOWN ? +1 : -1);
            if (next != s->sel)
            {
                s->sel    = next;
                s->chosen = next >= 0;
                dirty(s, "placeSel");
            }
            return true;
        }
        case KEY_RETURN:
        {
            if (s->text != s->lastText)
                textChanged(); // (typed this frame)
            const ssplace::Enter e = ssplace::enterTarget(s->rows, s->sel, s->chosen, s->query, s->regionPending);
            if (e.regionByName)
            {
                const std::string name = s->query;
                close();
                LLNavigationBar::getInstance()->navigateTo(name); // the classic location field's way (RLVa there)
            }
            else if (e.row >= 0)
                pick(e.row);
            else if (s->query.empty())
                close(); // the name untouched: nothing to go to
            return true;
        }
        case KEY_TAB:
            return true; // nothing else on the bar takes the keyboard
        default:
            return false;
    }
}

void SSNewUIPlace::starClick()
try
{
    State* s = gPlace;
    if (!s || LLStartUp::getStartupState() < STATE_STARTED) return;
    if (s->favoriteCreatePending && s->heldItem.notNull() && gInventory.getItem(s->heldItem))
        s->favoriteCreatePending = false;
    if (s->favoriteCreatePending) return; // unknown/missing-model accepted prefix never expires
    if (s->shown)
        close();
    const bool   shown = RlvActions::canShowLocation();
    const double now   = LLTimer::getTotalSeconds();
    // while the last click's result is held, a click acts on what the star shows (review I3)
    ssplace::StarHeld hold;
    hold.on        = held(s, now);
    hold.filled    = s->heldFilled;
    hold.itemKnown = s->heldItem.notNull() && gInventory.getItem(s->heldItem);
    if (!hold.on && (s->favDirty || s->lmDirty))
        reindex(true);
    const std::vector<Here> here = hold.on ? std::vector<Here>() : favouritesHere(s);
    // a landmark of this place in the Landmarks folder (looked at on this click only; never a link)
    LLViewerInventoryItem* elsewhere = nullptr;
    // (only landmarks whose position is loaded already: no asset requests for a whole folder; fix round 2)
    for (const Indexed& l : hold.on ? std::vector<Indexed>() : s->landmarks)
        if (LLLandmark* lm = gLandmarkList.assetExists(l.asset) ? gLandmarkList.getAsset(l.asset) : nullptr)
        {
            LLVector3d pos;
            if (lm->getGlobalPos(pos) && LLViewerParcelMgr::getInstance()->inAgentParcel(pos))
                if (LLViewerInventoryItem* item = gInventory.getItem(l.item); item && !item->getIsLinkType())
                {
                    elsewhere = item;
                    break;
                }
        }
    const bool   canCopy   = elsewhere && elsewhere->getPermissions().allowCopyBy(gAgent.getID());
    const LLUUID favFolder = gInventory.findCategoryUUIDForType(LLFolderType::FT_FAVORITE);
    const auto   holdAs    = [s, now](bool filled, const LLUUID& item)
    {
        s->starHeldUntil = now + kStarHold;
        s->heldFilled    = filled;
        s->heldItem      = item;
        setStar(s, filled ? ssplace::Star::Filled : ssplace::Star::Hollow);
        s->favDirty = s->lmDirty = true;
        s->gate.mark();
    };
    // the favourite made or copied, once the inventory has it (a click on the filled star then unstars it);
    // only this click's answer (fix round 2: a late answer to an older click is not adopted)
    const U32  token = ++s->clickToken;
    const auto made  = [token](const LLUUID& id)
    {
        if (State* st = gPlace; st && st->clickToken == token && st->favoriteCreatePending && id.notNull())
        {
            st->heldItem = id;
            st->favoriteCreatePending = !gInventory.getItem(id);
        }
    };
    // unstar one favourite: `id`; the star stays filled while others remain for this parcel (review I4)
    const auto unstar = [s, &holdAs](const LLUUID& id, bool othersRemain)
    {
        Moved was;
        if (!moveTo(id, LLFolderType::FT_LANDMARK, was)) // never the Trash (the design owner, 2026-11-23)
        {
            s->starHeldUntil = 0.0; // not a favourite any more (filed elsewhere, deleted): the star shows what is there
            s->gate.mark();
            return;
        }
        const LLViewerInventoryItem* item = gInventory.getItem(id);
        const std::string            name = item ? item->getName() : std::string("the favourite");
        SSNewUINotices::instance().note("place-unstar", "Moved \xe2\x80\x9c" + name + "\xe2\x80\x9d to Landmarks", "Undo",
                                        [was, name] { undoNote(was, name); });
        if (othersRemain)
        {
            s->starHeldUntil = 0.0; // the others are real favourites with known places: the star shows them
            s->favDirty = s->lmDirty = true;
            s->gate.mark();
            return;
        }
        holdAs(false, id);
        s->heldParent = was.parent;
        s->heldTo     = was.to;
        s->heldOrder  = was.order;
    };
    switch (ssplace::starClick(shown, !here.empty(), elsewhere != nullptr, canCopy, hold))
    {
        case ssplace::StarDo::Nothing:
            return;
        case ssplace::StarDo::MakeFavourite:
        {
            if (favFolder.isNull() || !gInventory.getCategory(favFolder) || !gAgent.getRegion())
                return;
            std::string name, desc;
            LLAgentUI::buildLocationString(name, LLAgentUI::LOCATION_FORMAT_LANDMARK);
            LLAgentUI::buildLocationString(desc, LLAgentUI::LOCATION_FORMAT_FULL);
            // as createLandmarkHere(name, desc, folder), with a callback for the new item's id
            LLPointer<LLInventoryCallback> callback = new LLBoostFuncInventoryCallback(made);
            const LLUUID previousItem = s->heldItem;
            s->favoriteCreatePending = true;
            s->heldItem.setNull();
            const auto admission = create_inventory_item(gAgent.getID(), gAgent.getSessionID(), favFolder, LLTransactionID::tnull, name, desc, LLAssetType::AT_LANDMARK,
                                  LLInventoryType::IT_LANDMARK, NO_INV_SUBTYPE, PERM_ALL, callback);
            if (!admission.accepted())
            {
                s->favoriteCreatePending = false;
                s->heldItem = previousItem;
                inventory_operation_admitted(admission);
                return;
            }
            if (gPlace != s) return;
            holdAs(true, s->heldItem);
            SSNewUINotices::instance().note("place-star", "Added \xe2\x80\x9c" + name + "\xe2\x80\x9d to Favourites");
            return;
        }
        case ssplace::StarDo::CopyLandmark:
        {
            if (favFolder.isNull() || !gInventory.getCategory(favFolder) || elsewhere->getIsLinkType())
                return;
            const std::string name = elsewhere->getName();
            LLPointer<LLInventoryCallback> callback = new LLBoostFuncInventoryCallback(made);
            const LLUUID previousItem = s->heldItem;
            s->favoriteCreatePending = true;
            s->heldItem.setNull();
            const auto admission = copy_inventory_item(gAgent.getID(), elsewhere->getPermissions().getOwner(), elsewhere->getUUID(), favFolder, std::string(),
                                callback);
            if (!admission.accepted())
            {
                s->favoriteCreatePending = false;
                s->heldItem = previousItem;
                inventory_operation_admitted(admission);
                return;
            }
            if (gPlace != s) return;
            holdAs(true, s->heldItem);
            SSNewUINotices::instance().note("place-star", "Copied \xe2\x80\x9c" + name + "\xe2\x80\x9d to Favourites");
            return;
        }
        case ssplace::StarDo::MoveToLandmarks:
        {
            if (hold.on)
            {
                unstar(s->heldItem, false); // the one the last click made
                return;
            }
            // the nearest favourite of this place only (ties: the first in the favourites' order)
            std::vector<double> distances;
            for (const Here& h : here)
                distances.push_back(h.distance2);
            const int nearest = ssplace::nearestIndex(distances);
            if (nearest >= 0)
                unstar(here[size_t(nearest)].item, here.size() > 1);
            return;
        }
        case ssplace::StarDo::MoveBack:
        {
            Moved was;
            was.item   = s->heldItem;
            was.parent = s->heldParent;
            was.to     = s->heldTo;
            was.order  = s->heldOrder;
            if (moveBack(was))
                holdAs(true, was.item);
            else
                s->starHeldUntil = 0.0; // moved on meanwhile: the star shows what is there again
            return;
        }
    }
}

catch (const std::bad_alloc&)
{
    // Accepted pending state is intentionally retained if later UI publication fails.
    try
    {
        SSNewUINotices::instance().note("place-star-deferred",
            "Unable to update Favourites controls. Check inventory before trying again.");
    }
    catch (const std::bad_alloc&) {}
}

bool SSNewUIPlace::rightPress(Rml::Element* hover, float xDp, float yDp)
{
    State* s = gPlace;
    if (!s || !hover)
        return false;
    for (Rml::Element* e = hover; e && e != hover->GetOwnerDocument(); e = e->GetParentNode())
    {
        const std::string& id = e->GetId();
        int                kind = kMenuNone, row = -1;
        if (id == "placescrim")
        {
            close(); // outside the field and its list: it closes, the world's menu does not open
            return true;
        }
        if (id == "placemenu" || id == "placefield")
            return true;
        if (e->IsClassSet("prow"))
        {
            row = e->GetAttribute<int>("data-row", -1);
            if (row >= 0 && size_t(row) < s->rows.size() && s->rows[size_t(row)].kind == ssplace::Kind::Favourite)
                kind = kMenuRow;
            else
                return true; // a row without a menu
        }
        else if (id == "placepop")
            return true;
        else if (id == "place" && RlvActions::canShowLocation())
            kind = kMenuChip;
        else if (id == "place")
            return true;
        if (kind == kMenuNone)
            continue;
        s->menuKind = kind;
        s->menuRow  = row;
        s->menuRows = kind == kMenuChip ? std::vector<std::string>{ "About this place", "Copy SLURL" }
                                        : std::vector<std::string>{ "Remove from favourites" };
        s->menuShown = true;
        dirty(s, "placeMenuRows");
        dirty(s, "placeMenuOpen");
        s->placeMenuL = std::to_string(int(std::max(0.f, xDp))) + "dp";
        s->placeMenuT = std::to_string(int(std::max(0.f, yDp)) + 2) + "dp";
        dirty(s, "placeMenuL");
        dirty(s, "placeMenuT");
        return true;
    }
    return false;
}

void SSNewUIPlace::menuPick(int row)
{
    State* s = gPlace;
    if (!s)
        return;
    const int kind = s->menuKind, at = s->menuRow;
    s->menuShown = false;
    s->menuKind  = kMenuNone;
    dirty(s, "placeMenuOpen");
    if (kind == kMenuChip && row == 0)
    {
        if (RlvActions::canShowLocation())
            LLFloaterReg::showInstance("about_land"); // About this place (rule 7.8; RLVa as the classic item)
    }
    else if (kind == kMenuChip && row == 1)
    {
        if (!RlvActions::canShowLocation())
            return;
        LLSLURL slurl;
        LLAgentUI::buildSLURL(slurl, false);
        const LLWString text = utf8str_to_wstring(slurl.getSLURLString());
        LLClipboard::instance().copyToClipboard(text, 0, S32(text.size()));
        SSNewUINotices::instance().note("place-slurl", "SLURL copied");
    }
    else if (kind == kMenuRow && row == 0 && at >= 0 && size_t(at) < s->rows.size() && s->rows[size_t(at)].kind == ssplace::Kind::Favourite)
    {
        // Remove from favourites: to the Landmarks folder, never the Trash, with Undo
        const LLUUID      id   = LLUUID(s->rows[size_t(at)].key);
        const std::string name = s->rows[size_t(at)].label;
        Moved             was;
        if (!moveTo(id, LLFolderType::FT_LANDMARK, was))
            return; // (no Landmarks folder, or the favourite is gone: nothing moved, no note)
        SSNewUINotices::instance().note("place-unstar", "Moved \xe2\x80\x9c" + name + "\xe2\x80\x9d to Landmarks", "Undo",
                                        [was, name] { undoNote(was, name); });
        // the list without it at once (the inventory's change reindexes later)
        s->favPlaces.erase(std::remove_if(s->favPlaces.begin(), s->favPlaces.end(), [&](const ssplace::Place& p) { return p.key == id.asString(); }),
                           s->favPlaces.end());
        s->favDirty = s->lmDirty = true;
        s->gate.mark();
        refresh();
    }
}

bool SSNewUIPlace::sync(bool atBottom)
{
    State* s = gPlace;
    if (!s || !s->doc)
        return false;
    const double now = LLTimer::getTotalSeconds();
    if (s->shown)
    {
        Rml::Element* field = s->doc->GetElementById("address");
        // the field takes the keyboard once it is shown (a click on the chip or Alt+L), the name selected
        if (s->focusWanted && field && field->IsVisible(true))
        {
            if (auto* input = dynamic_cast<Rml::ElementFormControlInput*>(field))
            {
                input->SetValue(s->text);
                if (field->Focus())
                {
                    const int length = int(Rml::StringUtilities::LengthUTF8(s->text));
                    input->SetSelectionRange(0, length);
                    s->focusWanted = false;
                    s->focused     = true;
                    if (s->input)
                        gFocusMgr.setKeyboardFocus(s->input);
                    s->changed = true;
                }
            }
        }
        // the keyboard went elsewhere (a classic window took it, camera mode): the field closes
        else if (s->focused && s->input && gFocusMgr.getKeyboardFocus() != s->input)
            close();
        // RmlUi's focus left the field for something that is not its list or menu (a native window's
        // field, a dialog card's text box): the field closes, its keys are not taken from that field
        // (final A-I1)
        else if (s->focused)
        {
            Rml::Context* context = s->doc->GetContext();
            Rml::Element* focus   = context ? context->GetFocusElement() : nullptr;
            if (focus != field && !inPlace(s, focus))
                close();
        }
        // over every document loaded or raised since (final A-I1; a no-op while it is in front)
        if (s->shown)
            s->doc->PullToFront();
        if (s->shown && s->text != s->lastText)
            textChanged();
        // the grid asked for the typed region once the typing paused; its answers joined as they come
        if (s->shown && s->regionPending)
        {
            // (not while the world map's own region search is in flight: every map reply runs its
            // updateSims, which then takes the keyboard from the field; review m9. The field asks once
            // it is done; until then Enter takes the lit row.)
            const bool mapSearching = gFloaterWorldMap && gFloaterWorldMap->searchInFlight();
            if (s->regionAsked != s->regionWanted && now >= s->regionAt && !mapSearching)
            {
                s->regionAsked = s->regionWanted;
                s->regionSince = now;
                LLWorldMapMessage::getInstance()->sendNamedRegionRequest(s->regionWanted);
            }
            if (s->regionAsked == s->regionWanted && now >= s->nextSlow)
            {
                std::vector<ssplace::Place> found;
                const std::string           want = slcmd::fold(s->regionWanted);
                bool                        whole = false;
                for (const auto& [handle, info] : LLWorldMap::getInstance()->getRegionMap())
                {
                    if (!info || found.size() >= ssplace::kMaxRows)
                        continue;
                    const std::string name = info->getName();
                    if (slcmd::fold(name).find(want) == std::string::npos)
                        continue;
                    whole = whole || slcmd::fold(name) == want;
                    found.push_back({ name, "Region", name, false });
                }
                if (found.size() != s->regions.size())
                {
                    s->regions.swap(found);
                    refresh();
                }
                if (whole || now - s->regionSince >= kRegionWait)
                    s->regionPending = false; // answered (or no answer): Enter takes the rows
            }
        }
    }
    // at 4 Hz: RLVa, the index while open, the star (gated)
    if (now >= s->nextSlow)
    {
        s->nextSlow = now + 0.25;
        if (s->shown && !RlvActions::canShowLocation())
            close();
        if (s->shown && (s->favDirty || s->lmDirty) && now - s->indexedAt >= kIndexGap)
        {
            reindex(true);
            refresh();
        }
        LLViewerParcelMgr* parcels = LLViewerParcelMgr::getInstance();
        const S32          local   = parcels->getAgentParcel() ? parcels->getAgentParcel()->getLocalID() : -1;
        const U64          handle  = gAgent.getRegion() ? gAgent.getRegion()->getHandle() : 0;
        const bool         moved   = local != s->parcelLocalId || handle != s->regionHandle;
        if (moved)
        {
            s->parcelLocalId = local;
            s->regionHandle  = handle;
            s->starHeldUntil = 0.0; // another place: what the star showed for the last one is done
        }
        if (!RlvActions::canShowLocation())
            setStar(s, ssplace::Star::Hidden);
        else if (s->gate.due(now, moved))
        {
            // closed, the star needs the favourites only; the landmarks wait for the field (review m8)
            if (s->favDirty && now - s->indexedAt >= kIndexGap)
                reindex(s->shown);
            s->gate.looked(now);
            starLook(s, now);
        }
        else if (s->star == int(ssplace::Star::Hidden))
            setStar(s, ssplace::starOf(true, s->favouriteHere));
    }
    s->atBottom = atBottom;
    if (s->shown)
        place(s);
    const bool changed = s->changed || s->shown; // (the caret: captured while it types, as the command surface)
    s->changed         = false;
    return changed;
}
