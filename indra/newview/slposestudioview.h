/**
 * @file slposestudioview.h
 * @brief Pose Studio and Pose Creator on the native interface only (#1669): two native-only windows
 *        (ssnativewindows.h) over SLPoseStudio / SLPoseCreator, in every UIRenderer mode (the classic
 *        floaters are gone).
 *
 * ENTRY POINTS. The classic floater names stay the way in: LLFloaterReg's show / toggle /
 * ...OrBringToFront / hide / instanceVisible for "sl_pose_studio" and "sl_pose_creator" (the Me menu's
 * items, the "poser" toolbar command, the command surface, other code) open, close and report these
 * windows (LLFloaterReg::addNativeWindow, registered by registerWindows()).
 *
 * HOSTING. ssnativewindows.h: the RmlUi host keeps the documents in any mode, the frame (title bar,
 * close, grip, the floater's rect control) and the pointer / keyboard routing are its. The dials and
 * the figure take their own presses (SSNativeWindow::press). Pose Studio's IK and FK handles in the
 * world stay live while Pose Studio is open (studioOpen()).
 *
 * $LicenseInfo:firstyear=2026&license=viewerlgpl$
 * Slipstream Viewer Source Code
 * Copyright (C) 2026, Slipstream Viewer contributors
 *
 * This library is free software; you can redistribute it and/or
 * modify it under the terms of the GNU Lesser General Public
 * License as published by the Free Software Foundation;
 * version 2.1 of the License only.
 *
 * This library is distributed in the hope that it will be useful,
 * but WITHOUT ANY WARRANTY; without even the implied warranty of
 * MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the GNU
 * Lesser General Public License for more details.
 *
 * You should have received a copy of the GNU Lesser General Public
 * License along with this library; if not, write to the Free Software
 * Foundation, Inc., 51 Franklin Street, Fifth Floor, Boston, MA  02110-1301  USA
 * $/LicenseInfo$
 */

#ifndef SL_POSESTUDIOVIEW_H
#define SL_POSESTUDIOVIEW_H

#include "llsd.h"

#include <string>

class SLPoseStudioView
{
public:
    // The floater names (the classic ones, kept as the way in).
    static constexpr const char* STUDIO = "sl_pose_studio";
    static constexpr const char* CREATOR = "sl_pose_creator";

    // At viewer start (llviewerfloaterreg.cpp): the windows exist and the names above open them.
    static void registerWindows();

    // ---- entry points (also through LLFloaterReg by name) ----
    static void open(const std::string& name, const LLSD& key = LLSD());
    // Open behind another native window: raised; in front: closed; closed: opened.
    static void toggle(const std::string& name, const LLSD& key = LLSD());
    static void close(const std::string& name);
    static bool isOpen(const std::string& name);
    static bool studioOpen();       // Pose Studio (its IK / FK handles are live while it is)
    // #1566: pick this bone in Pose Studio's figure (an FK bone clicked in the world).
    static void selectBone(const std::string& joint_name);
};

#endif // SL_POSESTUDIOVIEW_H
