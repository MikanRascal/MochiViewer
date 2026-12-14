// #703 The interface renderer's mode for the session (UIRenderer): read at startup, changed at login with no
// restart. Pure rules, no viewer headers: the host (ssrmluihost.cpp) keeps a Session and acts on Change;
// scripts/check/test_newui_mode.cpp tests them.
//
//   0 = Classic, the LLView renderer;
//   1 = Classic on RmlUi (ssrmluiclassic.h);
//   2 = New, the new interface (ssnewui.h).
//
// A change is asked for at any time (ssRmlUiSetMode) and applied only between frames, at the top of the host's
// tick: a frame reads one mode from start to end (the host's documents and record, the native windows' layer
// mark, chat routing).
#pragma once

#include <cstdint>

namespace ssmode
{
inline constexpr uint32_t kClassic      = 0;
inline constexpr uint32_t kClassicOnRml = 1;
inline constexpr uint32_t kNew          = 2;

// UIRenderer above 2 is the new interface (as the setting always read).
inline constexpr uint32_t clamp(uint32_t mode) noexcept { return mode < kNew ? mode : kNew; }

// The session's mode: the one this frame uses (live) and the one asked for (wanted), applied between frames.
class Session
{
public:
    explicit Session(uint32_t initial) noexcept : mLive(clamp(initial)), mWanted(mLive) {}
    uint32_t live() const noexcept { return mLive; }
    uint32_t wanted() const noexcept { return mWanted; }
    bool     pending() const noexcept { return mWanted != mLive; }
    // Any time: the last request before the next frame wins; asking for the live mode cancels a change.
    void request(uint32_t mode) noexcept { mWanted = clamp(mode); }
    // Between frames only: the next frame uses the wanted mode. `from` is the mode before; true when it changed.
    bool apply(uint32_t& from) noexcept
    {
        from = mLive;
        if (!pending())
            return false;
        mLive = mWanted;
        return true;
    }

private:
    uint32_t mLive;
    uint32_t mWanted;
};

// What the host does for a change from -> to. Stopping happens between frames, and only while the host's RmlUi
// session is up (`running`: initialised and not poisoned; otherwise nothing runs, or no RmlUi call may be made).
// Starting is the next recorded frame's (the host's documents() starts what the mode shows whenever it records).
// rehookNative: the native windows' layer mark (ssnativewindows.cpp, mode 0 only) is placed or let go again.
struct Change
{
    bool stopClassic  = false;
    bool stopNew      = false;
    bool startClassic = false;
    bool startNew     = false;
    bool rehookNative = false;
    bool any() const noexcept { return stopClassic || stopNew || startClassic || startNew || rehookNative; }
};

// documents(): the presenter each mode shows.
inline constexpr bool showsClassic(uint32_t mode) noexcept { return clamp(mode) == kClassicOnRml; }
inline constexpr bool showsNew(uint32_t mode) noexcept { return clamp(mode) == kNew; }

inline Change change(uint32_t from, uint32_t to, bool running) noexcept
{
    from = clamp(from);
    to   = clamp(to);
    Change c;
    if (from == to)
        return c;
    c.stopClassic  = running && showsClassic(from);
    c.stopNew      = running && showsNew(from);
    c.startClassic = showsClassic(to);
    c.startNew     = showsNew(to);
    c.rehookNative = running && (from == kClassic || to == kClassic);
    return c;
}

// The host's reasons to run in any mode. Camera mode, Video Studio and the native windows are sticky for the
// session; the proof document follows its setting; the login card asks while it may show.
struct Reasons
{
    bool demo   = false;
    bool camera = false;
    bool studio = false;
    bool native = false;
    bool login  = false;
};

// The host is installed and keeps its RmlUi session. Without it (classic mode, no reason left) the host closes
// its session (Rml::Shutdown); a poisoned host never runs again.
inline constexpr bool hostWanted(uint32_t mode, const Reasons& r, bool poisoned) noexcept
{
    return !poisoned && (clamp(mode) != kClassic || r.demo || r.camera || r.studio || r.native || r.login);
}

// Classic mode records nothing per frame unless something of the host's shows: the proof document, an overlay
// mode (camera mode, Video Studio), a native window, the login card.
inline constexpr bool hostIdle(uint32_t mode, bool demo, bool overlay, bool nativeBusy, bool login) noexcept
{
    return clamp(mode) == kClassic && !demo && !overlay && !nativeBusy && !login;
}
} // namespace ssmode
