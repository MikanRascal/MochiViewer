// #703 The viewer's command index (see llcommandindex.h).
#include "llviewerprecompiledheaders.h"
#include "llcommandindex.h"
#include "ssnewuiplace.h" // the place field's key (task 22)

#include "lldir.h"
#include "llfloaterpreference.h"
#include "ssnewuiwindow.h"
#include "llfloaterreg.h"
#include "llkeyboard.h"
#include "llmenugl.h"
#include "llagent.h"
#include "llcommandsurface.h"
#include "llinventoryfunctions.h"
#include "llinventorymodel.h"
#include "ssnewuimenunav.h"
#include "ssnewuipeoplelist.h"
#include "ssnewuiprefssearch.h"   // the native Settings catalog, its stable keys
#include "ssnewuisettingsroutes.h"
#include "ssnewuiwindowkinds.h"   // ssNewUIRouteState
#include "ssnewuiwindowroute.h"
#include "ssnewuisearchroute.h"
#include "llviewerinventory.h"
#include "llscrollcontainer.h"
#include "llsearchablecontrol.h"
#include "lltabcontainer.h"
#include "lluictrlfactory.h"
#include "llviewermenu.h"
#include "llxmlnode.h"
#include "sscameramode.h"

#include <algorithm>
#include <cctype>
#include <map>
#include <set>
#include <new>
#include <unordered_map>
#include <unordered_set>

namespace
{
const char* const kSep = " \xe2\x80\xba "; // " › "

std::string fold(const std::string& s)
{
    std::string out = s;
    for (char& c : out)
        c = char(std::tolower(static_cast<unsigned char>(c)));
    return out;
}

std::string trim(std::string s)
{
    const auto notSpace = [](unsigned char c) { return !std::isspace(c); };
    s.erase(s.begin(), std::find_if(s.begin(), s.end(), notSpace));
    s.erase(std::find_if(s.rbegin(), s.rend(), notSpace).base(), s.end());
    return s;
}

// "Snapshot...", "Shadows:" -> "Snapshot", "Shadows" (whitespace runs collapsed)
std::string cleanLabel(std::string label)
{
    std::string collapsed;
    for (char ch : label)
    {
        const bool space = std::isspace(static_cast<unsigned char>(ch)) != 0;
        if (space && (collapsed.empty() || collapsed.back() == ' '))
            continue;
        collapsed += space ? ' ' : ch;
    }
    label = trim(collapsed);
    while (!label.empty() && (label.back() == '.' || label.back() == ':' || label.back() == ' '))
        label.pop_back();
    return label;
}

// "im_container" -> "Im container" (a registry name with no better label)
std::string prettyName(const std::string& name)
{
    std::string out = name;
    for (char& c : out)
        if (c == '_')
            c = ' ';
    if (!out.empty())
        out[0] = char(std::toupper(static_cast<unsigned char>(out[0])));
    return out;
}

// Acronyms in a label or tooltip ("Temporal upscaling (turns TAA on)" -> "taa"): words of 2-6
// characters that are all upper case letters / digits with at least two letters.
std::string acronyms(const std::string& text)
{
    std::string out;
    size_t      i = 0;
    while (i < text.size())
    {
        while (i < text.size() && !std::isalnum(static_cast<unsigned char>(text[i])))
            ++i;
        size_t j = i, letters = 0;
        bool   upper = true;
        while (j < text.size() && std::isalnum(static_cast<unsigned char>(text[j])))
        {
            const unsigned char c = static_cast<unsigned char>(text[j]);
            if (std::isalpha(c))
            {
                ++letters;
                upper = upper && std::isupper(c);
            }
            ++j;
        }
        if (j - i >= 2 && j - i <= 6 && upper && letters >= 2)
        {
            if (!out.empty())
                out += ' ';
            out += fold(text.substr(i, j - i));
        }
        i = j;
    }
    return out;
}

// Common terms the XUI spells out (the query word on the left also searches the right).
const std::pair<const char*, const char*> kAliases[] = {
    { "aa", "antialiasing" },     { "anti-aliasing", "antialiasing" }, { "msaa", "antialiasing" }, { "vsync", "vertical sync" },
    { "fps", "frame rate" },      { "lod", "level of detail" },        { "dof", "depth of field" }, { "ao", "ambient occlusion" },
    { "ssao", "ambient occlusion" }, { "gi", "global illumination" },  { "rt", "ray" },             { "hud", "hud" },
    { "ui", "interface" },        { "vram", "video memory" },          { "ram", "memory" },         { "dd", "draw distance" },
};

std::string join(const std::vector<std::string>& parts, const char* sep)
{
    std::string out;
    for (const std::string& p : parts)
    {
        if (p.empty())
            continue;
        if (!out.empty())
            out += sep;
        out += p;
    }
    return out;
}

std::string attr(LLXMLNode* node, const char* name)
{
    std::string v;
    node->getAttributeString(name, v);
    return v;
}

// The top-level menus the classic viewer shows only on request (or to gods, or with RLVa): tagged
// so the surface names them, ranked after the everyday menus.
const char* topTag(const std::string& name)
{
    if (name == "Advanced")
        return "Advanced";
    if (name == "Develop")
        return "Develop";
    if (name == "Admin")
        return "Admin";
    if (name == "RLVa Main")
        return "RLVa";
    return "";
}

// Menus the classic viewer never shows but whose items are there for their keys (Close Window,
// Ctrl+W, ...): indexed anyway, so the surface lists them with their keys.
bool alwaysIndexed(const std::string& name)
{
    return name == "Shortcuts";
}

void walkMenu(LLMenuGL* menu, const std::string& path, const std::string& tag, std::vector<LLCommandIndex::Entry>& out, int depth, const std::string& stablePath = {})
{
    if (!menu || depth > 6)
        return;
    for (U32 i = 0, n = menu->getItemCount(); i < n && out.size() < LLCommandIndex::kMaxEntries; ++i)
    {
        LLMenuItemGL* item = menu->getItem(S32(i));
        if (!item)
            continue;
        auto* call = dynamic_cast<LLMenuItemCallGL*>(item);
        // Its visible / enabled / checked callbacks, as opening its menu runs them (the classic
        // menus never open in the new interface, so nothing else refreshes them).
        if (call)
            call->buildDrawLabel();
        auto* branch = call ? nullptr : dynamic_cast<LLMenuItemBranchGL*>(item);
        if (!item->getVisible() && !(branch && alwaysIndexed(item->getName())))
            continue;
        const std::string label = cleanLabel(item->getLabel());
        if (label.empty())
            continue;
        if (branch)
        {
            const std::string sub = depth == 0 ? std::string(topTag(item->getName())) : tag;
            walkMenu(branch->getBranch(), path.empty() ? label : path + kSep + label, sub, out, depth + 1, stablePath + ssmenu::menuStep(item->getName(), item->getLabel()));
            continue;
        }
        if (!call) // separators, tear-offs, ...
            continue;
        LLCommandIndex::Entry e;
        e.kind  = LLCommandIndex::Kind::Menu;
        e.id    = ssmenu::menuId(stablePath, item->getName(), item->getLabel()); // as the Menu makes it (ssnewuimenunav.h)
        e.label = label;
        e.path  = path;
        e.tag   = tag;
        if (item->getAcceleratorKey() != KEY_NONE && !SSNewUIPlace::takesKey(item->getAcceleratorKey(), item->getAcceleratorMask()))
            e.shortcut = LLKeyboard::stringFromAccelerator(item->getAcceleratorMask(), item->getAcceleratorKey()); // (not Alt+L: the place field's, task 22)
        e.foldedLabel = fold(label);
        e.foldedPath  = fold(path);
        e.item        = item->getHandle();
        e.enabled     = item->getEnabled();
        if (dynamic_cast<LLMenuItemCheckGL*>(item))
        {
            e.checkable = true;
            e.checked   = item->getValue().asBoolean();
        }
        out.push_back(std::move(e));
    }
}

using slcmd::words;

// The ranking is slcmd::rank (llcommandsurface.h, tested on the host): menu items, windows and the
// interface's commands before sections and settings of the same tier, landmarks with the latter.
slcmd::Group groupOf(const LLCommandIndex::Entry& e)
{
    if (e.kind == LLCommandIndex::Kind::Landmark)
        return slcmd::Group::Landmark;
    const bool everyday = (e.kind == LLCommandIndex::Kind::Menu && e.tag.empty()) || e.kind == LLCommandIndex::Kind::Window ||
                          e.kind == LLCommandIndex::Kind::Command;
    return everyday ? slcmd::Group::Everyday : slcmd::Group::Other;
}

bool rank(const LLCommandIndex::Entry& e, const std::string& q, const std::vector<std::string>& ws, size_t& score)
{
    return slcmd::rank(e, groupOf(e), q, ws, score);
}

// The floaters the index may open, each with the key it opens with. A floater gets a Window
// entry (and its sections / settings) only when the viewer itself opens it by name alone: from
// the main menu or a toolbar command with Floater.Show / Toggle / ...OrBringToFront. Keyed and
// multi-instance floaters (profiles, IM sessions, item properties, previews, ...) open broken or
// empty without their key, so they are left to the menu items and code paths that pass one.
// kKeyed lists the few singletons the menu opens with a fixed key through their own function.
const std::pair<const char*, const char*> kKeyed[] = {
    { "settings_debug", "all" }, // Advanced.ShowDebugSettings "all"
};
std::unordered_map<std::string, std::string> sOpenable;
std::unordered_map<std::string, std::string> sMenuOpenAliases;

bool isFloaterOpen(const std::string& function)
{
    return function == "Floater.Show" || function == "Floater.Toggle" || function == "Floater.ShowOrBringToFront" ||
           function == "Floater.ToggleOrBringToFront";
}

void collectMenuOpens(LLXMLNode* node, int depth)
{
    if (!node || depth > 16)
        return;
    std::string function, parameter;
    if (node->getAttributeString("function", function) && isFloaterOpen(function) &&
        node->getAttributeString("parameter", parameter) && !parameter.empty())
        sOpenable.emplace(parameter, std::string());
    for (LLXMLNodePtr child = node->getFirstChild(); child.notNull(); child = child->getNextSibling())
        collectMenuOpens(child.get(), depth + 1);
}

// Match internal XUI paths, never labels: equally named actions can do different things.
void collectMenuAliases(LLXMLNode* node, int depth, std::string path = {})
{
    if (!node || depth > 16) return;
    std::string name;
    if (depth && node->getAttributeString("name", name) && !name.empty()) path += "/" + name;
    for (LLXMLNodePtr child = node->getFirstChild(); child.notNull(); child = child->getNextSibling())
    {
        std::string function, parameter;
        if (child->getAttributeString("function", function) && function == "Floater.ToggleOrBringToFront" &&
            child->getAttributeString("parameter", parameter) && !parameter.empty())
            sMenuOpenAliases.emplace("menu:" + path, parameter);
        collectMenuAliases(child.get(), depth + 1, path);
    }
}

void buildOpenable()
{
    if (!sOpenable.empty())
        return;
    LLXMLNodePtr root;
    if (LLUICtrlFactory::getLayeredXMLNode("menu_viewer.xml", root) && root.notNull())
    {
        collectMenuOpens(root.get(), 0);
        collectMenuAliases(root.get(), 0);
    }
    LLXMLNodePtr commands;
    const std::string file = gDirUtilp->getExpandedFilename(LL_PATH_APP_SETTINGS, "commands.xml");
    if (LLXMLNode::parseFile(file, commands, nullptr) && commands.notNull())
        for (LLXMLNodePtr c = commands->getFirstChild(); c.notNull(); c = c->getNextSibling())
        {
            std::string function, parameter;
            if (c->getAttributeString("execute_function", function) && isFloaterOpen(function) &&
                c->getAttributeString("execute_parameters", parameter) && !parameter.empty())
                sOpenable.emplace(parameter, std::string());
        }
    for (const auto& [name, key] : kKeyed)
        sOpenable[name] = key;
}

// The key `floater` opens with; false when the index must not open it.
bool openKey(const std::string& floater, LLSD& key)
{
    const auto it = sOpenable.find(floater);
    if (it == sOpenable.end())
        return false;
    key = it->second.empty() ? LLSD() : LLSD(it->second);
    return true;
}

// Flash highlights in flight (a navigation's target control).
struct Flash
{
    LLHandle<LLView> view;
    F64              until = 0;
};
std::vector<Flash> sFlashes;

// The interface's own commands (addCommand).
std::vector<LLCommandIndex::Entry> sCommands;

// ---- the new interface's native Settings (ssnewuiprefscatalog.h) ----

// The native Settings catalog names the registry floater "sl_about" by its owner name "about".
std::string nativeOwner(const std::string& floater) { return floater == "sl_about" ? std::string("about") : floater; }

// "Settings > Graphics & Display > Rendering > Lights & shadows" (ssprefs::settingsPath).
std::string nativePath(const ssprefs::Placement& p) { return ssprefs::settingsPath(p); }

// A catalog row the surface lists: a setting or an action people look for by name (not a note, a
// statistic or a hidden value holder).
bool nativeListed(const ssprefs::Placement& p)
{
    const std::string_view kind(p.kind);
    return ssprefs::searchable(p) && kind != "text" && kind != "stat_bar" && kind != "stat_view" && kind != "panel";
}

// The native placement of a classic control (its floater and XUI name, else its setting), or -1.
int nativePlacement(const std::string& floater, const std::string& name, const std::string& setting)
{
    static std::unordered_map<std::string, int> byName, bySetting;
    if (byName.empty())
        for (size_t i = 0; i < std::size(ssprefs::kPlacements); ++i)
        {
            const auto& p = ssprefs::kPlacements[i];
            if (!nativeListed(p))
                continue;
            if (*p.name)
                byName.emplace(std::string(p.owner) + "#" + p.name, int(i));
            if (*p.binding)
                bySetting.emplace(std::string(p.owner) + "=" + p.binding, int(i));
        }
    const std::string owner = nativeOwner(floater);
    if (!name.empty())
        if (const auto found = byName.find(owner + "#" + name); found != byName.end())
            return found->second;
    if (!setting.empty())
        if (const auto found = bySetting.find(owner + "=" + setting); found != bySetting.end())
            return found->second;
    return -1;
}

// Window entries of floaters the new interface opens natively: the native window's name.
const char* nativeWindowLabel(const std::string& floater)
{
    if (floater == "preferences")
        return "Settings";
    if (floater == "im_container")
        return "Conversations";
    if (floater == "imcontacts")
        return "Contacts";
    return nullptr;
}

// A classic floater the native Settings absorbs (ssnewuisettingsroutes.h), or one the routing table
// opens as a native panel (People, Inventory, Conversations): its classic tabs and controls are not
// what opens, so their XUI structure is not listed (Settings' comes from its catalog).
bool settingsFloater(const std::string& floater) { return ssprefs::settingsDestination(floater) != nullptr; }
bool routedFloater(const std::string& floater) { return ssroute::route(floater, ssNewUIRouteState()).native(); }
} // namespace

void LLCommandIndex::addCommand(Entry entry)
{
    entry.kind        = Kind::Command;
    entry.foldedLabel = fold(entry.label);
    entry.foldedPath  = fold(entry.path);
    entry.checkable   = bool(entry.isChecked);
    for (Entry& e : sCommands)
        if (e.id == entry.id)
        {
            e = std::move(entry);
            return;
        }
    if (sCommands.size() < kMaxCommands)
        sCommands.push_back(std::move(entry));
}

void LLCommandIndex::removeCommands(const std::string& idPrefix)
{
    sCommands.erase(std::remove_if(sCommands.begin(), sCommands.end(), [&idPrefix](const Entry& e) { return e.id.rfind(idPrefix, 0) == 0; }),
                    sCommands.end());
}

void LLCommandIndex::rebuild()
{
    try
    {
        std::vector<Entry> entries;
        entries.reserve(1024);
        buildOpenable();
        walkMenu(gMenuBarView, std::string(), std::string(), entries, 0);
        // Advanced > Shortcuts while Advanced is hidden: its keys work, so the surface lists them.
        if (gMenuBarView)
            if (LLView* advanced = gMenuBarView->findChildView("Advanced", false); advanced && !advanced->getVisible())
                if (LLMenuGL* shortcuts = gMenuBarView->findChildMenuByName("Shortcuts", true))
                    walkMenu(shortcuts, cleanLabel(shortcuts->getLabel()), std::string(), entries, 1, "/Advanced/Shortcuts");
        for (Entry& entry : entries)
            if (const auto alias = sMenuOpenAliases.find(entry.id); alias != sMenuOpenAliases.end())
                entry.menuDestination = alias->second;
        for (Entry e : sCommands)
        {
            if (e.isChecked)
                e.checked = e.isChecked();
            entries.push_back(std::move(e));
        }
        const bool native = SSNewUIWindows::instance().active();
        LLFloaterReg::forEachRegistered(
            [&entries, native](const std::string& name)
            {
                if (entries.size() >= kMaxEntries / 4 || !sOpenable.count(name))
                    return;
                Entry e;
                e.kind        = Kind::Window;
                e.id          = "window:" + name; // kept: pins resolve windows by this id
                const char* nativeLabel = native && (settingsFloater(name) || routedFloater(name)) ? nativeWindowLabel(name) : nullptr;
                e.label       = nativeLabel ? std::string(nativeLabel) : prettyName(name);
                // The native Settings absorbs the advanced graphics / camera / proxy / performance /
                // debug / about / report windows (they open its area): named by that area.
                if (native && !nativeLabel && settingsFloater(name))
                {
                    std::string where = ssprefs::settingsDestination(name);
                    if (where.rfind("area:", 0) == 0) where = where.substr(5);
                    else if (where.rfind("perf:", 0) == 0) where = "Performance";
                    else if (where.rfind("group:", 0) == 0) where = where.substr(6, where.find('|') - 6);
                    e.label = where + " (Settings)";
                }
                e.path        = "Window";
                e.target      = name;
                e.foldedLabel = fold(e.label);
                e.foldedPath  = fold(name + " window");
                entries.push_back(std::move(e));
            });
        mMenu.swap(entries);
        collectLandmarks();
    }
    catch (const std::bad_alloc&)
    {
        // keep the previous lists: the surface still offers the settings search
    }
    // The new interface started or stopped since the structure was read: read it again for the
    // interface that runs now (its Settings and panels are not the classic floaters).
    const bool native = SSNewUIWindows::instance().active();
    if (mStarted && native != mNative)
    {
        mStructure.clear();
        mTasks.clear();
        mStarted = false;
    }
    if (!mStarted)
    {
        // The floaters' structure: queued once, read a few files per tick.
        mStarted = true;
        mNative  = native;
        try
        {
            if (native)
                addNativeSettings();
            LLFloaterReg::forEachRegisteredFile(
                [this, native](const std::string& name, const std::string& file)
                {
                    if (file.empty() || !sOpenable.count(name))
                        return;
                    if (native && routedFloater(name))
                        return; // a native panel opens: its views are listed (addNativeSettings)
                    Task task{ name, file, std::string(), {}, {}, 0 };
                    task.choicesOnly = native && settingsFloater(name);
                    mTasks.push_back(std::move(task));
                });
        }
        catch (const std::bad_alloc&)
        {
            mTasks.clear();
        }
    }
}

// The native Settings window's own pages, sections and settings (its catalog: the same rows its
// search lists), and the native People views. Built once per structure, no XUI read.
void LLCommandIndex::addNativeSettings()
{
    std::set<std::string> pages;
    for (const auto& p : ssprefs::kPlacements)
    {
        if (!nativeListed(p))
            continue;
        // Its page and section (once each): "Rendering" in Settings > Graphics & Display.
        const std::string area = p.area, tab = p.tab, group = p.group;
        const std::pair<std::string, std::string> levels[] = {
            { area + "||", "" }, { tab.empty() ? std::string() : area + "|" + tab + "|", tab }, { group.empty() || group == tab ? std::string() : area + "|" + tab + "|" + group, group } };
        for (size_t level = 0; level < std::size(levels); ++level)
        {
            const std::string& target = levels[level].first;
            if (target.empty() || !pages.insert(target).second)
                continue;
            Entry e;
            e.kind    = Kind::Section;
            e.label   = level == 0 ? area : levels[level].second;
            e.path    = level == 0 ? std::string("Settings") : level == 1 ? std::string("Settings") + kSep + area : std::string("Settings") + kSep + area + kSep + tab;
            e.target  = "preferences";
            e.control = target;
            e.id      = "section:native/" + target;
            addStructure(std::move(e));
        }
        Entry e;
        e.kind        = Kind::Setting;
        e.label       = cleanLabel(p.label);
        if (e.label.empty())
            continue;
        e.path        = nativePath(p);
        e.target      = "preferences";
        e.control     = ssprefs::placementKey(p);
        e.setting     = p.binding;
        e.id          = "setting:native/" + e.control;
        const std::string tip = cleanLabel(p.tooltip);
        e.foldedTip   = fold(tip.substr(0, 240));
        e.foldedAlias = acronyms(e.label + " " + tip);
        e.checkable   = std::string_view(p.kind) == "check_box" && *p.binding; // the surface's switch (board 4)
        addStructure(std::move(e));
        // addStructure folds the setting key alone; the control's own name is searched with it.
        if (!mStructure.empty() && mStructure.back().id.rfind("setting:native/", 0) == 0 && *p.name)
            mStructure.back().foldedSetting += " " + fold(p.name);
    }
    // People (routed to the native People): its views, as the classic People's tabs were.
    if (routedFloater("people"))
        for (int v = 0; v < sspeople::kViews; ++v)
        {
            Entry e;
            e.kind    = Kind::Section;
            e.label   = sspeople::viewName(v);
            e.path    = "People";
            e.target  = "people";
            e.control = fold(sspeople::viewName(v)); // reveal's argument (sspeople::viewFromArg)
            e.id      = "section:people/" + e.control;
            addStructure(std::move(e));
        }
}

// The inventory's landmarks (Landmarks and Favorites folders), once per rebuild: names and folders
// only, no asset is loaded. At most kMaxLandmarks; a failure keeps the previous list.
void LLCommandIndex::collectLandmarks()
{
    try
    {
        std::vector<Entry> out;
        const LLUUID       favourites = gInventory.findCategoryUUIDForType(LLFolderType::FT_FAVORITE);
        const LLUUID       roots[2]   = { gInventory.findCategoryUUIDForType(LLFolderType::FT_LANDMARK), favourites };
        std::map<LLUUID, std::vector<std::string>> folderNames; // each folder's chain below its root, found once
        std::set<LLUUID> seen;
        for (const LLUUID& root : roots)
        {
            if (root.isNull() || out.size() >= kMaxLandmarks)
                continue;
            LLInventoryModel::cat_array_t  cats;
            LLInventoryModel::item_array_t items;
            LLIsType                       landmark(LLAssetType::AT_LANDMARK);
            gInventory.collectDescendentsIf(root, cats, items, LLInventoryModel::EXCLUDE_TRASH, landmark);
            for (const auto& item : items)
            {
                if (out.size() >= kMaxLandmarks)
                    break;
                if (!item || item->getName().empty() || !seen.insert(item->getUUID()).second)
                    continue;
                const LLUUID parent = item->getParentUUID();
                auto         found  = folderNames.find(parent);
                if (found == folderNames.end())
                {
                    std::vector<std::string> chain;
                    for (LLUUID at = parent; at.notNull() && at != root && chain.size() < 8;)
                    {
                        const LLViewerInventoryCategory* cat = gInventory.getCategory(at);
                        if (!cat)
                            break;
                        chain.insert(chain.begin(), cat->getName());
                        at = cat->getParentUUID();
                    }
                    found = folderNames.emplace(parent, std::move(chain)).first;
                }
                Entry e;
                e.kind        = Kind::Landmark;
                e.id          = "landmark:" + item->getUUID().asString();
                e.label       = item->getName();
                e.path        = slcmd::landmarkPath(found->second, root == favourites);
                e.target      = item->getUUID().asString();
                e.foldedLabel = fold(e.label);
                e.foldedPath  = fold(e.path);
                out.push_back(std::move(e));
            }
        }
        mLandmarks.swap(out);
    }
    catch (const std::bad_alloc&)
    {
    }
}

std::string LLCommandIndex::menuPathOf(const Entry& window) const
{
    if (window.kind != Kind::Window)
        return std::string();
    for (const Entry& e : mMenu)
        if (e.kind == Kind::Menu && e.tag.empty() && e.menuDestination == window.target)
            return e.path.empty() ? e.label : e.path + kSep + e.label;
    return std::string();
}

void LLCommandIndex::addStructure(Entry&& e)
{
    if (mStructure.size() + mMenu.size() >= kMaxEntries)
        return;
    if (e.foldedLabel.empty())
        e.foldedLabel = fold(e.label);
    e.foldedPath    = fold(e.path);
    e.foldedSetting = fold(e.setting);
    mStructure.push_back(std::move(e));
}

void LLCommandIndex::walk(const Task& task, LLXMLNode* node, std::vector<std::string>& path, std::vector<std::string>& chain,
                          int depth)
{
    if (!node || depth > 24)
        return;
    std::string lastText; // a <text> label just before a control names it
    for (LLXMLNodePtr child = node->getFirstChild(); child.notNull(); child = child->getNextSibling())
    {
        LLXMLNode*        c   = child.get();
        const std::string tag = c->getName() ? c->getName()->mString : std::string();
        if (tag.find('.') != std::string::npos) // parameter nodes (combo_box.item, ...)
            continue;
        const std::string name = attr(c, "name");
        if (tag == "text")
        {
            lastText = cleanLabel(c->getTextContents());
            continue;
        }
        if (tag == "tab_container")
        {
            for (LLXMLNodePtr tab = c->getFirstChild(); tab.notNull(); tab = tab->getNextSibling())
            {
                LLXMLNode* t = tab.get();
                if (!t->getName() || std::string(t->getName()->mString) != "panel")
                    continue;
                const std::string tname = attr(t, "name");
                std::string       label = cleanLabel(attr(t, "label"));
                if (label.empty())
                    label = cleanLabel(attr(t, "title"));
                if (label.empty())
                    label = prettyName(tname);
                Entry e;
                e.kind   = Kind::Section;
                e.label  = label;
                e.path   = join(path, kSep);
                e.target = task.floater;
                e.chain  = chain;
                e.chain.push_back(tname);
                e.id     = "section:" + task.floater + "/" + join(e.chain, "/");
                if (!task.choicesOnly) // native Settings: its own pages are listed instead
                    addStructure(std::move(e));
                path.push_back(label);
                chain.push_back(tname);
                const std::string file = attr(t, "filename");
                if (!file.empty())
                    mTasks.push_back(Task{ task.floater, file, task.title, path, chain, depth + 1, task.choicesOnly });
                else
                    walk(task, t, path, chain, depth + 1);
                path.pop_back();
                chain.pop_back();
            }
            lastText.clear();
            continue;
        }
        if (tag == "accordion_tab")
        {
            const std::string title = cleanLabel(attr(c, "title"));
            if (!title.empty())
            {
                Entry e;
                e.kind    = Kind::Section;
                e.label   = title;
                e.path    = join(path, kSep);
                e.target  = task.floater;
                e.chain   = chain;
                e.control = name;
                e.id      = "section:" + task.floater + "/" + join(chain, "/") + "#" + name;
                if (!task.choicesOnly)
                    addStructure(std::move(e));
                path.push_back(title);
            }
            walk(task, c, path, chain, depth + 1);
            if (!title.empty())
                path.pop_back();
            lastText.clear();
            continue;
        }
        const std::string setting = attr(c, "control_name");
        if (!setting.empty())
        {
            std::string label = cleanLabel(attr(c, "label"));
            if (label.empty())
                label = lastText;
            if (label.empty())
            {
                // A tooltip names it: its first sentence, kept short.
                label = cleanLabel(attr(c, "tool_tip"));
                const size_t stop = label.find_first_of(".:(");
                if (stop != std::string::npos && stop > 0)
                    label = cleanLabel(label.substr(0, stop));
                if (label.size() > 60)
                    label = label.substr(0, label.rfind(' ', 60)) + "...";
            }
            if (label.empty())
                label = prettyName(name.empty() ? setting : name);
            const std::string tip  = cleanLabel(attr(c, "tool_tip"));
            const std::string here = join(path, kSep);
            Entry e;
            e.kind        = Kind::Setting;
            e.label       = label;
            e.path        = here;
            e.target      = task.floater;
            e.chain       = chain;
            e.control     = name;
            e.setting     = setting;
            e.id          = "setting:" + task.floater + "/" + setting + (name.empty() ? std::string() : "#" + name);
            e.foldedTip   = fold(tip.substr(0, 240));
            e.foldedAlias = acronyms(label + " " + tip);
            e.checkable   = tag == "check_box"; // a switch the surface shows and the arrow keys change (board 4)
            // Native Settings: the setting itself comes from its catalog; its choices name the
            // native setting (or are left out when the native window has no such setting).
            const int native = task.choicesOnly ? nativePlacement(task.floater, name, setting) : -1;
            if (task.choicesOnly && native < 0)
            {
                lastText.clear();
                continue;
            }
            const ssprefs::Placement* placement = native >= 0 ? &ssprefs::kPlacements[native] : nullptr;
            if (!task.choicesOnly)
                addStructure(std::move(e));
            // Its choices (combo box / radio group / flyout items) are entries of their own:
            // picking one opens the panel at the control (the value is not changed).
            for (LLXMLNodePtr item = c->getFirstChild(); item.notNull(); item = item->getNextSibling())
            {
                const std::string itag = item->getName() ? item->getName()->mString : std::string();
                if (itag != "radio_item" && (itag.size() < 5 || itag.compare(itag.size() - 5, 5, ".item") != 0))
                    continue;
                std::string choice = cleanLabel(attr(item.get(), "label"));
                if (choice.empty())
                    choice = cleanLabel(item->getTextContents());
                if (choice.empty())
                    continue;
                const std::string itip = cleanLabel(attr(item.get(), "tool_tip"));
                Entry ce;
                ce.kind        = Kind::Setting;
                ce.label       = label + ": " + choice;
                ce.foldedLabel = fold(choice); // "taa" matches the choice itself first
                ce.path        = here;
                ce.target      = task.floater;
                ce.chain       = chain;
                ce.control     = name;
                ce.setting     = setting;
                ce.id          = "choice:" + task.floater + "/" + setting + "=" + attr(item.get(), "value") + "#" + name;
                ce.foldedTip   = fold((label + " " + itip).substr(0, 240));
                ce.foldedAlias = acronyms(choice + " " + itip);
                if (placement)
                {
                    // The native setting's name and page; run = the native Settings at it.
                    const std::string nativeLabel = cleanLabel(placement->label);
                    ce.label   = (nativeLabel.empty() ? label : nativeLabel) + ": " + choice;
                    ce.path    = nativePath(*placement);
                    ce.target  = "preferences";
                    ce.chain.clear();
                    ce.control = ssprefs::placementKey(*placement);
                    ce.id      = "choice:native/" + ce.control + "=" + attr(item.get(), "value");
                }
                addStructure(std::move(ce));
            }
            lastText.clear();
            continue; // a bound control's other children are params, not more controls
        }
        // An included panel file inherits this place in the structure.
        const std::string file = attr(c, "filename");
        if (!file.empty() && (tag == "panel" || tag == "layout_panel"))
            mTasks.push_back(Task{ task.floater, file, task.title, path, chain, depth + 1, task.choicesOnly });
        else if (c->getFirstChild().notNull())
            walk(task, c, path, chain, depth + 1);
        if (tag != "icon" && tag != "view_border")
            lastText.clear();
    }
}

bool LLCommandIndex::tick()
{
    for (int n = 0; n < kFilesPerTick && !mTasks.empty(); ++n)
    {
        Task task = std::move(mTasks.front());
        mTasks.pop_front();
        if (mStructure.size() + mMenu.size() >= kMaxEntries)
        {
            mTasks.clear();
            break;
        }
        try
        {
            LLXMLNodePtr root;
            if (!LLUICtrlFactory::getLayeredXMLNode(task.file, root) || root.isNull()) // localised, skinned
                continue;
            std::vector<std::string> path  = task.path;
            std::vector<std::string> chain = task.chain;
            if (path.empty())
            {
                // A floater file: its title starts the breadcrumb.
                std::string title = cleanLabel(attr(root.get(), "title"));
                if (title.empty())
                    title = prettyName(task.floater);
                task.title = title;
                path.push_back(title);
            }
            walk(task, root.get(), path, chain, task.depth);
        }
        catch (const std::bad_alloc&)
        {
            mTasks.clear(); // stop where it is: the index keeps what it has
            break;
        }
    }
    return !mTasks.empty();
}

void LLCommandIndex::query(const std::string& query, size_t max, std::vector<const Entry*>& out) const
{
    out.clear();
    const std::vector<std::string> ws = words(query);
    if (ws.empty())
    {
        for (const Entry& e : mMenu)
            if (out.size() < max && e.kind == Kind::Menu && e.tag.empty())
                out.push_back(&e);
        return;
    }
    const std::string q = join(ws, " ");
    // Query words the XUI spells out differently ("aa" -> "antialiasing"): a second, lower pass.
    std::vector<std::string> expanded;
    bool                     anyAlias = false;
    for (const std::string& w : ws)
    {
        const auto* hit = std::find_if(std::begin(kAliases), std::end(kAliases), [&w](const auto& a) { return w == a.first; });
        if (hit != std::end(kAliases) && w != hit->second)
        {
            anyAlias = true;
            for (const std::string& part : words(hit->second))
                expanded.push_back(part);
        }
        else
            expanded.push_back(w);
    }
    const std::string qExpanded = join(expanded, " ");
    // Keep the best `max` (small: a bounded insertion list), and apart from them the best few
    // landmarks, merged at the end: a long inventory cannot crowd out the commands.
    using Ranked = std::vector<std::pair<size_t, const Entry*>>;
    Ranked best, bestLandmarks;
    best.reserve(max + 1);
    auto keep = [](Ranked& list, size_t cap, size_t s, const Entry& e)
    {
        if (list.size() == cap && s >= list.back().first)
            return;
        auto at = std::upper_bound(list.begin(), list.end(), s, [](size_t v, const auto& p) { return v < p.first; });
        list.insert(at, { s, &e });
        if (list.size() > cap)
            list.pop_back();
    };
    auto consider = [&](const Entry& e)
    {
        size_t s = 0;
        if (!rank(e, q, ws, s))
        {
            if (!anyAlias || !rank(e, qExpanded, expanded, s))
                return;
            s += 500000; // an alias match ranks after the literal ones of its tier
        }
        if (e.kind == Kind::Landmark)
            keep(bestLandmarks, std::min(max, slcmd::kMaxLandmarkRows), s, e);
        else
            keep(best, max, s, e);
    };
    for (const Entry& e : mMenu)
        consider(e);
    for (const Entry& e : mStructure)
        consider(e);
    for (const Entry& e : mLandmarks)
        consider(e);
    out = slcmd::mergeByScore(best, bestLandmarks, max);
}

LLCommandIndex::Entry LLCommandIndex::settingsSearch(const std::string& query)
{
    Entry e;
    e.kind   = Kind::Settings;
    e.id     = "settings-search";
    e.label  = "Search settings for \"" + query + "\"";
    e.path   = "Settings";
    e.target = query;
    return e;
}

namespace
{
// #703 Where a window, section or setting opens while the new interface runs (ssnewuisearchroute.h): the
// surface the top bar's buttons open, not the classic floater.
sssearch::Target newUiTarget(const LLCommandIndex::Entry& e)
{
    const sssearch::What what = e.kind == LLCommandIndex::Kind::Window    ? sssearch::What::Window
                                : e.kind == LLCommandIndex::Kind::Section ? sssearch::What::Section
                                                                          : sssearch::What::Setting;
    return sssearch::resolve(what, e.target, e.chain, e.control, e.setting, SSNewUIWindows::instance().routeState(), e.label);
}

// A section or setting's native surface (Settings at its row, a routed panel on its view); false when it
// cannot open (RLVa refuses its classic floater, as the registry's open request would).
bool openNative(const LLCommandIndex::Entry& e, const sssearch::Target& t, const LLSD& key)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (t.go == sssearch::Go::Settings ? !LLFloaterReg::canShowInstance(e.target, key) : !windows.canOpen(t.kind))
        return false;
    SSNewUIWindow* window = windows.open(t.kind);
    if (window && !t.reveal.empty())
        window->reveal(t.reveal);
    return window != nullptr;
}
} // namespace

bool LLCommandIndex::run(const Entry& e)
{
    switch (e.kind)
    {
        case Kind::Menu:
        {
            auto* item = dynamic_cast<LLMenuItemGL*>(e.item.get());
            if (!item) return false;
            item->buildDrawLabel(); // refresh visibility/enable/check before validation, as opening its menu does
            if(!e.tag.empty() && gMenuBarView)
            {
                const auto gate=e.tag=="RLVa" ? "RLVa Main" : e.tag;
                if(auto* view=gMenuBarView->findChildView(gate,true);view && !view->getVisible()) return false;
            }
            if (!item->getEnabled() || !item->getVisible())
                return false;
            item->onCommit();
            return true;
        }
        case Kind::Window:
        {
            LLSD key;
            if (!openKey(e.target, key))
                return false;
            if (newUiTarget(e).go == sssearch::Go::Camera)
            {
                SSCameraMode::toggleSnapshot(); // the bar's Snapshot button (camera mode, or the classic window)
                return true;
            }
            // (a routed window or a Settings floater: the registry's open request opens its native one)
            LLFloaterReg::toggleInstanceOrBringToFront(LLSD(e.target), key);
            return true;
        }
        case Kind::Section:
        case Kind::Setting:
        {
            // The new interface's native Settings: its window on that page, scrolled to the setting and
            // highlighted (ssnewuiprefs.cpp reveal "setting:" / "page:").
            const bool nativeSetting = e.id.rfind("setting:native/", 0) == 0 || e.id.rfind("choice:native/", 0) == 0;
            const bool nativePage    = e.id.rfind("section:native/", 0) == 0;
            if (nativeSetting || nativePage)
            {
                if (!SSNewUIWindows::instance().active() || !LLFloaterReg::canShowInstance("preferences", LLSD()))
                    return false;
                SSNewUIWindow* window = SSNewUIWindows::instance().open("preferences");
                if (!window)
                    return false;
                window->reveal((nativeSetting ? "setting:" : "page:") + e.control);
                return true;
            }
            // A native panel's view (People's Nearby, Friends ...).
            if (e.id.rfind("section:people/", 0) == 0)
            {
                if (!SSNewUIWindows::instance().canOpen("people"))
                    return false;
                SSNewUIWindow* window = SSNewUIWindows::instance().open("people");
                if (!window)
                    return false;
                window->reveal(e.control);
                return true;
            }
            // Open it at the place: select each tab of the chain, then the control.
            LLSD key;
            if (!openKey(e.target, key))
                return false;
            if (const sssearch::Target t = newUiTarget(e); t.go == sssearch::Go::Settings || t.go == sssearch::Go::Native)
                return openNative(e, t, key);
            LLFloater* floater = LLFloaterReg::showInstance(e.target, key, true);
            if (!floater)
                return false;
            LLView* scope = floater;
            for (const std::string& name : e.chain)
            {
                LLView* panel = scope->findChildView(name, true);
                if (!panel)
                    break;
                if (auto* tabs = dynamic_cast<LLTabContainer*>(panel->getParent()))
                    if (auto* p = dynamic_cast<LLPanel*>(panel))
                        tabs->selectTabPanel(p);
                scope = panel;
            }
            LLView* control = e.control.empty() ? nullptr : scope->findChildView(e.control, true);
            if (!control)
                return true; // the section itself
            // Scroll its scroll container (if any) to show it.
            LLView* scrolled = control;
            while (scrolled->getParent() && !dynamic_cast<LLScrollContainer*>(scrolled->getParent()))
                scrolled = scrolled->getParent();
            if (auto* scroller = dynamic_cast<LLScrollContainer*>(scrolled->getParent()))
            {
                LLRect rect;
                control->localRectToOtherView(control->getLocalRect(), &rect, scrolled);
                scroller->scrollToShowRect(rect);
            }
            // Flash it (the preferences search highlight) for a moment.
            if (auto* searchable = dynamic_cast<ll::ui::SearchableControl*>(control))
            {
                searchable->setHighlighted(true);
                if (sFlashes.size() >= 8)
                    sFlashes.erase(sFlashes.begin());
                sFlashes.push_back({ control->getHandle(), LLTimer::getTotalSeconds() + 2.5 });
            }
            if (auto* ctrl = dynamic_cast<LLUICtrl*>(control); ctrl && ctrl->getEnabled())
                ctrl->setFocus(true);
            return true;
        }
        case Kind::Command:
            if (!e.action)
                return false;
            e.action();
            return true;
        case Kind::Landmark:
        {
            const LLUUID id(e.target);
            if (id.isNull())
                return false;
            const LLViewerInventoryItem* item = gInventory.getItem(id);
            if (!item || item->getType() != LLAssetType::AT_LANDMARK)
                return false;
            gAgent.teleportViaLandmark(item->getAssetUUID()); // RLVa's teleport restrictions are checked inside
            return true;
        }
        case Kind::Settings:
            if (SSNewUIWindows::instance().active())
            {
                if (auto* window = SSNewUIWindows::instance().open("preferences"))
                {
                    window->reveal("query:" + e.target);
                    return true;
                }
                return false;
            }
            if (auto* prefs = LLFloaterReg::showTypedInstance<LLFloaterPreference>("preferences", LLSD(), true))
            {
                prefs->showSearch(e.target);
                return true;
            }
            return false;
    }
    return false;
}

void LLCommandIndex::tickHighlights()
{
    if (sFlashes.empty())
        return;
    const F64 now = LLTimer::getTotalSeconds();
    for (auto it = sFlashes.begin(); it != sFlashes.end();)
    {
        if (now < it->until && !it->view.isDead())
        {
            ++it;
            continue;
        }
        if (auto* searchable = dynamic_cast<ll::ui::SearchableControl*>(it->view.get()))
            searchable->setHighlighted(false);
        it = sFlashes.erase(it);
    }
}

void LLCommandIndex::copyEntries(std::vector<Entry>& out) const
{
    std::vector<Entry> result;
    result.reserve(std::min(kMaxEntries,mMenu.size()+mStructure.size()));
    for(const auto* list:{&mMenu,&mStructure})
        for(const auto& entry:*list) if(result.size()<kMaxEntries) result.push_back(entry);
    out.swap(result);
}
const LLCommandIndex::Entry* LLCommandIndex::findEntry(const std::string& id) const
{
    for(const auto* list:{&mMenu,&mStructure}) for(const auto& entry:*list) if(entry.id==id) return &entry;
    return nullptr;
}

void LLCommandIndex::windows(std::vector<const Entry*>& out) const
{
    for (const Entry& e : mMenu)
        if (e.kind == Kind::Window)
            out.push_back(&e);
}
