// #703 The login card's account pictures: login_picture.png (the profile picture's centre square, at most 128 px) and
// login_picture.json (the agent id, the picture id, when it was checked, the picture's aspect) in the account's own
// folder. Written in world once a login, the picture only when it changed (sslogin::pictureStep); refreshed before
// login from Second Life's public resident page when missing or stale (sslogin::webRefresh), in a coroutine, never
// blocking, every failure keeping the cache or the initials. The rules are ssnewuilogin.h's.
#pragma once

#include "ssnewuilogin.h"

#include <functional>
#include <string>

namespace SSNewUILoginPicture
{
// In world (STATE_STARTED): ask for the agent's own profile once; its picture id decides what is written.
void inWorld();

// login_picture.json as it is on disk (nothing known when it is missing or damaged).
sslogin::PictureInfo readInfo(const std::string& infoPath);

// Before login, for a saved account the rules allow (Second Life grids, an agent id saved, the picture missing or
// stale): fetch it from the resident page in the background, at most once a session per account. `changed` runs on
// the main loop when a file changed (the card reads its accounts again).
void refreshFromWeb(const sslogin::PictureInfo& info, const std::string& pngPath, const std::string& infoPath,
                    const std::function<void()>& changed);
} // namespace SSNewUILoginPicture
