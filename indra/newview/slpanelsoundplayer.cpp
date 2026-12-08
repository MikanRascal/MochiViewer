/**
 * @file slpanelsoundplayer.cpp
 * @brief The sound preview player (see slpanelsoundplayer.h)
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * (LGPL v2.1, see slpanelsoundplayer.h)
 * $/LicenseInfo$
 */

#include "llviewerprecompiledheaders.h"

#include "slpanelsoundplayer.h"

#include "llaudioengine.h"
#include "llvieweraudio.h"
#include "llbutton.h"
#include "llcallbacklist.h"
#include "llcheckboxctrl.h"
#include "lltextbox.h"
#include "slassetblocklist.h"
#include "slsoundscrub.h"
#include "slsoundscrubbar.h"

#include <new>

static LLPanelInjector<SLPanelSoundPlayer> t_sound_player("sound_player");

SLPanelSoundPlayer::SLPanelSoundPlayer()
:   LLPanel()
{
    // another preview started and paused this one
    mPlayer.onChanged = [this]() { refreshState(); };
}

SLPanelSoundPlayer::~SLPanelSoundPlayer()
{
    mEngineConn.disconnect();
    mPlayer.onChanged = nullptr;
    if (mIdling)
    {
        gIdleCallbacks.deleteFunction(&SLPanelSoundPlayer::onIdle, this);
    }
}

bool SLPanelSoundPlayer::postBuild()
{
    mBar = getChild<SLSoundScrubBar>("scrub_bar");
    mPlayBtn = getChild<LLButton>("play_btn");
    mTimeText = getChild<LLTextBox>("time_text");
    mLoopCheck = getChild<LLCheckBoxCtrl>("loop_check");

    mPlayBtn->setCommitCallback([this](LLUICtrl*, const LLSD&) { onPlayPause(); });
    mBar->setCommitCallback([this](LLUICtrl*, const LLSD& value) { onScrub((F32)value.asReal()); });
    mLoopCheck->setCommitCallback([this](LLUICtrl*, const LLSD&) { onLoop(); });
    mPlayer.setLoop(mLoopCheck->get());

    mBlocklistConn = SLAssetBlocklist::getInstance()->setChangeCallback([this]()
    {
        mPlayer.blocklistChanged();
        refreshState();         // (unblocked while loading: the idle poll requests it again)
    });
    try
    {
        mEngineConn = audio_on_engine_changed([this]()
        {
            mPlayer.forgetStaleEngine();
            // Dispatch owns allocation-failure retry; do not hide a failed refresh
            // before it has reattached loading idle work.
            refreshState(); // rearm loading, or enable retained PCM without autoplay
        });
    }
    catch (const std::bad_alloc&)
    {
        LL_WARNS("SoundPreview") << "Audio availability observer allocation refused" << LL_ENDL;
    }

    mPlayLabel = getString("play_file");
    mPauseLabel = getString("pause");
    refreshState();
    return LLPanel::postBuild();
}

void SLPanelSoundPlayer::setSound(const LLUUID& asset_id)
{
    if (asset_id.notNull() && asset_id == mPlayer.assetID())
    {
        mPlayer.forgetStaleEngine();
        refreshState();
        return;
    }
    mPlayLabel = getString("play_sound");
    mPlayBtn->setToolTip(getString("play_sound_tip"));
    mPlayer.setSound(asset_id);
    refreshState();
}

void SLPanelSoundPlayer::setPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate)
{
    mPlayLabel = getString("play_file");
    mPlayBtn->setToolTip(getString("play_file_tip"));
    mPlayer.setPCM(std::move(pcm), channels, rate);
    refreshState();
}

// static
void SLPanelSoundPlayer::onIdle(void* self)
{
    static_cast<SLPanelSoundPlayer*>(self)->idle();
}

void SLPanelSoundPlayer::idle()
{
    mPlayer.idle();
    refreshState();
}

void SLPanelSoundPlayer::refreshState()
{
    updateControls();
    const bool work = mPlayer.hasWork();
    if (work != mIdling)
    {
        if (work)
        {
            gIdleCallbacks.addFunction(&SLPanelSoundPlayer::onIdle, this);
        }
        else
        {
            gIdleCallbacks.deleteFunction(&SLPanelSoundPlayer::onIdle, this);
        }
        mIdling = work;
    }
}

void SLPanelSoundPlayer::onVisibilityChange(bool new_visibility)
{
    if (!new_visibility && mPlayer.playing())
    {
        mPlayer.pause();    // closed, minimised or a hidden tab: it does not play on unseen
        refreshState();
    }
    else if (new_visibility && mPlayBtn)
    {
        mPlayer.forgetStaleEngine();
        refreshState();
    }
    LLPanel::onVisibilityChange(new_visibility);
}

void SLPanelSoundPlayer::onPlayPause()
{
    if (mPlayer.playing())
    {
        mPlayer.pause();
    }
    else
    {
        mPlayer.play();
    }
    refreshState();
}

void SLPanelSoundPlayer::onScrub(F32 fraction)
{
    mPlayer.seek(SLSoundScrub::frameAt(fraction, mPlayer.frames()));
    refreshState();
}

void SLPanelSoundPlayer::onLoop()
{
    mPlayer.setLoop(mLoopCheck->get());
}

void SLPanelSoundPlayer::updateControls()
{
    // the waveform: the PCM the player holds now
    if (mPlayer.pcmGeneration() != mShownPCM)
    {
        mShownPCM = mPlayer.pcmGeneration();
        mBar->setPCM(mPlayer.pcm(), mPlayer.channels());
    }

    const SLSoundPreview::EState state = mPlayer.state();
    const bool ready = state == SLSoundPreview::READY;
    mPlayBtn->setEnabled(ready);
    mBar->setEnabled(ready);
    mLoopCheck->setEnabled(ready);

    const std::string& label = mPlayer.playing() ? mPauseLabel : mPlayLabel;
    if (label != mShownLabel)
    {
        mPlayBtn->setLabel(label);
        mShownLabel = label;
        onRetainedDirty();      // (LLButton::setLabel does not report)
    }

    std::string text;
    switch (state)
    {
    case SLSoundPreview::NO_AUDIO:      text = getString("no_audio"); break;
    case SLSoundPreview::BLOCKED:       text = getString("blocked"); break;
    case SLSoundPreview::LOADING:       text = getString("loading"); break;
    case SLSoundPreview::UNAVAILABLE:   text = getString("unavailable"); break;
    case SLSoundPreview::READY:
    {
        // While the playhead is dragged: where letting go will seek to.
        const U32 frame = mBar->isDragging() ? SLSoundScrub::frameAt(mBar->getPlayhead(), mPlayer.frames()) : mPlayer.cursor();
        LLStringUtil::format_map_t args;
        args["[POSITION]"] = SLSoundScrub::formatTime(frame, mPlayer.rate());
        args["[LENGTH]"] = SLSoundScrub::formatTime(mPlayer.frames(), mPlayer.rate());
        text = getString("time", args);
        break;
    }
    case SLSoundPreview::NO_SOUND:
        break;
    }
    if (text != mShownTime)
    {
        mTimeText->setText(text);
        mShownTime = text;
    }

    mBar->setPlayhead(SLSoundScrub::fractionAt(mPlayer.cursor(), mPlayer.frames()));
}
