// #703 The login card's account pictures (ssnewuiloginpicture.h). In world: the agent's own profile answers with its
// picture id once a login, and the picture is written only when it changed; before login: a missing or stale picture
// of a saved Second Life account comes from the public resident page, in a coroutine. The rules are sslogin's.
#include "llviewerprecompiledheaders.h"
#include "ssnewuiloginpicture.h"

#include "llagent.h"
#include "llapp.h"
#include "llavatarpropertiesprocessor.h"
#include "llcallbacklist.h"
#include "llcorehttputil.h"
#include "llcoros.h"
#include "lldate.h"
#include "lldir.h"
#include "llfile.h"
#include "llhttpconstants.h"
#include "llimagejpeg.h"
#include "llimagepng.h"
#include "llviewernetwork.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"

#include <cstring>
#include <new>
#include <set>

namespace
{
int64_t now() { return static_cast<int64_t>(LLDate::now().secondsSinceEpoch()); }

void writeInfo(const std::string& path, const sslogin::PictureInfo& info)
{
    llofstream file(path.c_str(), std::ios::trunc);
    if (file.is_open())
        file << sslogin::pictureInfoJson(info);
    else
        LL_WARNS_ONCE("LoginPicture") << "Could not write " << path << LL_ENDL;
}

// The picture's centre square, at most 128 px, as a PNG. The source is a copy (any component count).
bool writePicture(const LLImageRaw& src, const std::string& path)
{
    const int w = src.getWidth(), h = src.getHeight(), comps = src.getComponents();
    const sslogin::Crop crop = sslogin::pictureCrop(w, h);
    if (!crop.side || comps < 1 || comps > 4 || !src.getData())
        return false;
    try
    {
        // The square in RGB(A): grey and grey+alpha are spread to RGB(A), as the PNG writer takes 3 or 4 components.
        const int outComps = comps == 2 || comps == 4 ? 4 : 3;
        LLPointer<LLImageRaw> square = new LLImageRaw(U16(crop.side), U16(crop.side), S8(outComps));
        U8* dst = square->getData();
        if (!dst)
            return false;
        const U8* data = src.getData();
        for (int y = 0; y < crop.side; ++y)
            for (int x = 0; x < crop.side; ++x)
            {
                const U8* p = data + (size_t(crop.y + y) * size_t(w) + size_t(crop.x + x)) * size_t(comps);
                U8* q = dst + (size_t(y) * size_t(crop.side) + size_t(x)) * size_t(outComps);
                if (comps >= 3)
                    std::memcpy(q, p, size_t(outComps));
                else
                {
                    q[0] = q[1] = q[2] = p[0];
                    if (outComps == 4)
                        q[3] = p[1];
                }
            }
        if (crop.out != crop.side && !square->scale(crop.out, crop.out))
            return false;
        LLPointer<LLImagePNG> png = new LLImagePNG();
        if (!png->encode(square, 0.f) || !png->save(path))
        {
            LL_WARNS_ONCE("LoginPicture") << "Could not save " << path << LL_ENDL;
            return false;
        }
        return true;
    }
    catch (const std::bad_alloc&)
    {
        return false;
    }
}

// ---- in world ----
// 2026-11-29 in-world test: nothing was written and nothing logged. inWorld returned at once while nothing had made the
// properties processor yet (it is made on first use; LLAgentPicksInfo is the first, after this call), and the picture
// was fetched at BOOST_ICON, which scales every decode to 32 px before a callback sees it. Now every step that can fail
// warns once, and a written picture says so.

struct Pending
{
    std::string          png, info;
    sslogin::PictureInfo meta;
    LLUUID               image;
    S32                  oldBoost = LLGLTexture::BOOST_NONE; // the texture's boost before ours (put back at its last level)
    bool                 waiting  = false;                   // the texture's callback still owes an answer
    bool                 written  = false;
};
// One picture a session (inWorld runs once). Never freed: the texture's callback can run as the texture list goes at exit.
Pending& pending()
{
    static Pending* p = new Pending;
    return *p;
}

// The picture's texture as it decodes: used at the first level 128 px across (or its last), once.
void onPictureLoaded(bool success, LLViewerFetchedTexture* tex, LLImageRaw* src, LLImageRaw*, S32, bool final, void* userdata)
{
    Pending* p = static_cast<Pending*>(userdata);
    if (!p)
        return;
    if ((final || !success) && tex)
        tex->setBoostLevel(p->oldBoost); // (its last call: as a closed texture preview does)
    if (!p->waiting || LLApp::isExiting())
        return;
    if (!success)
    {
        p->waiting = false;
        LL_WARNS_ONCE("LoginPicture") << "The account picture " << p->image << " did not load (missing, or given up): not cached" << LL_ENDL;
        return;
    }
    if (!src || src->isBufferInvalid() || !sslogin::pictureReady(src->getWidth(), src->getHeight(), final))
    {
        if (final)
        {
            p->waiting = false;
            LL_WARNS_ONCE("LoginPicture") << "The account picture " << p->image << " gave no pixels at its last level: not cached" << LL_ENDL;
        }
        return;
    }
    p->waiting = false;
    LLPointer<LLImageRaw> copy;
    try
    {
        LLImageDataSharedLock lock(src); // (src is the texture's own saved image)
        copy = new LLImageRaw(static_cast<const U8*>(src->getData()), U16(src->getWidth()), U16(src->getHeight()),
                              S8(src->getComponents()));
    }
    catch (const std::bad_alloc&)
    {
        copy = nullptr;
    }
    const int fw = tex ? tex->getFullWidth() : 0, fh = tex ? tex->getFullHeight() : 0;
    if (copy.isNull() || copy->isBufferInvalid())
    {
        LL_WARNS_ONCE("LoginPicture") << "Out of memory copying the account picture: not cached" << LL_ENDL;
        return;
    }
    if (!writePicture(*copy, p->png))
    {
        LL_WARNS_ONCE("LoginPicture") << "Could not make the account picture's PNG (" << copy->getWidth() << "x" << copy->getHeight()
                                      << ", " << S32(copy->getComponents()) << " components) at " << p->png << LL_ENDL;
        return;
    }
    p->written     = true;
    p->meta.aspect = fw > 0 && fh > 0 ? float(fw) / float(fh) : float(copy->getWidth()) / float(copy->getHeight());
    writeInfo(p->info, p->meta);
    LL_INFOS("LoginPicture") << "Cached the account picture " << p->meta.imageId << " (" << copy->getWidth() << "x" << copy->getHeight()
                             << " of " << fw << "x" << fh << ") at " << p->png << LL_ENDL;
}

// The picture still not written a while after it was asked for: say what its texture is doing (once).
void pictureLate()
{
    const Pending& p = pending();
    if (!p.waiting || LLApp::isExiting())
        return;
    LLViewerFetchedTexture* tex = gTextureList.findImage(p.image, TEX_LIST_STANDARD);
    LL_WARNS_ONCE("LoginPicture") << "The account picture has not loaded after " << sslogin::kPictureWaitSeconds << " s: "
                                  << (tex ? tex->fetchDiagString() : std::string("no texture")) << LL_ENDL;
}

void askProfile(sslogin::ProfileAsk how)
{
    LLAvatarPropertiesProcessor* processor = LLAvatarPropertiesProcessor::getInstance();
    if (how == sslogin::ProfileAsk::Cap)
        processor->sendAvatarPropertiesRequest(gAgentID); // the AgentProfile capability, as the profile asks
    else if (how == sslogin::ProfileAsk::Legacy)
        processor->sendAvatarLegacyPropertiesRequest(gAgentID); // the UDP request
}

class OwnProfile final : public LLAvatarPropertiesObserver
{
public:
    std::string         png, info;
    sslogin::ProfileAsk asked = sslogin::ProfileAsk::None;
    bool                heard = false; // the profile answered

    void processProperties(void* data, EAvatarProcessorType type) override
    {
        if (!data || heard)
            return;
        LLUUID avatar, image;
        if (type == APT_PROPERTIES_LEGACY)
        {
            const auto* d = static_cast<const LLAvatarLegacyData*>(data);
            avatar = d->avatar_id;
            image  = d->image_id;
        }
        else if (type == APT_PROPERTIES)
        {
            const auto* d = static_cast<const LLAvatarData*>(data);
            avatar = d->avatar_id;
            image  = d->image_id;
        }
        else
            return;
        if (avatar != gAgentID)
            return;
        heard = true;
        LLAvatarPropertiesProcessor::getInstance()->removeObserver(gAgentID, this); // once a login
        answered(image);
    }

    // No answer yet: ask again the other way (once), or say so.
    void late()
    {
        if (heard || LLApp::isExiting())
            return;
        const sslogin::ProfileAsk again = sslogin::profileAskAgain(asked, heard);
        LL_WARNS_ONCE("LoginPicture") << "No answer to the account's profile request ("
                                      << (asked == sslogin::ProfileAsk::Cap ? "AgentProfile capability" : "UDP request") << ") after "
                                      << sslogin::kProfileWaitSeconds << " s"
                                      << (again == sslogin::ProfileAsk::None ? ": the picture is not cached" : ": asking with the UDP request")
                                      << LL_ENDL;
        if (again == sslogin::ProfileAsk::None)
        {
            LLAvatarPropertiesProcessor::getInstance()->removeObserver(gAgentID, this);
            return;
        }
        asked = again;
        askProfile(again);
        doAfterInterval([this]() { late(); }, sslogin::kProfileWaitSeconds);
    }

    void answered(const LLUUID& image)
    {
        const sslogin::PictureInfo before = SSNewUILoginPicture::readInfo(info);
        const bool exists = gDirUtilp->fileExists(png);
        sslogin::PictureInfo meta;
        meta.agentId = gAgentID.asString(); // (the web refresh before the next login needs it)
        meta.imageId = image.asString();
        meta.fetched = now();
        meta.aspect  = before.aspect;
        switch (sslogin::pictureStep(meta.imageId, before.imageId, exists))
        {
            case sslogin::PictureStep::Keep:
                writeInfo(info, meta); // the picture as it is: only when it was checked
                LL_INFOS("LoginPicture") << "The account picture is unchanged" << (image.isNull() ? " (none)" : "") << LL_ENDL;
                break;
            case sslogin::PictureStep::Remove:
                LLFile::remove(png, ENOENT);
                writeInfo(info, meta);
                LL_INFOS("LoginPicture") << "The account has no picture now: the cached one is removed" << LL_ENDL;
                break;
            case sslogin::PictureStep::Write:
            {
                // Boosted as a texture preview's Save As is (LLGLTexture::BOOST_PREVIEW): the decode as it is, where the
                // icon boost scales it to 32 px before a callback sees it. The old boost comes back at its last level.
                LLViewerFetchedTexture* tex = LLViewerTextureManager::getFetchedTexture(image, FTT_DEFAULT, true, LLGLTexture::BOOST_NONE);
                if (!tex)
                {
                    LL_WARNS_ONCE("LoginPicture") << "No texture for the account picture " << image << ": not cached" << LL_ENDL;
                    break;
                }
                Pending& p = pending();
                p.png      = png;
                p.info     = info;
                p.meta     = meta;
                p.image    = image;
                p.oldBoost = tex->getBoostLevel();
                p.waiting  = true;
                tex->setBoostLevel(llmax(p.oldBoost, S32(LLGLTexture::BOOST_PREVIEW)));
                tex->setLoadedCallback(onPictureLoaded, 0, true, false, &p, nullptr);
                doAfterInterval([]() { pictureLate(); }, sslogin::kPictureWaitSeconds);
                break;
            }
        }
    }
};

OwnProfile sOwnProfile;
bool       sAsked = false;
} // namespace

void SSNewUILoginPicture::inWorld()
{
    if (sAsked)
        return;
    sAsked = true; // (once a session, whatever happens below)
    if (gAgentID.isNull())
    {
        LL_WARNS_ONCE("LoginPicture") << "No agent id in world: the account picture is not cached" << LL_ENDL;
        return;
    }
    if (gDirUtilp->getLindenUserDir().empty())
    {
        LL_WARNS_ONCE("LoginPicture") << "No account folder: the account picture is not cached" << LL_ENDL;
        return;
    }
    LLGridManager* grids = LLGridManager::getInstance();
    const std::string dir = gDirUtilp->getLindenUserDir() + gDirUtilp->getDirDelimiter();
    sOwnProfile.png  = dir + sslogin::accountFileName(grids->isInProductionGrid(), grids->getGridId(), "login_picture", "png");
    sOwnProfile.info = dir + sslogin::accountFileName(grids->isInProductionGrid(), grids->getGridId(), "login_picture", "json");
    // Made here if nothing made it yet (it is made on first use; by STATE_STARTED nothing may have).
    LLAvatarPropertiesProcessor* processor = LLAvatarPropertiesProcessor::getInstance();
    processor->addObserver(gAgentID, &sOwnProfile);
    sOwnProfile.asked = sslogin::profileAsk(!gAgent.getRegionCapability("AgentProfile").empty());
    askProfile(sOwnProfile.asked);
    doAfterInterval([]() { sOwnProfile.late(); }, sslogin::kProfileWaitSeconds);
}

sslogin::PictureInfo SSNewUILoginPicture::readInfo(const std::string& infoPath)
{
    llifstream file(infoPath.c_str());
    if (!file.is_open())
        return sslogin::PictureInfo();
    char buffer[1024] = {};
    file.read(buffer, sizeof(buffer) - 1);
    return sslogin::parsePictureInfo(std::string(buffer, size_t(file.gcount())));
}

// ---- before login: the public resident page ----
namespace
{
// One GET in the coroutine (it suspends; the main loop runs on). Empty on any failure.
LLSD::Binary fetch(const std::string& url, const char* accept, size_t maxBytes)
{
    LLCoreHttpUtil::HttpCoroutineAdapter::ptr_t adapter(
        new LLCoreHttpUtil::HttpCoroutineAdapter("LoginPicture", LLCore::HttpRequest::DEFAULT_POLICY_ID));
    LLCore::HttpRequest::ptr_t request(new LLCore::HttpRequest);
    LLCore::HttpOptions::ptr_t options(new LLCore::HttpOptions);
    LLCore::HttpHeaders::ptr_t headers(new LLCore::HttpHeaders);
    options->setRetries(0);
    options->setTimeout(20);
    options->setTransferTimeout(20);
    options->setFollowRedirects(true);
    options->setMaxBodyBytes(maxBytes);
    headers->append(HTTP_OUT_HEADER_ACCEPT, accept);
    headers->append(HTTP_OUT_HEADER_COOKIE, ""); // no cookies
    const LLSD result = adapter->getRawAndSuspend(request, url, options, headers);
    if (LLApp::isExiting())
        return LLSD::Binary();
    const LLCore::HttpStatus status =
        LLCoreHttpUtil::HttpCoroutineAdapter::getStatusFromLLSD(result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS]);
    const LLSD& raw = result[LLCoreHttpUtil::HttpCoroutineAdapter::HTTP_RESULTS_RAW];
    if (!status || !raw.isBinary() || raw.asBinary().size() > maxBytes)
    {
        LL_DEBUGS("LoginPicture") << "No answer from " << url << ": " << status.toString() << LL_ENDL;
        return LLSD::Binary();
    }
    return raw.asBinary();
}

void webCoro(sslogin::PictureInfo info, std::string png, std::string infoPath, std::function<void()> changed)
{
    const LLSD::Binary page = fetch(sslogin::residentUrl(info.agentId), "text/html", 512 * 1024);
    if (page.empty())
        return; // (the cache stays, or the initials)
    const sslogin::WebAnswer answer = sslogin::parseResidentPage(std::string(page.begin(), page.end()), info.agentId);
    if (answer.kind == sslogin::WebPage::Unknown)
        return;
    sslogin::PictureInfo meta = info;
    meta.fetched = now();
    const bool exists = gDirUtilp->fileExists(png);
    if (answer.kind == sslogin::WebPage::NoPicture)
    {
        meta.imageId = "00000000-0000-0000-0000-000000000000";
        if (exists)
            LLFile::remove(png, ENOENT);
        writeInfo(infoPath, meta);
        if (exists && changed)
            changed();
        return;
    }
    if (answer.imageId == info.imageId && exists)
    {
        writeInfo(infoPath, meta); // the same picture: checked now
        return;
    }
    const LLSD::Binary jpeg = fetch(sslogin::pictureUrl(answer.imageId), "image/jpeg", 2 * 1024 * 1024);
    if (jpeg.empty())
        return;
    try
    {
        LLPointer<LLImageJPEG> formatted = new LLImageJPEG();
        U8* dst = formatted->allocateData(S32(jpeg.size()));
        if (!dst)
            return;
        std::memcpy(dst, jpeg.data(), jpeg.size());
        LLPointer<LLImageRaw> raw = new LLImageRaw();
        if (!formatted->updateData() || !formatted->decode(raw, 0.f) || raw->isBufferInvalid() || raw->getWidth() <= 0)
            return;
        // The service serves every picture at 4:3: back to the picture's own shape (as the last login saw it).
        const sslogin::Size full = sslogin::webFullFrame(raw->getWidth(), raw->getHeight(), info.aspect);
        if ((full.w != raw->getWidth() || full.h != raw->getHeight()) && !raw->scale(full.w, full.h))
            return;
        if (!writePicture(*raw, png))
            return;
    }
    catch (const std::bad_alloc&)
    {
        return;
    }
    meta.imageId = answer.imageId;
    writeInfo(infoPath, meta);
    LL_INFOS("LoginPicture") << "Refreshed a saved account's picture from the web" << LL_ENDL;
    if (changed)
        changed();
}

std::set<std::string> sWebStarted; // agent ids asked this session
} // namespace

void SSNewUILoginPicture::refreshFromWeb(const sslogin::PictureInfo& info, const std::string& pngPath, const std::string& infoPath,
                                         const std::function<void()>& changed)
{
    if (sslogin::residentUrl(info.agentId).empty() || !sWebStarted.insert(info.agentId).second)
        return;
    LLCoros::instance().launch("SSNewUILoginPicture::web", [info, pngPath, infoPath, changed]() { webCoro(info, pngPath, infoPath, changed); });
}
