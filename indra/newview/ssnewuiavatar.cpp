// Bounded native-UI view of the existing avatar icon/profile request paths.
#include "llviewerprecompiledheaders.h"
#include "ssnewuiavatar.h"
#include "ssnewuiavatarnames.h"
#include "llavatarnamecache.h"
#include "llviewercontrol.h"
#include "llavatariconctrl.h"
#include "llavatarpropertiesprocessor.h"
#include "llagent.h"
#include "ssrmluiatlas.h"
#include "llviewertexture.h"
#include <array>
#include <new>

namespace
{
// Only IDs actually presented by the kit are watched. Polling is nonblocking and
// coalesced across windows; no callback retains a window or an unbounded history.
std::array<LLUUID, 256> sNameIDs;
std::array<std::string, 256> sNameValues;
size_t sNameNext = 0;
uint64_t sNameRevision = 0;
F64 sNamePoll = 0;
std::string readName(const LLUUID& id)
{
    if (!ssnewui::avatarPresentationAllowed(id)) return "Resident";
    LLAvatarName name;
    if (!LLAvatarNameCache::get(id, &name)) return "Loading...";
    return ssnewui::newuiAvatarName(name, ssnewui::newuiShowUsernames());
}
void watchName(const LLUUID& id, const std::string& value)
{
    for (size_t i=0; i<sNameIDs.size(); ++i)
        if (sNameIDs[i]==id)
        { if (sNameValues[i]!=value) { sNameValues[i]=value; ++sNameRevision; } return; }
    const size_t slot=sNameNext++ % sNameIDs.size();
    sNameIDs[slot]=id; sNameValues[slot]=value;
}
struct ProfileEntry
{
    LLUUID id;
    std::string caption, bio;
    F64 used = 0, requested = -1;
    bool observed = false, received = false, details = false;
};

class Profiles final : public LLAvatarPropertiesObserver
{
public:
    std::array<ProfileEntry, 256> entries; // (64 was fewer than one People list: the rest never asked)
    F64 nextRequest = 0;
    unsigned remainingRequests = 0;

    void processProperties(void* data, EAvatarProcessorType type) override
    {
        if (!data) return;
        try
        {
            if (type == APT_PROPERTIES_LEGACY) publish(*static_cast<LLAvatarLegacyData*>(data));
            else if (type == APT_PROPERTIES) publish(*static_cast<LLAvatarData*>(data));
        }
        catch (const std::bad_alloc&) { /* keep the previous usable metadata */ }
    }

    template<class Data> void publish(const Data& data)
    {
        if (data.avatar_id.isNull()) return;
        for (auto& entry : entries)
            if (entry.id == data.avatar_id)
            {
                auto caption = utf8str_truncate(data.caption_text, 80);
                auto bio = utf8str_truncate(data.about_text, 256);
                LLAvatarIconIDCache::getInstance()->add(entry.id, data.image_id);
                entry.caption.swap(caption); entry.bio.swap(bio); entry.received = true;
                return;
            }
    }

    void release(ProfileEntry& entry)
    {
        if (entry.observed && LLAvatarPropertiesProcessor::instanceExists())
            LLAvatarPropertiesProcessor::getInstance()->removeObserver(entry.id, this);
        entry = ProfileEntry{};
    }

    ProfileEntry* find(const LLUUID& id, bool details)
    {
        if (id.isNull()) return nullptr;
        const F64 now = LLTimer::getTotalSeconds();
        ProfileEntry* entry = nullptr;
        for (auto& candidate : entries) if (candidate.id == id) { entry = &candidate; break; }
        if (!entry)
        {
            for (auto& candidate : entries)
                if (candidate.id.isNull() || now - candidate.used > 30.0)
                { release(candidate); entry = &candidate; entry->id = id; break; }
        }
        if (!entry)
            for (auto& candidate : entries)
                if (candidate.received && !candidate.details)
                { release(candidate); entry = &candidate; entry->id = id; break; }
        if (!entry) return nullptr;
        entry->details |= details;
        entry->used = now;
        if (now >= nextRequest) { nextRequest = now + 1.0; remainingRequests = 8; }
        const bool needIcon = LLAvatarIconIDCache::getInstance()->get(id) == nullptr;
        if ((needIcon || (details && !entry->received)) && gAgent.getRegion() && remainingRequests &&
            (entry->requested < 0 || now - entry->requested >= 15.0)) // a dropped reply is asked again soon
        {
            auto* processor = LLAvatarPropertiesProcessor::getInstance();
            if (!entry->observed) { processor->addObserver(id, this); entry->observed = true; }
            entry->requested = now; --remainingRequests;
            // The same coalesced, pending-request-limited call as LLAvatarIconCtrl.
            // Cards need only the start of the bio, not the much larger full profile.
            processor->sendAvatarLegacyPropertiesRequest(id);
        }
        return entry;
    }
};

Profiles sProfiles;

std::string picture(const LLUUID& id, F32 area, LLGLTexture::EBoostLevel boost)
{
    if (!ssnewui::avatarPresentationAllowed(id)) return {};
    if (const auto* image = LLAvatarIconIDCache::getInstance()->get(id); image && image->notNull())
    {
        if (boost == LLGLTexture::BOOST_PREVIEW)
        {
            const F32 demand = std::max(area, 512.f * 512.f);
            LLViewerFetchedTexture* texture = LLViewerTextureManager::getFetchedTexture(*image, FTT_DEFAULT, true, LLGLTexture::BOOST_PREVIEW);
            if (texture && texture->isMissingAsset())
            {
                LLAvatarIconIDCache::getInstance()->remove(id);
                return {};
            }
            if (texture)
            {
                if (texture->getBoostLevel() < LLGLTexture::BOOST_PREVIEW)
                    texture->setBoostLevel(LLGLTexture::BOOST_PREVIEW);
                std::string source = SSRmlUiAtlas::instance().viewerImageSource(texture, demand);
                if (!source.empty()) return source;
            }
            // Fall back to an already-resident icon only while the full-resolution preview uploads.
            LLViewerFetchedTexture* icon = LLViewerTextureManager::getFetchedTexture(*image, FTT_DEFAULT, true, LLGLTexture::BOOST_ICON);
            if (icon && !icon->isMissingAsset())
                return SSRmlUiAtlas::instance().viewerImageSource(icon, area);
            return {};
        }
        LLViewerFetchedTexture* texture = LLViewerTextureManager::getFetchedTexture(*image, FTT_DEFAULT, true, LLGLTexture::BOOST_ICON);
        if (texture && texture->isMissingAsset())
        {
            // the picture id cached (on disk, across sessions) names an asset the server no longer has: a
            // changed profile picture whose old one was deleted. Forget it so the profile is asked again.
            LLAvatarIconIDCache::getInstance()->remove(id);
            return {};
        }
        return SSRmlUiAtlas::instance().viewerImageSource(texture, area);
    }
    return {};
}
}

std::string ssnewui::avatarPictureSource(const LLUUID& id, F32 area, bool allowRequest)
{
    if (!avatarPresentationAllowed(id)) return {};
    try
    {
        if (allowRequest && !LLAvatarIconIDCache::getInstance()->get(id)) sProfiles.find(id, false);
        // BOOST_ICON downscales decoded raw images to 32x32; use BOOST_PREVIEW for larger card avatars.
        const auto boost = area > 32.f * 32.f ? LLGLTexture::BOOST_PREVIEW : LLGLTexture::BOOST_ICON;
        return picture(id, area, boost);
    }
    catch (const std::bad_alloc&) { return {}; }
}

ssnewui::AvatarProfile ssnewui::avatarProfile(const LLUUID& id, F32 area)
{
    if (!avatarPresentationAllowed(id)) return {};
    try
    {
        AvatarProfile result;
        if (auto* entry = sProfiles.find(id, true))
        { result.caption = entry->caption; result.bio = entry->bio; result.ready = entry->received; }
        result.pictureSource = picture(id, area, LLGLTexture::BOOST_PREVIEW);
        return result;
    }
    catch (const std::bad_alloc&) { return {}; }
}

void ssnewui::clearAvatarProfiles()
{
    for (auto& entry : sProfiles.entries) sProfiles.release(entry);
    sProfiles.nextRequest = 0;
    sProfiles.remainingRequests = 0;
}

std::string ssnewui::newuiAvatarName(const LLUUID& id)
{
    try
    {
        auto value=readName(id);
        if (id.notNull()) watchName(id,value);
        return value;
    }
    catch (const std::bad_alloc&) { return "Loading..."; }
}
std::string ssnewui::newuiAvatarSearch(const LLUUID& id)
{
    if (!avatarPresentationAllowed(id)) return {};
    LLAvatarName name;
    return LLAvatarNameCache::get(id,&name) ? newuiAvatarSearch(name) : std::string();
}
std::string ssnewui::newuiAvatarSortName(const LLUUID& id)
{
    if (!avatarPresentationAllowed(id)) return "Resident";
    LLAvatarName name;
    return LLAvatarNameCache::get(id,&name) ? newuiAvatarName(name,false) : std::string("Loading...");
}
bool ssnewui::newuiShowUsernames()
{
    static LLCachedControl<bool> append(gSavedSettings, "UINewShowUsernames", false);
    return append;
}
uint64_t ssnewui::newuiAvatarNameRevision()
{
    static bool append=newuiShowUsernames();
    const bool setting=newuiShowUsernames();
    if (setting!=append) { append=setting; ++sNameRevision; }
    const F64 now=LLTimer::getTotalSeconds();
    if (now>=sNamePoll)
    {
        sNamePoll=now+0.25;
        try
        {
            for (size_t i=0;i<sNameIDs.size();++i)
                if (sNameIDs[i].notNull())
                {
                    auto value=readName(sNameIDs[i]);
                    if (value!=sNameValues[i]) { sNameValues[i]=std::move(value); ++sNameRevision; }
                }
        }
        catch (const std::bad_alloc&) {} // keep previous labels; retry on a later metadata tick
    }
    return sNameRevision;
}
