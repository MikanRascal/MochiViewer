/**
 * @file slvideorecorder.cpp
 * @brief Video Studio (#1668): recording a ride to video. See slvideorecorder.h.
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

#include "llviewerprecompiledheaders.h"

#include "slvideorecorder.h"
#include "slvideoframes.h"

#include "llinstantreplay.h"
#include "llinstantreplayaudio.h"

#include "lldir.h"
#include "llfile.h"
#include "llnotificationsutil.h"
#include "llviewercontrol.h"
#include "vkgfx/llcleanreplayvk.h"
#include "vkgfx/llvulkancontext.h"
#include "vkgfx/vk_device.h"
#include "vk_world_shaders_spv.h"   // (generated at build time, build/newview/vkshaders)

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <ctime>
#include <deque>
#include <memory>
#include <mutex>
#include <new>
#include <thread>
#include <vector>

namespace
{
using slvtrack::RecState;

// The replay's clock (llinstantreplayaudio.cpp uses the same: steady_clock seconds).
double now()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

void notify(const std::string& msg)
{
    LLSD args;
    args["MESSAGE"] = msg;
    LLNotificationsUtil::add("SystemMessageTip", args);
}

// "Slipstream <date time>" in <Videos>/Slipstream (made on demand).
std::string outputBase()
{
    const std::string dir = LLInstantReplay::videoFolder();
    LLFile::mkdir(gDirUtilp->getDirName(dir));
    LLFile::mkdir(dir);
    const std::time_t tt = std::time(nullptr);
    char stamp[64];
    std::strftime(stamp, sizeof(stamp), "%Y-%m-%d %H-%M-%S", std::localtime(&tt));
    return dir + gDirUtilp->getDirDelimiter() + "Slipstream Video " + stamp;
}

// A bitrate for the picture height (H.264 High or Main, VBR where the driver has it).
uint32_t bitrateFor(uint32_t height)
{
    return height <= 720 ? 12000u : height <= 1080 ? 24000u : height <= 1440 ? 40000u : 60000u;
}

// ---- the PNG path: the world image read back through a ring of host-visible buffers ----
// Per captured frame (recorded into the frame's command buffer, at capture point 2 -- the same image the
// H.264 path encodes): the world image is copied (blitted to the chosen size when it differs and the format
// can) into a free slot's buffer. After the frame's submission one empty submission signals the ring's
// timeline value; once the GPU passes it the slot's bytes go to the PNG pool's workers (slvideopng.h) and
// the slot is free again. Nothing waits on the GPU; with no free slot (the writers are behind) the frame is
// simply not captured, and a fixed-step ride renders the same moment again.
class ReadbackRing
{
public:
    static constexpr uint32_t kSlots = SLVideoRecorder::kReadbackSlots;

    // Formats the ring reads: 8-bit, four channels (the swapchain's and the SDR recording image's).
    static bool readable(VkFormat f, bool& bgra)
    {
        switch (f)
        {
        case VK_FORMAT_B8G8R8A8_UNORM:
        case VK_FORMAT_B8G8R8A8_SRGB: bgra = true; return true;
        case VK_FORMAT_R8G8B8A8_UNORM:
        case VK_FORMAT_R8G8B8A8_SRGB:
        case VK_FORMAT_A8B8G8R8_UNORM_PACK32:
        case VK_FORMAT_A8B8G8R8_SRGB_PACK32: bgra = false; return true;
        default: return false;
        }
    }

    bool matches(uint32_t w, uint32_t h, VkFormat f) const { return mDev && w == mSrcW && h == mSrcH && f == mFormat; }
    bool ready() const { return mDev != nullptr; }
    uint32_t outW() const { return mOutW; }
    uint32_t outH() const { return mOutH; }

    bool init(VkDeviceContext& dev, uint32_t srcW, uint32_t srcH, VkFormat format, uint32_t wantH, std::string& err)
    {
        if (!readable(format, mBgra))
        {
            err = "the world image's format (" + std::to_string((int)format) + ") can't be read back";
            return false;
        }
        mDev = &dev;
        mSrcW = srcW;
        mSrcH = srcH;
        mFormat = format;
        // The chosen height (never above the source), the aspect kept; even sizes.
        mOutH = std::min(wantH, srcH) & ~1u;
        mOutW = (uint32_t)((uint64_t)srcW * mOutH / std::max(srcH, 1u)) & ~1u;
        if (mOutW < 16 || mOutH < 16) { mOutW = srcW; mOutH = srcH; }
        mScale = mOutW != srcW || mOutH != srcH;
        if (mScale)
        {
            VkFormatProperties props{};
            vkGetPhysicalDeviceFormatProperties(dev.physicalDevice(), format, &props);
            const VkFormatFeatureFlags need = VK_FORMAT_FEATURE_BLIT_SRC_BIT | VK_FORMAT_FEATURE_BLIT_DST_BIT
                                              | VK_FORMAT_FEATURE_SAMPLED_IMAGE_FILTER_LINEAR_BIT;
            if ((props.optimalTilingFeatures & need) != need)
            {
                LL_WARNS("VideoStudio") << "image sequence: this format can't be scaled on the GPU; frames are written at the "
                                        << "window's size " << srcW << "x" << srcH << LL_ENDL;
                mScale = false;
                mOutW = srcW;
                mOutH = srcH;
            }
        }
        if (mScale)
        {
            mScaled = dev.createImage2D(mOutW, mOutH, format, VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT,
                                        VK_IMAGE_ASPECT_COLOR_BIT);
            if (!mScaled.image)
            {
                err = "no video memory for the scaled frame";
                destroy(false);
                return false;
            }
        }
        const VkDeviceSize bytes = (VkDeviceSize)mOutW * mOutH * 4;
        for (Slot& s : mSlots)
        {
            s = Slot();
            s.buf = dev.createBuffer(bytes, VK_BUFFER_USAGE_TRANSFER_DST_BIT,
                                     VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
                                         | VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
            if (!s.buf.buffer || !s.buf.mapped)
            {
                err = "no memory for the read-back buffers";
                destroy(false);
                return false;
            }
        }
        VkSemaphoreTypeCreateInfo type{ VK_STRUCTURE_TYPE_SEMAPHORE_TYPE_CREATE_INFO };
        type.semaphoreType = VK_SEMAPHORE_TYPE_TIMELINE;
        VkSemaphoreCreateInfo sci{ VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO };
        sci.pNext = &type;
        if (vkCreateSemaphore(dev.device(), &sci, nullptr, &mTimeline) != VK_SUCCESS)
        {
            err = "couldn't create the read-back semaphore";
            destroy(false);
            return false;
        }
        mNext = 0;
        LL_INFOS("VideoStudio") << "image sequence: reading back " << srcW << "x" << srcH << (mScale ? " scaled to " : " at ")
                                << mOutW << "x" << mOutH << ", " << kSlots << " slots of " << (bytes >> 20) << " MB" << LL_ENDL;
        return true;
    }

    // Records the copy of `src` (COLOR_ATTACHMENT_OPTIMAL before and after) into a free slot. False: no slot.
    bool record(VkCommandBuffer cmd, VkImage src, uint64_t index)
    {
        if (!mDev || mRecorded >= 0) return false;
        int free = -1;
        for (uint32_t i = 0; i < kSlots && free < 0; ++i)
            if (mSlots[i].state == Free) free = (int)i;
        if (free < 0) return false;
        Slot& s = mSlots[free];
        constexpr VkPipelineStageFlags2 kColor = VK_PIPELINE_STAGE_2_COLOR_ATTACHMENT_OUTPUT_BIT;
        constexpr VkPipelineStageFlags2 kXfer = VK_PIPELINE_STAGE_2_ALL_TRANSFER_BIT;
        barrier(cmd, src, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kColor,
                VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT, kXfer, VK_ACCESS_2_TRANSFER_READ_BIT);
        VkImage from = src;
        if (mScale)
        {
            // (the previous frame's copy out of the scaled image is ordered before: same queue, transfer stage)
            barrier(cmd, mScaled.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, kXfer,
                    VK_ACCESS_2_TRANSFER_READ_BIT, kXfer, VK_ACCESS_2_TRANSFER_WRITE_BIT);
            VkImageBlit blit{};
            blit.srcSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            blit.srcOffsets[1] = { (int32_t)mSrcW, (int32_t)mSrcH, 1 };
            blit.dstSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
            blit.dstOffsets[1] = { (int32_t)mOutW, (int32_t)mOutH, 1 };
            vkCmdBlitImage(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, mScaled.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                           &blit, VK_FILTER_LINEAR);
            barrier(cmd, mScaled.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, kXfer,
                    VK_ACCESS_2_TRANSFER_WRITE_BIT, kXfer, VK_ACCESS_2_TRANSFER_READ_BIT);
            from = mScaled.image;
        }
        VkBufferImageCopy region{};
        region.imageSubresource = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1 };
        region.imageExtent = { mOutW, mOutH, 1 };
        vkCmdCopyImageToBuffer(cmd, from, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, s.buf.buffer, 1, &region);
        // the world image goes back for the rest of the frame (the interface draws over it)
        barrier(cmd, src, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, kXfer, 0, kColor,
                VK_ACCESS_2_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_2_COLOR_ATTACHMENT_WRITE_BIT);
        // the copy's writes, visible to the host once the timeline value is reached
        VkMemoryBarrier2 mb{ VK_STRUCTURE_TYPE_MEMORY_BARRIER_2 };
        mb.srcStageMask = kXfer;
        mb.srcAccessMask = VK_ACCESS_2_TRANSFER_WRITE_BIT;
        mb.dstStageMask = VK_PIPELINE_STAGE_2_HOST_BIT;
        mb.dstAccessMask = VK_ACCESS_2_HOST_READ_BIT;
        VkDependencyInfo dep{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        dep.memoryBarrierCount = 1;
        dep.pMemoryBarriers = &mb;
        vkCmdPipelineBarrier2(cmd, &dep);
        s.state = Recorded;
        s.index = index;
        mRecorded = free;
        return true;
    }

    // After the frame's graphics submission: the slot's timeline signal (ran), or the slot back (dropped).
    void submit(bool ran)
    {
        if (mRecorded < 0) return;
        Slot& s = mSlots[mRecorded];
        mRecorded = -1;
        if (!ran)
        {
            s.state = Free;
            return;
        }
        const uint64_t v = ++mNext;
        VkSemaphoreSubmitInfo sig{ VK_STRUCTURE_TYPE_SEMAPHORE_SUBMIT_INFO };
        sig.semaphore = mTimeline;
        sig.value = v;
        sig.stageMask = VK_PIPELINE_STAGE_2_ALL_COMMANDS_BIT;
        VkSubmitInfo2 si{ VK_STRUCTURE_TYPE_SUBMIT_INFO_2 };
        si.signalSemaphoreInfoCount = 1;
        si.pSignalSemaphoreInfos = &sig;
        if (vkQueueSubmit2(mDev->queue(), 1, &si, VK_NULL_HANDLE) != VK_SUCCESS)
        {
            s.state = Free;   // (the frame's data is lost; the device is likely going)
            mFailed = true;
            return;
        }
        s.state = InFlight;
        s.value = v;
    }

    // Hands finished slots to the pool (oldest first) while it has room. False: a frame couldn't be copied
    // out for lack of memory this time (retried next time).
    bool harvest(SLVideoFramePool& pool, uint32_t& allocFails)
    {
        if (!mDev) return true;
        uint64_t done = 0;
        if (vkGetSemaphoreCounterValue(mDev->device(), mTimeline, &done) != VK_SUCCESS) return true;
        for (;;)
        {
            int next = -1;
            for (uint32_t i = 0; i < kSlots; ++i)
                if (mSlots[i].state == InFlight && mSlots[i].value <= done && (next < 0 || mSlots[i].value < mSlots[next].value))
                    next = (int)i;
            if (next < 0) return true;
            Slot& s = mSlots[next];
            const size_t bytes = (size_t)mOutW * mOutH * 4;
            if (!pool.hasRoom(bytes)) return true;   // the writers are behind: the slot stays full
            std::vector<uint8_t> px;
            try
            {
                px.assign((const uint8_t*)s.buf.mapped, (const uint8_t*)s.buf.mapped + bytes);
            }
            catch (const std::bad_alloc&)
            {
                ++allocFails;
                return false;
            }
            allocFails = 0;
            pool.push(std::move(px), mBgra, s.index);
            s.state = Free;
        }
    }

    // Slots still on their way (recorded, or on the GPU).
    bool inFlight() const
    {
        for (const Slot& s : mSlots)
            if (s.state != Free) return true;
        return false;
    }
    bool failed() const { return mFailed; }

    void destroy(bool deviceLost)
    {
        if (!mDev) return;
        if (deviceLost)
        {
            // (a lost device: its objects are left to it, as instant replay's encoder)
            mDev = nullptr;
            return;
        }
        vkDeviceWaitIdle(mDev->device());
        for (Slot& s : mSlots)
            if (s.buf.buffer) mDev->destroyBuffer(s.buf);
        if (mScaled.image) mDev->destroyImage(mScaled);
        if (mTimeline) vkDestroySemaphore(mDev->device(), mTimeline, nullptr);
        mTimeline = VK_NULL_HANDLE;
        mScaled = GpuImage();
        for (Slot& s : mSlots) s = Slot();
        mRecorded = -1;
        mDev = nullptr;
    }

private:
    enum State
    {
        Free,
        Recorded,
        InFlight
    };
    struct Slot
    {
        GpuBuffer buf;
        State state = Free;
        uint64_t value = 0, index = 0;
    };
    static void barrier(VkCommandBuffer cmd, VkImage image, VkImageLayout from, VkImageLayout to, VkPipelineStageFlags2 srcStage,
                        VkAccessFlags2 srcAccess, VkPipelineStageFlags2 dstStage, VkAccessFlags2 dstAccess)
    {
        VkImageMemoryBarrier2 b{ VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER_2 };
        b.srcStageMask = srcStage;
        b.srcAccessMask = srcAccess;
        b.dstStageMask = dstStage;
        b.dstAccessMask = dstAccess;
        b.oldLayout = from;
        b.newLayout = to;
        b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
        b.image = image;
        b.subresourceRange = { VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1 };
        VkDependencyInfo di{ VK_STRUCTURE_TYPE_DEPENDENCY_INFO };
        di.imageMemoryBarrierCount = 1;
        di.pImageMemoryBarriers = &b;
        vkCmdPipelineBarrier2(cmd, &di);
    }

    VkDeviceContext* mDev = nullptr;
    uint32_t mSrcW = 0, mSrcH = 0, mOutW = 0, mOutH = 0;
    VkFormat mFormat = VK_FORMAT_UNDEFINED;
    bool mBgra = true, mScale = false, mFailed = false;
    GpuImage mScaled;
    Slot mSlots[kSlots];
    int mRecorded = -1;
    VkSemaphore mTimeline = VK_NULL_HANDLE;
    uint64_t mNext = 0;
};

struct Recorder
{
    slvtrack::RecClock clock;
    SLVideoRecorder::Options opts;
    SLVideoRecorder::Path path = SLVideoRecorder::Path::H264;
    std::string base;        // the output (without extension / the folder)
    std::string lastOutput;
    double stoppedAt = 0.0;
    double startedAt = 0.0;

    // H.264
    std::unique_ptr<LLReplayEncoder> enc;
    std::unique_ptr<LLInstantReplayAudio> audio;
    bool encFailed = false;
    bool saveStarted = false;

    // PNG
    std::unique_ptr<SLVideoFramePool> png;   // the no-encoder path's writers (made at the first frame)
    ReadbackRing ring;
    bool ringFailed = false;
    uint32_t allocFails = 0;
    uint64_t nextIndex = 0;

    std::string stopReason;  // why it stopped by itself (said once it is written)
};
Recorder sRec;

LLReplayEncoder::Config encoderConfig()
{
    LLReplayEncoder::Config c;
    c.maxHeight = sRec.opts.height;
    c.fps = sRec.opts.fps;
    c.bitrateKbps = bitrateFor(sRec.opts.height);
    c.seconds = SLVideoRecorder::kMaxSeconds;
    c.budgetBytes = SLVideoRecorder::kBudgetBytes;
    c.record = true;
    return c;
}

// The recording ends by itself (the ride is over, it is full, or something failed).
void stopWith(const std::string& reason)
{
    if (!sRec.clock.running()) return;
    if (!reason.empty() && sRec.stopReason.empty()) sRec.stopReason = reason;
    SLVideoRecorder::stop();
}

void releaseEncoder(bool deviceLost)
{
    sRec.audio.reset();
    if (sRec.enc)
    {
        if (deviceLost) sRec.enc->abandon();
        else sRec.enc->shutdown();   // waits for its queues (once, after the file is written)
        sRec.enc.reset();
    }
}

void finishAll()
{
    sRec.clock.finished();
    sRec.saveStarted = false;
    sRec.stopReason.clear();
}

// ---- the PNG path: finished read-backs to the writers; the writers' errors ----
void updatePng()
{
    if (!sRec.png) return;
    std::string err;
    if (sRec.png->takeError(err))
    {
        LL_WARNS("VideoStudio") << "image sequence: " << err << LL_ENDL;
        stopWith(err);
    }
    if (!sRec.ring.harvest(*sRec.png, sRec.allocFails) && sRec.allocFails > SLVideoRecorder::kAllocRetries)
    {
        LL_WARNS("VideoStudio") << "image sequence: no memory for a frame " << sRec.allocFails << " times in a row; stopping"
                                << LL_ENDL;
        stopWith("out of memory for the frames");
    }
    if (sRec.ring.failed()) stopWith("a frame couldn't be read back");
    if (sRec.png->full()) stopWith("the video reached its size limit or couldn't be written");
}

// Writing the file / folder, then idle.
void updateFinishing()
{
    if (sRec.path == SLVideoRecorder::Path::Png)
    {
        // The frames still on the GPU come back and go to the writers; then the writers finish.
        if (sRec.png) sRec.ring.harvest(*sRec.png, sRec.allocFails);
        if (sRec.ring.inFlight() && !sRec.ring.failed() && now() - sRec.stoppedAt < 5.0) return;
        // still writing (a frame lost on the way -- a failed submission -- would hold the ones after it: not forever)
        if (sRec.png && !sRec.png->idle() && now() - sRec.stoppedAt < 30.0) return;
        std::string err;
        uint32_t n = 0;
        uint64_t pngs = 0;
        bool ok = false;
        std::string avi = sRec.base + ".avi", folder;
        if (sRec.png)
        {
            ok = sRec.png->finish();
            n = sRec.png->videoFrames();
            pngs = sRec.png->pngsWritten();
            folder = sRec.png->pngFolder();
            sRec.png->takeError(err);
        }
        sRec.png.reset();
        sRec.ring.destroy(false);
        const double secs = sRec.stoppedAt - sRec.startedAt;   // (the recording's wall time, preroll included)
        if (ok && n)
        {
            sRec.lastOutput = avi;
            LL_INFOS("VideoStudio") << "video saved (Motion-JPEG, no hardware encoder): " << avi << ", " << n << " frames"
                                    << (pngs ? llformat(", %llu PNG frames in ", (unsigned long long)pngs) + folder : std::string())
                                    << llformat(" (%.1f frames/s recorded)", n / std::max(secs, 0.001)) << LL_ENDL;
            notify("Video Studio: video saved: " + avi + " (Motion-JPEG)"
                   + (pngs ? " and its frames in " + folder : std::string())
                   + (sRec.stopReason.empty() ? std::string() : " (stopped: " + sRec.stopReason + ")"));
        }
        else
        {
            if (!folder.empty() && !pngs) LLFile::rmdir(folder);
            notify("Video Studio: nothing was recorded" + (err.empty() ? std::string() : " (" + err + ")"));
        }
        finishAll();
        return;
    }
    // H.264: the MP4 on the encoder's worker thread, then the encoder goes.
    if (!sRec.enc || !sRec.enc->ready())
    {
        notify("Video Studio: nothing was recorded" + (sRec.stopReason.empty() ? std::string() : " (" + sRec.stopReason + ")"));
        releaseEncoder(false);
        finishAll();
        return;
    }
    if (!sRec.saveStarted)
    {
        const double t = now();
        // The frames still in the encoder when it stopped (a few slots) finish first.
        if (t - sRec.stoppedAt < 0.25)
        {
            sRec.enc->poll(t);
            return;
        }
        sRec.enc->poll(t);
        const double seconds = sRec.enc->bufferedSeconds() + 2.0;
        LLReplayAudioClip clip;
        if (sRec.audio) clip = sRec.audio->clip(t, (uint32_t)seconds + 1);
        if (!sRec.enc->saveAsync(sRec.base + ".mp4", 1000000u, t, std::move(clip)))
        {
            if (!sRec.enc->saving())
            {
                notify("Video Studio: nothing was recorded" + (sRec.stopReason.empty() ? std::string() : " (" + sRec.stopReason + ")"));
                releaseEncoder(false);
                finishAll();
            }
            return;
        }
        sRec.saveStarted = true;
        sRec.audio.reset();
        LL_INFOS("VideoStudio") << "saving " << sRec.base << ".mp4: " << sRec.enc->describe() << LL_ENDL;
        return;
    }
    bool ok = false;
    std::string msg;
    if (!sRec.enc->takeSaveResult(ok, msg)) return;   // still writing
    LL_INFOS("VideoStudio") << (ok ? "saved " : "save failed: ") << msg << LL_ENDL;
    if (ok) sRec.lastOutput = sRec.base + ".mp4";
    notify(ok ? "Video Studio: video saved: " + msg
                    + (sRec.stopReason.empty() ? std::string() : " (stopped: " + sRec.stopReason + ")")
              : "Video Studio: the video wasn't saved: " + msg);
    releaseEncoder(false);
    finishAll();
}
} // namespace

SLVideoRecorder::Path SLVideoRecorder::pathFor()
{
    static LLCachedControl<bool> s_force_png(gSavedSettings, "SLVideoStudioForcePNG", false);
    if (s_force_png) return Path::Png;
    LLVulkanContext& vk = LLVulkanContext::instance();
    // (HDR output records too: the world tone-mapped to SDR for the recording, llvulkancontext.cpp)
    if (!vk.isInitialized() || !LLInstantReplay::encoderAvailable()) return Path::Png;
    return Path::H264;
}

bool SLVideoRecorder::start(const Options& options, std::string& why)
{
    if (busy())
    {
        why = "a recording is still being saved";
        return false;
    }
    if (!LLVulkanContext::instance().isInitialized())
    {
        why = "the renderer isn't running";
        return false;
    }
    sRec.opts = options;
    sRec.opts.height = std::clamp<uint32_t>(options.height, 144u, 4320u);
    sRec.opts.fps = std::clamp<uint32_t>(options.fps, 10u, 120u);
    sRec.path = pathFor();
    const bool fixed = sRec.path == Path::Png ? true : options.fixedStep;
    sRec.base = outputBase();
    sRec.stopReason.clear();
    sRec.saveStarted = false;
    sRec.ringFailed = false;
    sRec.startedAt = now();
    sRec.allocFails = 0;
    sRec.nextIndex = 0;
    sRec.encFailed = false;
    if (sRec.path == Path::Png)
    {
        static LLCachedControl<bool> s_keep(gSavedSettings, "SLVideoStudioKeepFrames", false);
        if (s_keep)
        {
            LLFile::mkdir(sRec.base);
            if (!LLFile::isdir(sRec.base))
            {
                why = "couldn't make the folder " + sRec.base;
                return false;
            }
        }
        try
        {
            // (the writers start at the first frame, when its size is known: captureWorld)
        }
        catch (const std::exception& e)   // bad_alloc, or no thread
        {
            why = std::string("couldn't start the image writer: ") + e.what();
            return false;
        }
    }
    else if (!fixed && options.sound)
    {
        try
        {
            sRec.audio = std::make_unique<LLInstantReplayAudio>();
            sRec.audio->setKeepSeconds(kMaxSeconds + 5);
            sRec.audio->start();
        }
        catch (const std::bad_alloc&)
        {
            sRec.audio.reset();   // the video without its sound
            LL_WARNS("VideoStudio") << "no memory for the sound recorder; recording without sound" << LL_ENDL;
        }
    }
    sRec.clock.start(fixed, (double)sRec.opts.fps);
    LL_INFOS("VideoStudio") << "recording: " << (sRec.path == Path::Png ? "PNG sequence" : "H.264") << " " << sRec.opts.height << "p "
                            << sRec.opts.fps << " fps, " << (fixed ? "fixed step" : "real time")
                            << (sRec.audio ? ", with sound" : "") << " -> " << sRec.base << LL_ENDL;
    return true;
}

void SLVideoRecorder::stop()
{
    if (!sRec.clock.running()) return;
    sRec.clock.stop();
    sRec.stoppedAt = now();
    LL_INFOS("VideoStudio") << "recording stopped: " << sRec.clock.frames << " frames"
                            << (sRec.stopReason.empty() ? std::string() : " (" + sRec.stopReason + ")") << LL_ENDL;
}

bool SLVideoRecorder::recording()
{
    return sRec.clock.running();
}

bool SLVideoRecorder::busy()
{
    return sRec.clock.state != RecState::Idle;
}

slvtrack::RecState SLVideoRecorder::state()
{
    return sRec.clock.state;
}

double SLVideoRecorder::rideTime()
{
    return sRec.clock.rideTime(now());
}

double SLVideoRecorder::videoSeconds()
{
    return sRec.clock.videoSeconds(sRec.clock.state == RecState::Finishing ? sRec.stoppedAt : now());
}

std::string SLVideoRecorder::status()
{
    switch (sRec.clock.state)
    {
    case RecState::Idle: return std::string();
    case RecState::Preroll: return "Starting...";
    case RecState::Recording:
        return llformat("REC %.1f s%s", videoSeconds(), sRec.clock.fixedStep ? " (fixed step)" : "");
    case RecState::Finishing: return "Saving...";
    }
    return std::string();
}

bool SLVideoRecorder::rideDone(const slvtrack::Ride& ride)
{
    return slvtrack::rideRecorded(sRec.clock, ride, now());
}

const std::string& SLVideoRecorder::lastOutput()
{
    return sRec.lastOutput;
}

void SLVideoRecorder::captureWorld(VkCommandBuffer cmd, VkImage image, VkFormat format, uint32_t w, uint32_t h, VkDeviceContext& dev)
{
    if (!sRec.clock.running()) return;
    if (sRec.path == Path::Png)
    {
        // The same world image, read back through the ring (no GPU wait); the size it starts with is the
        // recording's (a resize ends it: the frames would not match).
        if (sRec.ringFailed) return;
        if (!sRec.ring.ready())
        {
            std::string err;
            if (!sRec.ring.init(dev, w, h, format, sRec.opts.height, err))
            {
                sRec.ringFailed = true;
                LL_WARNS("VideoStudio") << "frame recording: " << err << LL_ENDL;
                stopWith(err);
                return;
            }
            // The writers: a Motion-JPEG AVI, and (SLVideoStudioKeepFrames) the frames as PNGs beside it;
            // half the hardware threads (2..8), queued frames bounded by kPngQueueBytes.
            static LLCachedControl<bool> s_keep(gSavedSettings, "SLVideoStudioKeepFrames", false);
            try
            {
                sRec.png = std::make_unique<SLVideoFramePool>(sRec.base + ".avi", s_keep ? sRec.base : std::string(), sRec.ring.outW(),
                                                              sRec.ring.outH(), sRec.opts.fps, 0u, kPngQueueBytes);
            }
            catch (const std::exception& e)
            {
                err = std::string("couldn't start the frame writers: ") + e.what();
            }
            std::string poolErr;
            if (sRec.png && !sRec.png->opened() && sRec.png->takeError(poolErr)) err = poolErr;
            if (!sRec.png || !sRec.png->opened())
            {
                sRec.ringFailed = true;
                LL_WARNS("VideoStudio") << "frame recording: " << err << LL_ENDL;
                stopWith(err);
                return;
            }
        }
        else if (!sRec.ring.matches(w, h, format))
        {
            sRec.ringFailed = true;
            stopWith("the window's size changed");
            return;
        }
        if (sRec.ring.record(cmd, image, sRec.nextIndex + 1))
            sRec.clock.captured(now());
        return;
    }
    if (!sRec.enc)
    {
        if (sRec.encFailed) return;
        if (!dev.encodeQueue())
        {
            sRec.encFailed = true;
            stopWith("this GPU / driver can't encode H.264");
            return;
        }
        LLReplayEncoder::Device d;
        d.instance = dev.instance();
        d.physical = dev.physicalDevice();
        d.device = dev.device();
        d.gfxFamily = dev.queueFamily();
        d.gfxQueue = dev.queue();
        d.encodeFamily = dev.encodeFamily();
        d.encodeQueue = dev.encodeQueue();
        // (#1544: the encoder's submits through the viewer's own -- the queue lock, the device-lost check)
        d.submit2 = [](VkQueue q, uint32_t n, const VkSubmitInfo2* s, VkFence f) { return vkQueueSubmit2(q, n, s, f); };
        std::string err;
        try
        {
            sRec.enc = std::make_unique<LLReplayEncoder>();
            if (!sRec.enc->init(d, kWorldReplayNv12Spv, kWorldReplayNv12Spv_bytes, err))
            {
                sRec.enc.reset();
                sRec.encFailed = true;
            }
        }
        catch (const std::bad_alloc&)
        {
            sRec.enc.reset();
            sRec.encFailed = true;
            err = "out of memory";
        }
        if (!sRec.enc)
        {
            LL_WARNS("VideoStudio") << "encoder init failed: " << err << LL_ENDL;
            stopWith("the encoder couldn't start: " + err);
            return;
        }
    }
    if (!sRec.enc->ready()) return;
    const double t = now();
    if (sRec.enc->recordCapture(cmd, image, format, w, h, sRec.clock.encoderClock(t), encoderConfig()))
        sRec.clock.captured(t);
}

void SLVideoRecorder::afterSubmit(bool frameRan)
{
    if (sRec.path == Path::Png)
    {
        const bool captured = sRec.clock.pending;
        sRec.ring.submit(frameRan);
        sRec.clock.submitted(frameRan);
        if (captured && frameRan) ++sRec.nextIndex;
        if (sRec.png) sRec.ring.harvest(*sRec.png, sRec.allocFails);
        if (sRec.clock.running() && sRec.clock.videoSeconds(now()) >= kMaxSeconds)
            stopWith("the longest recording is " + std::to_string(kMaxSeconds) + " s");
        return;
    }
    if (!sRec.enc || !sRec.enc->ready())
    {
        sRec.clock.submitted(false);
        return;
    }
    if (frameRan) sRec.enc->submit();
    else sRec.enc->cancel();
    sRec.enc->poll(sRec.clock.encoderClock(now()));
    sRec.clock.submitted(frameRan);
    std::string err;
    if (sRec.enc->takeError(err)) LL_WARNS("VideoStudio") << "encoder: " << err << LL_ENDL;
    if (sRec.clock.running() && sRec.enc->full())
        stopWith(llformat("the recording reached its limit (%u s or %llu MB)", kMaxSeconds,
                          (unsigned long long)(kBudgetBytes >> 20)));
}

void SLVideoRecorder::shutdown(bool deviceLost)
{
    if (sRec.clock.running() || sRec.clock.state == RecState::Finishing)
        LL_WARNS("VideoStudio") << "renderer going away: the recording ends" << (deviceLost ? " (device lost)" : "") << LL_ENDL;
    // A recording in flight is written with what it has when the device survives (the encoder's
    // shutdown joins a save in progress); a lost device discards it (as instant replay, #1547).
    if (sRec.enc && !deviceLost && sRec.enc->ready() && !sRec.saveStarted && sRec.clock.state != RecState::Idle)
    {
        const double t = now();
        sRec.enc->poll(t);
        sRec.enc->saveAsync(sRec.base + ".mp4", 1000000u, t, sRec.audio ? sRec.audio->clip(t, kMaxSeconds + 5) : LLReplayAudioClip());
    }
    releaseEncoder(deviceLost);
    // The image sequence: what was read back is written (the frames still on a lost GPU are gone).
    if (sRec.png && !deviceLost) sRec.ring.harvest(*sRec.png, sRec.allocFails);
    sRec.ring.destroy(deviceLost);
    if (sRec.png) sRec.png->finish();
    sRec.png.reset();
    finishAll();
}

void SLVideoRecorder::update()
{
    if (sRec.clock.state == RecState::Idle) return;
    if (sRec.clock.running() && sRec.path == Path::Png) updatePng();
    if (sRec.clock.state == RecState::Finishing) updateFinishing();
}
