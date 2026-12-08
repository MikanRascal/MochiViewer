/**
 * @file slsoundpreview.h
 * @brief The sound preview's player without its controls (#1311, #703): fetching and decoding a sound asset
 *        (or holding PCM handed over), its local clip, play / pause / seek / loop, the playhead and the
 *        waveform's PCM. The classic player panel (SLPanelSoundPlayer) and the new interface's sound window
 *        (ssnewuipreviews.cpp) both drive one.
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

#ifndef SL_SOUNDPREVIEW_H
#define SL_SOUNDPREVIEW_H

#include "lluuid.h"
#include "stdtypes.h"

#include <functional>
#include <memory>
#include <vector>

class LLAudioEngine;

// Local preview only: it plays an engine local clip (LLAudioEngine::createLocalClip), never a channel, so it
// changes nothing in-world. Only you hear it, at Master x Sound Effects (the master volume is the engine's
// listener gain; the player applies the Sound Effects level), and one player plays at a time: starting one
// pauses any other (its owner hears of it through onChanged).
//
// The player keeps the playhead itself whenever the clip is not playing (OpenAL reports offset 0 after a
// stop) and seeks the clip there on each play. The engine clip is made on the first play from the PCM it
// holds, and remade if the engine is replaced (its clips go with it), so a stale id never reaches another
// engine.
//
// Its owner calls idle() while hasWork() (a sound loading, or playing), forgetStaleEngine() when the engine
// changes and blocklistChanged() when the blocklist does.
class SLSoundPreview
{
public:
    enum EState
    {
        NO_SOUND,    // nothing set (or nothing playable in what was set)
        NO_AUDIO,    // no audio engine (no device, or audio disabled)
        BLOCKED,     // the sound is on the blocklist (#654)
        LOADING,     // fetching / decoding
        UNAVAILABLE, // marked bad after failed fetches / decodes (tried again later)
        READY
    };

    SLSoundPreview();
    ~SLSoundPreview();
    SLSoundPreview(const SLSoundPreview&)            = delete;
    SLSoundPreview& operator=(const SLSoundPreview&) = delete;

    // A sound asset: requested from the engine (fetched and decoded as in-world, LLAudioEngine::requestSound),
    // then its cached decoded file is played -- exactly what in-world playback hears. The same id again only
    // forgets a stale engine; null clears the player.
    void setSound(const LLUUID& asset_id);
    // PCM already in memory: interleaved 16-bit, `channels` (1 or 2) per frame, at `rate`. Shared, not copied.
    void setPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate);
    void reset(); // back to NO_SOUND (stops and frees everything)

    EState state() const;
    bool   hasWork() const; // something for idle() to follow (loading, playing)
    void   idle();          // loading: request, then read the decoded file once there; playing: follow the clip
    void   forgetStaleEngine();
    void   blocklistChanged();

    void play();
    void pause();
    bool playing() const { return mPlaying; }
    void seek(U32 frame);
    void setLoop(bool loop);
    bool loop() const { return mLoop; }

    U32 cursor() const { return mCursor; }
    U32 frames() const { return mFrames; }
    U32 rate() const { return mRate; }
    U32 channels() const { return mChannels; }
    const std::shared_ptr<const std::vector<S16>>& pcm() const { return mPCM; }
    const LLUUID& assetID() const { return mAssetID; }
    // Counts every change of the PCM held (a new clip, or none): a waveform drawn for another count is stale.
    U32 pcmGeneration() const { return mPCMGeneration; }

    // Another player started and paused this one (its owner refreshes its controls).
    std::function<void()> onChanged;

private:
    bool isBlocked() const;
    void pollAsset();
    bool adoptPCM(std::shared_ptr<const std::vector<S16>> pcm, U32 channels, U32 rate);
    void releasePCM();
    void followClip();
    LLAudioEngine* clipEngine() const;
    void releaseRequest();
    void destroyClip();
    static F32 gain();

    LLUUID         mAssetID;
    LLAudioEngine* mRequestEngine = nullptr;
    std::shared_ptr<const std::vector<S16>> mPCM;
    U32            mChannels      = 1;
    U32            mRate          = 0;
    U32            mFrames        = 0;
    U64            mPCMBytes      = 0;
    F64            mNextLoadRetry = 0;

    LLAudioEngine* mClipEngine = nullptr;
    U32            mClip       = 0;
    bool           mPlaying    = false;
    U32            mCursor     = 0;
    bool           mClipFailed = false;
    bool           mLoop       = false;
    U32            mPCMGeneration = 0;
};

#endif // SL_SOUNDPREVIEW_H
