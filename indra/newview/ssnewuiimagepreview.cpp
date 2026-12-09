// #703 The chat image preview in the new interface: an image from a chat link in a native window, one per link,
// routed from the classic "chat_image_preview" floater (LLFloaterChatImage; ssnewuiwindowroute.h) on the window
// framework (ssnewuiwindow.h: it floats, docks, tabs, remembers its place and size). What it shows and offers is
// ssnewuiimagepreviewrules.h (ssimage, host-tested); the document SSNewUIImagePreviewDocs::kImagePreviewRml, its
// model ssnewuiimagepreviewview.h.
//
// The classic window's paths, never a new one: the image is fetched again through LLChatImageCache::requestFull
// (the thumbnail cache keeps no original bytes; the fetch re-checks the link, LLChatImageCache::checkUrl), its
// frames become local viewer textures as the classic window makes them and are drawn as resident viewer images
// (SSRmlUiAtlas::viewerImageSource); Open in browser is LLUrlAction::openURLExternal (the link policy and the
// confirm for an external link, LLWeb::loadURLExternal), Copy link LLUrlAction::copyURLToClipboard, Save to disk
// and Upload to inventory the classic window's own LLFloaterChatImage::saveImage / uploadImage (the same file
// picker, the same upload floater). An animated GIF / WebP plays unless ChatImageAnimate is "never", as classic.
// Keys while it is the active window: Ctrl+C copies the link (the image_preview_copy_link key command); Esc lets the window go, as
// every window (rule 2.7: it never closes one).
#include "llviewerprecompiledheaders.h"

#include "ssnewuiwindow.h"
#include "ssnewuiwindowkinds.h"
#include "ssnewuiimagepreviewdocs.h"
#include "ssnewuiimagepreviewrules.h"
#include "ssnewuiimagepreviewview.h"
#include "ssrmluiatlas.h"

#include "llcallbacklist.h"
#include "llchatimagecache.h"
#include "llfloaterchatimage.h"
#include "llfloaterreg.h"
#include "lltimer.h"
#include "lltrans.h"
#include "llurlaction.h"
#include "llviewercontrol.h"
#include "llviewertexture.h"
#include "llviewertexturelist.h"
#include "slkeycommands.h"

#include <RmlUi/Core/DataModelHandle.h>
#include <RmlUi/Core/Event.h>
#include <memory>
#include <new>

namespace
{
constexpr char kKind[]       = "image";
constexpr F64  kTouchPeriod  = 0.5; // a shown picture's lease kept (the atlas forgets one unused for 30 s)
constexpr F64  kCopiedFor    = 1.5; // "Link copied" in the footer

std::string word(const char* name) { return LLTrans::getString(name); }

class ImageWindow final : public SSNewUIWindow
{
public:
    explicit ImageWindow(const std::string& url) : mUrl(url), mSelf(std::make_shared<ImageWindow*>(this))
    {
        mV.wOpen    = word("NewUIImageOpen");
        mV.wSave    = word("NewUIImageSave");
        mV.wLoading = word("NewUIImageLoading");
        mV.wFailed  = word("NewUIImageFailed");
        if (url.compare(0, 8, "texture:") == 0)
        {
            const size_t sep = url.find('|', 8);
            const std::string idStr = sep == std::string::npos ? url.substr(8) : url.substr(8, sep - 8);
            mTextureId.set(idStr, false);
            mIsTexture = true;
            mV.web     = false;
            mTitle     = (sep != std::string::npos && sep + 1 < url.size()) ? url.substr(sep + 1) : word("NewUIImageTitle");
            mV.url     = mTitle;
            if (mTextureId.isNull())
                fail(std::string());
            else
                mTexture = LLViewerTextureManager::getFetchedTexture(mTextureId, FTT_DEFAULT, true, LLGLTexture::BOOST_PREVIEW);
            return;
        }
        mV.url      = url;
        mTitle      = ssimage::title(url);
        mV.info     = ssimage::host(url); // (the footer names the site until the image's size and type are known)
        mInfo       = mV.info;
        // Fetched again (user-initiated, as the classic window): the thumbnail cache keeps no original bytes.
        const std::weak_ptr<ImageWindow*> self = mSelf;
        mTicket = LLChatImageCache::instance().requestFull(mUrl,
            [self](const LLChatImageCache::FullResult& result)
            {
                if (const std::shared_ptr<ImageWindow*> alive = self.lock())
                    (*alive)->onLoaded(result);
            });
    }
    ~ImageWindow() override
    {
        mSelf.reset();
        cancel();
        release();
    }

    const std::string& url() const { return mUrl; }

    const char* rml() const override { return SSNewUIImagePreviewDocs::kImagePreviewRml; }
    const char* model() const override { return "imgprev"; }
    bool        bind(Rml::DataModelConstructor& m) override
    {
        if (mEvents.empty())
            addEvents();
        return ssimage::bind(m, mV, mEvents.dispatcher());
    }

    bool sync(F64 now) override
    {
        if (mClosed)
            return false;
        setTitle(mTitle); // (the framework names it after its kind until here)
        if (mCopiedUntil > 0.0 && now >= mCopiedUntil)
        {
            mCopiedUntil = 0.0;
            setInfo(mInfo);
        }
        if (!mRetire.empty())
        {
            // the frame shown before the last one: its lease goes once the new one has been drawn
            SSRmlUiAtlas::instance().forgetViewerImageSource(mRetire);
            mRetire.clear();
        }
        if (mIsTexture)
        {
            showTexture(now);
            return mV.loading;
        }
        if (mState == ssimage::State::Ready && !mImage.frames.empty())
            showFrame(now);
        // the spinner turns while it shows: the document is captured each frame meanwhile
        return mV.loading;
    }
    void mediaChanged() override { mRefreshNow = true; }

    bool onKey(KEY key, MASK mask) override
    {
        if (SLKeyCommands::instance().matches("image_preview_copy_link", key, mask))
        {
            copyLink();
            return true;
        }
        return false;
    }

    void onClosed() override
    {
        mClosed = true;
        cancel();
        release();
    }

    std::vector<WhereRow> whereRows() override
    {
        if (mIsTexture)
            return {};
        std::vector<WhereRow> rows;
        for (const ssimage::Row& r : ssimage::moreRows(mState))
        {
            WhereRow row;
            row.label = word(r.act == ssimage::Act::Copy ? "NewUIImageCopyLink" : "NewUIImageUpload");
            row.off   = !r.on;
            const std::string url = mUrl;
            const ssimage::Act act = r.act;
            row.run = [url, act]()
            {
                if (ImageWindow* w = find(url))
                {
                    if (act == ssimage::Act::Copy)
                        w->copyLink();
                    else
                        w->upload();
                }
            };
            rows.push_back(std::move(row));
        }
        return rows;
    }

    static ImageWindow* find(const std::string& url)
    {
        for (SSNewUIWindow* w : SSNewUIWindows::instance().windows())
            if (w && w->kind == kKind)
                if (ImageWindow* i = dynamic_cast<ImageWindow*>(w); i && i->url() == url)
                    return i;
        return nullptr;
    }

private:
    // ---- the document's events (an event table, ssparts::Events), ipev('name') ----
    void addEvents()
    {
        // the link policy and the confirm for an external link (LLWeb)
        mEvents.on("open", [this](Rml::Event&, const ssparts::EvArgs&) { LLUrlAction::openURLExternal(mUrl); });
        mEvents.on("save", [this](Rml::Event&, const ssparts::EvArgs&)
        {
            if (mV.canSave)
                LLFloaterChatImage::saveImage(mUrl, mMime, mBytes);
        });
    }

    void copyLink()
    {
        LLUrlAction::copyURLToClipboard(mUrl);
        mCopiedUntil = LLTimer::getTotalSeconds() + kCopiedFor;
        setInfo(word("NewUIImageCopied"));
    }

    void upload()
    {
        if (mState == ssimage::State::Ready)
            LLFloaterChatImage::uploadImage(mUrl, mMime, mBytes);
    }

    void setInfo(const std::string& text)
    {
        if (text == mV.info)
            return;
        mV.info = text;
        dirty("info");
    }

    void onLoaded(const LLChatImageCache::FullResult& result)
    {
        mTicket = 0;
        if (mClosed)
            return;
        if (!result.ok || result.raw.isNull())
        {
            fail(result.reason);
            return;
        }
        release();
        // One texture per frame (an animated GIF / WebP), else the image: as the classic window makes them.
        const bool   animated = result.frames.size() > 1 && result.delays.size() == result.frames.size();
        const size_t count    = animated ? result.frames.size() : 1;
        S64          pixels   = 0;
        for (size_t i = 0; i < count; ++i)
        {
            const LLImageRaw* raw = animated ? result.frames[i].get() : result.raw.get();
            LLPointer<LLViewerTexture> tex = raw ? LLViewerTextureManager::getLocalTexture(raw, false) : LLPointer<LLViewerTexture>();
            if (tex.isNull())
                break; // keep the frames made so far
            tex->setBoostLevel(LLGLTexture::BOOST_THUMBNAIL);
            mImage.frames.push_back(tex);
            pixels += (S64)raw->getWidth() * raw->getHeight() * raw->getComponents();
        }
        if (mImage.frames.empty())
        {
            fail(std::string());
            return;
        }
        if (animated)
        {
            mImage.delays.assign(result.delays.begin(), result.delays.begin() + mImage.frames.size());
            mImage.loops = result.loops;
            mImage.updateDuration();
        }
        mW     = result.orig_w;
        mH     = result.orig_h;
        mMime  = result.mime;
        mBytes = result.bytes;
        mHeld  = pixels + (mBytes ? (S64)mBytes->size() : 0);
        LLChatImageCache::instance().addFloaterBytes(mHeld);
        mState = ssimage::State::Ready;

        LLStringUtil::format_map_t args;
        args["[TYPE]"]   = ssimage::typeName(mMime);
        args["[FRAMES]"] = llformat("%d", (S32)mImage.frames.size());
        const std::string type = mImage.isAnimated() ? LLTrans::getString(result.truncated ? "NewUIImageAnimatedCut" : "NewUIImageAnimated", args)
                                                     : std::string(ssimage::typeName(mMime));
        args.clear();
        args["[WIDTH]"]  = llformat("%d", mW);
        args["[HEIGHT]"] = llformat("%d", mH);
        args["[TYPE]"]   = type;
        args["[SIZE]"]   = llformat("%.1f", mBytes ? (F32)mBytes->size() / 1024.f : 0.f);
        mInfo            = LLTrans::getString("NewUIImageInfo", args);
        if (mCopiedUntil <= 0.0)
            setInfo(mInfo);
        mV.canSave = ssimage::canSave(mState, mBytes ? mBytes->size() : 0);
        dirty("canSave");
        mPlayTime = mLastPlay = 0.0;
        mShown    = size_t(-1);
        mRefreshNow = true; // the picture shows at the next sync (once its texture is resident: the spinner meanwhile)
    }

    void fail(const std::string& why)
    {
        mState      = ssimage::State::Failed;
        mV.loading  = false;
        mV.failed   = true;
        mV.reason   = ssimage::reason(why, word("NewUIImageUnknownError"));
        mV.canSave  = false;
        for (const char* v : { "loading", "failed", "reason", "canSave" })
            dirty(v);
    }

    void showTexture(F64 now)
    {
        if (mState == ssimage::State::Failed || mTexture.isNull())
            return;
        if (mTexture->isMissingAsset())
        {
            fail(std::string());
            return;
        }
        if (!mRefreshNow && now < mNextTouch && mV.ready)
            return;
        mRefreshNow = false;
        Rml::Vector2i dims{ 0, 0 };
        constexpr F32 area = 1024.f * 1024.f;
        const std::string src = SSRmlUiAtlas::instance().viewerImageSource(mTexture.get(), area, &dims);
        if (src.empty())
            return;
        mNextTouch = now + kTouchPeriod;
        const S32 w = mTexture->getFullWidth() > 0 ? mTexture->getFullWidth() : dims.x;
        const S32 h = mTexture->getFullHeight() > 0 ? mTexture->getFullHeight() : dims.y;
        if (w <= 0 || h <= 0)
            return;
        if (src == mSource && w == mW && h == mH && mV.ready)
            return;
        if (!mSource.empty() && mSource != src)
            mRetire = mSource;
        mSource = src;
        mW      = w;
        mH      = h;
        mState  = ssimage::State::Ready;
        mV.pic  = "llpicture('" + src + "' " + std::to_string(mW) + " " + std::to_string(mH) + ")";
        dirty("pic");
        setInfo(llformat("%d x %d", mW, mH));
        if (!mV.ready)
        {
            mV.ready   = true;
            mV.loading = false;
            dirty("ready");
            dirty("loading");
        }
    }

    // The frame to show now (an animation plays across consecutive frames, as the classic window's draw) as a
    // resident viewer image; its lease touched while it shows.
    void showFrame(F64 now)
    {
        static LLCachedControl<S32> animate(gSavedSettings, "ChatImageAnimate", 2);
        size_t index = 0;
        if (ssimage::plays(mImage.isAnimated(), animate()))
        {
            if (mLastPlay > 0.0 && now - mLastPlay > 0.0 && now - mLastPlay < 0.5)
                mPlayTime += now - mLastPlay;
            mLastPlay     = now;
            bool finished = false;
            index         = std::min(mImage.frameAt(mPlayTime, finished), mImage.frames.size() - 1);
        }
        if (index == mShown && !mRefreshNow && now < mNextTouch)
            return;
        mRefreshNow = false;
        const F32         area = F32(std::max(1, mW)) * F32(std::max(1, mH));
        const std::string src  = SSRmlUiAtlas::instance().viewerImageSource(mImage.frames[index].get(), area);
        if (src.empty())
            return; // not on the GPU yet: the frame shown stays (or the spinner)
        mNextTouch = now + kTouchPeriod;
        if (src == mSource && index == mShown)
            return;
        if (!mSource.empty() && mSource != src)
            mRetire = mSource;
        mSource = src;
        mShown  = index;
        mV.pic  = "llpicture('" + src + "' " + std::to_string(mW) + " " + std::to_string(mH) + ")";
        dirty("pic");
        if (!mV.ready)
        {
            mV.ready   = true;
            mV.loading = false;
            dirty("ready");
            dirty("loading");
        }
    }

    void cancel()
    {
        if (mTicket != 0 && LLChatImageCache::instanceExists())
            LLChatImageCache::instance().cancelFull(mTicket);
        mTicket = 0;
    }

    void release()
    {
        if (!mRetire.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(mRetire);
        if (!mSource.empty())
            SSRmlUiAtlas::instance().forgetViewerImageSource(mSource);
        mRetire.clear();
        mSource.clear();
        if (mHeld > 0 && LLChatImageCache::instanceExists())
            LLChatImageCache::instance().addFloaterBytes(-mHeld);
        mHeld = 0;
        mImage.clear();
        mTexture = nullptr;
        mBytes.reset();
    }

    std::string                         mUrl, mTitle;
    LLUUID                              mTextureId;
    LLPointer<LLViewerFetchedTexture>   mTexture;
    bool                                mIsTexture = false;
    std::shared_ptr<ImageWindow*>       mSelf; // the fetch's callback finds the window through it while it lives
    ssimage::View                       mV;
    ssparts::Events                     mEvents; // its document's events (addEvents)
    ssimage::State                      mState  = ssimage::State::Loading;
    U32                                 mTicket = 0;
    LLChatImageAnim                     mImage; // one frame for a still
    S32                                 mW = 0, mH = 0;
    std::string                         mMime, mInfo;
    std::shared_ptr<std::vector<U8> >   mBytes;
    S64                                 mHeld = 0;
    std::string                         mSource, mRetire; // the picture's lease now, and the one it replaced
    size_t                              mShown = size_t(-1);
    F64                                 mPlayTime = 0.0, mLastPlay = 0.0, mNextTouch = 0.0, mCopiedUntil = 0.0;
    bool                                mRefreshNow = false, mClosed = false;
};

// Opens (or toggles) the window for `url`; run from the idle loop, never inside a click (a chat card's click runs
// inside RmlUi: opening a window there changed the document whose data-event expression was still running).
void showImageNow(const std::string& url, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!windows.active() || !LLFloaterReg::canShowInstance("chat_image_preview", LLSD(url)))
        return;
    ImageWindow* open = ImageWindow::find(url);
    if (toggle && open && windows.activeWindow() == open && !open->mMinimised)
    {
        windows.close(open);
        return;
    }
    windows.open(kKind, url, open == nullptr);
}
} // namespace

bool ssNewUIShowImagePreview(const std::string& url, bool toggle)
{
    SSNewUIWindows& windows = SSNewUIWindows::instance();
    if (!ssroute::opensNative(kKind, windows.routeState()))
        return false; // the classic window, as before (or inside the bypass: "Open classic image preview")
    if (url.empty() || !LLFloaterReg::canShowInstance("chat_image_preview", LLSD(url)))
        return true; // refused as the classic one would be: nothing opens
    doOnIdleOneTime([url, toggle]() { showImageNow(url, toggle); });
    return true;
}

void ssNewUIShowTexturePreview(const LLUUID& textureId, const std::string& title)
{
    if (textureId.isNull())
        return;
    const std::string arg = "texture:" + textureId.asString() + (title.empty() ? std::string() : "|" + title);
    doOnIdleOneTime([arg]()
    {
        SSNewUIWindows& windows = SSNewUIWindows::instance();
        if (!windows.active())
            return;
        ImageWindow* open = ImageWindow::find(arg);
        windows.open(kKind, arg, open == nullptr);
    });
}

bool ssNewUIIsImagePreview(const SSNewUIWindow* w) { return w && w->kind == kKind; }

void ssNewUIOpenClassicImagePreview(SSNewUIWindow* w)
{
    const ImageWindow* image = dynamic_cast<const ImageWindow*>(w);
    if (!image)
        return;
    const std::string url = image->url();
    if (!LLFloaterReg::canShowInstance("chat_image_preview", LLSD(url)))
        return;
    SSNewUIWindows::instance().close(w);
    SSNewUIClassicProfile classic; // (the routing table's bypass: the classic window opens, once)
    LLFloaterReg::showInstance("chat_image_preview", LLSD(url), true);
}

void ssNewUIRegisterImagePreview(SSNewUIWindows& windows)
{
    SSNewUIWindows::Kind k;
    k.kind    = kKind;
    k.title   = LLTrans::getString("NewUIImageTitle");
    k.place   = { 120.f, 80.f, ssimage::kWindowW, ssimage::kWindowH };
    k.minW    = ssimage::kMinW;
    k.minH    = ssimage::kMinH;
    k.multi   = true;  // one per link
    k.restore = false; // not reopened at login (as the classic window); its place and size are kept
    k.make    = [](const std::string& arg) -> std::unique_ptr<SSNewUIWindow>
    {
        if (arg.empty())
            return nullptr;
        return std::make_unique<ImageWindow>(arg);
    };
    windows.registerKind(k);
}
