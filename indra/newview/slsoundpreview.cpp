/**
 * @file slsoundpreview.cpp
 * @brief The sound preview's player without its controls (see slsoundpreview.h)
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * (LGPL v2.1, see slsoundpreview.h)
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slsoundpreview.h"

#include "llaudioengine.h"
#include "llsoundpreviewlimits.h"
#include "lltimer.h"

#include <algorithm>
#include <new>

namespace
{
    // The player playing, if any: one local preview at a time.
    SLSoundPreview* sPlaying = nullptr;
    U64 sPCMBytes = 0, sPCMBytesPeak = 0;
    U32 sPCMCount = 0, sPCMCountPeak = 0;
}

SLSoundPreview::SLSoundPreview()
{
}

SLSoundPreview::~SLSoundPreview()
{
    if (sPlaying == this)
    {
        sPlaying = nullptr;
    }
    destroyClip();
    releaseRequest();
    releasePCM();
}

void SLSoundPreview::setSound(const LLUUID& asset_id)
{
    if (asset_id.notNull() && asset_id == mAssetID)
    {
        forgetStaleEngine();
        return;
    }
    reset();
    mAssetID = asset_id;
    if (mAssetID.notNull())
    {
        pollAsset();    // (already decoded: ready at once; else requested now)
    }
}

void SLSoundPreview::setPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate)
{
    reset();
    adoptPCM(std::move(pcm), channels, rate);
}

void SLSoundPreview::reset()
{
    destroyClip();
    releaseRequest();
    mAssetID.setNull();
    releasePCM();
    mChannels = 1;
    mRate = 0;
    mFrames = 0;
    mCursor = 0;
    mClipFailed = false;
    mNextLoadRetry = 0;
}

void SLSoundPreview::releasePCM()
{
    if (mPCM)
    {
        sPCMBytes -= mPCMBytes;
        --sPCMCount;
        ++mPCMGeneration;
    }
    mPCMBytes = 0;
    mPCM.reset();
}

bool SLSoundPreview::adoptPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate)
{
    std::uint64_t bytes = 0;
    if (!pcm || !LLSoundPreviewLimits::retainedBytes(pcm->size(), pcm->capacity(), channels, rate, bytes))
        return false;
    const size_t frames = pcm->size() / channels;
    if ((!mPCM && sPCMCount >= LLSoundPreviewLimits::REQUESTS) ||
        !LLSoundPreviewLimits::fits(sPCMBytes, mPCMBytes, bytes)) return false;
    sPCMBytes = sPCMBytes - mPCMBytes + bytes;
    if (!mPCM) ++sPCMCount;
    mPCMBytes = bytes;
    mPCM = std::move(pcm);
    ++mPCMGeneration;
    mChannels = channels;
    mRate = rate;
    mFrames = (U32)frames;
    mCursor = 0;
    if (sPCMCount > sPCMCountPeak || sPCMBytes > sPCMBytesPeak)
    {
        const bool new_megabyte = (sPCMBytes >> 20) > (sPCMBytesPeak >> 20);
        sPCMCountPeak = (std::max)(sPCMCountPeak, sPCMCount);
        sPCMBytesPeak = (std::max)(sPCMBytesPeak, sPCMBytes);
        if (new_megabyte || (sPCMCountPeak & (sPCMCountPeak - 1)) == 0)
        {
            try
            {
                LL_DEBUGS("SoundPreview") << "pcm_panels_peak=" << sPCMCountPeak << " pcm_bytes_peak=" << sPCMBytesPeak << LL_ENDL;
            }
            catch (const std::bad_alloc&) {} // diagnostics cannot invalidate admitted PCM
        }
    }
    return true;
}

void SLSoundPreview::idle()
{
    forgetStaleEngine();
    if (!mPCM && mAssetID.notNull())
    {
        pollAsset();
    }
    if (mPlaying)
    {
        followClip();
    }
}

bool SLSoundPreview::hasWork() const
{
    if (mPlaying)
    {
        return true;
    }
    // A bad mark expires and the engine tries the sound again: keep looking.
    const EState s = state();
    return s == LOADING || s == UNAVAILABLE;
}

void SLSoundPreview::forgetStaleEngine()
{
    // An engine that was replaced or shut down took our clip and request with it: forget both
    // (never hand its ids to another engine). The clip is remade on the next play.
    if (mClipEngine && mClipEngine != gAudiop)
    {
        mClipEngine = nullptr;
        mClip = 0;
        mPlaying = false;
    }
    if (mRequestEngine && mRequestEngine != gAudiop)
    {
        mRequestEngine = nullptr;
    }
}

void SLSoundPreview::blocklistChanged()
{
    if (isBlocked())
    {
        pause();
        releaseRequest();   // (a blocked sound is neither fetched nor decoded)
    }
}

void SLSoundPreview::pollAsset()
{
    const F64 now = LLTimer::getTotalSeconds();
    if (now < mNextLoadRetry) return;
    LLAudioEngine* engine = gAudiop;
    if (!engine || isBlocked())
    {
        releaseRequest();   // (a blocked sound is neither fetched nor decoded)
        return;
    }
    if (!mRequestEngine)
    {
        if (!engine->requestSound(mAssetID))
        {
            mNextLoadRetry = now + 1.0;
            return;
        }
        mRequestEngine = engine;
    }
    if (sPCMCount >= LLSoundPreviewLimits::REQUESTS || sPCMBytes >= LLSoundPreviewLimits::PCM_BYTES)
    {
        mNextLoadRetry = now + 1.0;
        return;
    }
    std::vector<S16> samples;
    U32 channels = 0, rate = 0;
    if (engine->readDecodedSound(mAssetID, samples, channels, rate, LLSoundPreviewLimits::PCM_BYTES - sPCMBytes))
    {
        releaseRequest();   // the PCM is ours now: the engine need not keep the sound
        try
        {
            if (!adoptPCM(std::make_shared<const std::vector<S16>>(std::move(samples)), channels, rate))
                mNextLoadRetry = now + 1.0;
        }
        catch (const std::bad_alloc&)
        {
            mNextLoadRetry = now + 5.0;
            LL_WARNS("SoundPreview") << "Preview PCM allocation refused" << LL_ENDL;
        }
    }
    else
    {
        mNextLoadRetry = now + 1.0;
    }
}

SLSoundPreview::EState SLSoundPreview::state() const
{
    if (!mPCM && mAssetID.isNull())
    {
        return NO_SOUND;
    }
    if (!gAudiop)
    {
        return NO_AUDIO;
    }
    if (isBlocked())
    {
        return BLOCKED;
    }
    if (mPCM)
    {
        return READY;
    }
    return gAudiop->isCorruptSound(mAssetID) ? UNAVAILABLE : LOADING;
}

bool SLSoundPreview::isBlocked() const
{
    return LLAudioEngine::isSoundBlocked(mAssetID);
}

void SLSoundPreview::play()
{
    forgetStaleEngine();
    LLAudioEngine* engine = gAudiop;
    if (!engine || state() != READY)
    {
        return;
    }
    if (!mClip)
    {
        mClip = engine->createLocalClip(mPCM->data(), mFrames, mChannels, mRate);
        if (!mClip)
        {
            // (Out of OpenAL memory, most likely: each press tries again.)
            if (!mClipFailed)
            {
                LL_WARNS("SoundPreview") << "The audio engine refused a clip of " << mFrames << " frames, "
                                         << mChannels << " channel(s) at " << mRate << " Hz" << LL_ENDL;
                mClipFailed = true;
            }
            return;
        }
        mClipEngine = engine;
    }

    SLSoundPreview* other = sPlaying;
    if (other && other != this)
    {
        other->pause();
        if (other->onChanged)
        {
            other->onChanged();
        }
    }
    sPlaying = this;

    engine->seekLocalClip(mClip, mCursor);
    engine->setLocalClip(mClip, true, mLoop, gain());
    mPlaying = true;
}

void SLSoundPreview::pause()
{
    if (!mPlaying)
    {
        return;
    }
    mPlaying = false;
    if (LLAudioEngine* engine = clipEngine())
    {
        const S32 pos = engine->localClipPosition(mClip);
        if (pos >= 0)
        {
            mCursor = (U32)pos;
        }
        engine->setLocalClip(mClip, false, mLoop, gain());
    }
}

void SLSoundPreview::followClip()
{
    LLAudioEngine* engine = clipEngine();
    if (!engine)
    {
        pause();
        return;
    }
    // Asked first: a clip that played to its end rewinds, and the position then says so.
    const bool clip_playing = engine->localClipPlaying(mClip);
    const S32 pos = engine->localClipPosition(mClip);
    if (pos >= 0)
    {
        mCursor = (U32)pos;
    }
    if (!clip_playing)
    {
        mPlaying = false;
        return;
    }
    engine->setLocalClip(mClip, true, mLoop, gain());   // (follows the volume settings)
}

void SLSoundPreview::seek(U32 frame)
{
    mCursor = (std::min)(frame, mFrames > 0 ? mFrames - 1 : 0u);
    LLAudioEngine* engine = clipEngine();
    if (mPlaying && engine)
    {
        engine->seekLocalClip(mClip, mCursor);
    }
}

void SLSoundPreview::setLoop(bool loop)
{
    mLoop = loop;
    LLAudioEngine* engine = clipEngine();
    if (mPlaying && engine)
    {
        engine->setLocalClip(mClip, true, mLoop, gain());
    }
}

LLAudioEngine* SLSoundPreview::clipEngine() const
{
    return (mClip && mClipEngine == gAudiop) ? gAudiop : nullptr;
}

void SLSoundPreview::releaseRequest()
{
    if (mRequestEngine && mRequestEngine == gAudiop)
    {
        gAudiop->releaseSound(mAssetID);
    }
    mRequestEngine = nullptr;
}

void SLSoundPreview::destroyClip()
{
    if (LLAudioEngine* engine = clipEngine())
    {
        engine->destroyLocalLoop(mClip);    // (frees a clip too)
    }
    mClipEngine = nullptr;
    mClip = 0;
    mPlaying = false;
}

// static
F32 SLSoundPreview::gain()
{
    // The Sound Effects level (0 while Sound Effects is muted), as Play Locally has always used;
    // the master volume and mute are the engine's listener gain.
    return gAudiop ? gAudiop->getSecondaryGain(LLAudioEngine::AUDIO_TYPE_SFX) : 0.f;
}
