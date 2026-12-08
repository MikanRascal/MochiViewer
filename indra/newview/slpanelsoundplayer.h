/**
 * @file slpanelsoundplayer.h
 * @brief The sound preview player (#1311): Play / Pause, a scrub bar over the waveform, the
 *        position and length, and a loop toggle. Registered as panel class @c sound_player
 *        (panel_sound_player.xml); the inventory sound preview and the sound upload preview
 *        use it.
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 * $/LicenseInfo$
 */

#ifndef SL_PANELSOUNDPLAYER_H
#define SL_PANELSOUNDPLAYER_H

#include "llpanel.h"
#include "slsoundpreview.h"

#include <boost/signals2/connection.hpp>
#include <memory>
#include <vector>

class LLButton;
class LLCheckBoxCtrl;
class LLTextBox;
class SLSoundScrubBar;

// The player itself is SLSoundPreview (slsoundpreview.h: the asset, its PCM, the local clip, play / pause /
// seek / loop, one preview playing at a time); this panel is its classic controls.
//
// Retained UI: a recorded floater is replayed without calling draw(), so nothing here runs
// from draw(). An idle callback, registered only while there is something to follow (a sound
// loading, or playing), picks up the decoded file and follows the playhead and the end; the
// blocklist's change signal handles a sound blocked or unblocked meanwhile. Every change to
// what the controls show reports onRetainedDirty() (the text box, enabled state and scrub bar
// report their own; the Play / Pause label is reported here).
class SLPanelSoundPlayer final : public LLPanel
{
public:
    SLPanelSoundPlayer();
    ~SLPanelSoundPlayer() override;

    bool postBuild() override;
    void onVisibilityChange(bool new_visibility) override;

    // A sound asset (the inventory preview): requested from the engine (fetched and decoded as
    // in-world, LLAudioEngine::requestSound), then its cached decoded file is played -- exactly
    // what in-world playback hears, LL's short edge fades included. The same id again is a
    // no-op; null clears the player.
    void setSound(const LLUUID& asset_id);
    // PCM already in memory (the upload preview's decoded file): interleaved 16-bit,
    // `channels` (1 or 2) per frame, at `rate`. Shared, not copied.
    void setPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate);

private:
    static void onIdle(void* self);
    void idle();
    // After any change: the controls, and the idle callback registered only while it has work.
    void refreshState();
    void updateControls();

    void onPlayPause();
    void onScrub(F32 fraction);
    void onLoop();

    SLSoundPreview   mPlayer;
    SLSoundScrubBar* mBar = nullptr;
    LLButton*        mPlayBtn = nullptr;
    LLTextBox*       mTimeText = nullptr;
    LLCheckBoxCtrl*  mLoopCheck = nullptr;
    U32              mShownPCM = U32(-1); // the PCM the bar draws (SLSoundPreview::pcmGeneration)

    bool             mIdling = false;       // onIdle is registered
    boost::signals2::scoped_connection mBlocklistConn;
    boost::signals2::scoped_connection mEngineConn;

    // The Play button's labels (Play Locally for an asset, Play for a file), and what the
    // controls show: set only on change (a new label or text re-lays out the widget).
    std::string      mPlayLabel;
    std::string      mPauseLabel;
    std::string      mShownLabel;
    std::string      mShownTime;
};

#endif // SL_PANELSOUNDPLAYER_H
