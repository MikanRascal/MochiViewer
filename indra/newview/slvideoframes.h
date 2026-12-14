/**
 * @file slvideoframes.h
 * @brief Video Studio (#1668): the recording path for GPUs without a hardware H.264 encoder. Frames read
 *        back from the GPU are JPEG-encoded by a pool of worker threads and written, in order, into a
 *        Motion-JPEG AVI (a playable video, no external tools); optionally each frame also goes to a folder
 *        as a numbered PNG (zlib level 1). Standard C++, libjpeg(-turbo) and libpng only (no viewer types),
 *        so a standalone program measures its rate.
 *
 * Frames arrive as 8-bit, 4 bytes per pixel (BGRA or RGBA, rows top-down, as a Vulkan image reads back);
 * alpha is dropped. The caller asks hasRoom() before handing a frame over and holds it (the ride waits)
 * while there is none, so the queue never passes its byte budget. The AVI is AVI 1.0 with an idx1 index:
 * it stops growing at kMaxAviBytes (the format's 32-bit sizes), and the pool reports that as full().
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

#ifndef SL_VIDEOFRAMES_H
#define SL_VIDEOFRAMES_H

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <deque>
#include <map>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

// One frame as a PNG (zlib `level`); w x h pixels, 4 bytes each (bgra: B,G,R,A; else R,G,B,A), rows
// top-down `stride` bytes apart. False + err on failure (never throws).
bool slWritePng(const std::string& path, const uint8_t* px, uint32_t w, uint32_t h, size_t stride, bool bgra, int level,
                std::string& err);
// The same frame as a baseline JPEG (4:2:0) into `out`. False + err on failure (never throws).
bool slEncodeJpeg(const uint8_t* px, uint32_t w, uint32_t h, size_t stride, bool bgra, int quality, std::vector<uint8_t>& out,
                  std::string& err);

// A Motion-JPEG AVI written frame by frame: open, add JPEGs in order, close (the index and the sizes).
class SLMjpegAvi
{
public:
    static constexpr uint64_t kMaxAviBytes = 3900ull << 20;   // under AVI 1.0's 32-bit sizes, with room for the index
    ~SLMjpegAvi();
    bool open(const std::string& path, uint32_t w, uint32_t h, uint32_t fps, std::string& err);
    // False: a write failed (err), or the file is at its size limit (full()).
    bool add(const uint8_t* jpeg, size_t bytes, std::string& err);
    bool close(std::string& err);   // false: the file couldn't be finished (it is removed)
    bool full() const { return mFull; }
    uint32_t frames() const { return (uint32_t)mIndex.size(); }
    uint64_t bytes() const { return mPos; }

private:
    struct Entry
    {
        uint32_t offset, size;
    };
    bool put(const void* p, size_t n);
    bool put32(uint32_t v);
    FILE* mFile = nullptr;
    std::string mPath;
    uint32_t mW = 0, mH = 0, mFps = 30, mMaxFrame = 0;
    uint64_t mPos = 0, mMoviStart = 0;   // mMoviStart: the offset of the movi list's 'movi' fourcc
    std::vector<Entry> mIndex;
    bool mFull = false;
};

class SLVideoFramePool
{
public:
    // The video at `aviPath` (w x h at fps); with `pngFolder` non-empty each frame also as a PNG there.
    // `workers` threads (0: half the hardware threads, 2..8); queued frames at most `maxQueuedBytes`.
    SLVideoFramePool(std::string aviPath, std::string pngFolder, uint32_t w, uint32_t h, uint32_t fps, unsigned workers,
                     uint64_t maxQueuedBytes);
    ~SLVideoFramePool();   // finishes (writes what is queued, closes the video)
    SLVideoFramePool(const SLVideoFramePool&) = delete;
    SLVideoFramePool& operator=(const SLVideoFramePool&) = delete;

    // The video file could be created (else takeError says why).
    bool opened() const { return mOpened; }
    // Room for a frame of this many bytes (always for the first while the queue is empty).
    bool hasRoom(size_t bytes);
    // Hands frame `index` (1, 2, 3, ... in capture order, no gaps) over.
    void push(std::vector<uint8_t>&& px, bool bgra, uint64_t index);
    // Nothing queued, being encoded, or waiting for its turn in the video.
    bool idle();
    // The video reached its size limit, or a write failed: no more frames are taken.
    bool full();
    // Waits for the queue to drain and the threads to end; closes the video. False: it couldn't be finished.
    bool finish();
    bool takeError(std::string& msg);
    uint32_t videoFrames() const { return mVideoFrames.load(); }
    uint64_t pngsWritten() const { return mPngs.load(); }
    unsigned workers() const { return (unsigned)mThreads.size(); }
    const std::string& aviPath() const { return mAviPath; }
    const std::string& pngFolder() const { return mPngFolder; }

private:
    struct Frame
    {
        std::vector<uint8_t> px;
        bool bgra = true;
        uint64_t index = 0;
    };
    void run();
    void fail(const std::string& err);   // (locked)

    std::string mAviPath, mPngFolder;
    uint32_t mW, mH;
    uint64_t mMaxBytes;
    SLMjpegAvi mAvi;
    bool mOpened = false, mClosed = false;
    std::vector<std::thread> mThreads;
    std::mutex mMutex;
    std::condition_variable mCv;
    std::deque<Frame> mQueue;
    uint64_t mQueuedBytes = 0;
    unsigned mBusy = 0;
    bool mDone = false, mFailed = false;
    std::string mError;
    // Encoded frames waiting for their turn in the video (finished out of order by the workers).
    std::map<uint64_t, std::vector<uint8_t>> mPending;
    uint64_t mNextToWrite = 1;
    std::mutex mWriteMutex;   // one writer of the file at a time (taken after mMutex is released)
    std::atomic<uint32_t> mVideoFrames{ 0 };
    std::atomic<uint64_t> mPngs{ 0 };
};

#endif // SL_VIDEOFRAMES_H
