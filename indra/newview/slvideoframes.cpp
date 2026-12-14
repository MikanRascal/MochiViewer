/**
 * @file slvideoframes.cpp
 * @brief Video Studio (#1668): the no-encoder recording path -- JPEG workers, a Motion-JPEG AVI, optional
 *        PNG frames. See slvideoframes.h.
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

#include "slvideoframes.h"

#include <png.h>
extern "C" {
#if __has_include("jpeglib/jpeglib.h")
#include "jpeglib/jpeglib.h"
#else
#include <jpeglib.h>
#endif
}

#include <algorithm>
#include <csetjmp>
#include <cstring>
#include <new>

#ifdef _WIN32
#include <windows.h>
#endif

namespace
{
FILE* openWrite(const std::string& path)
{
#ifdef _WIN32
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    return _wfopen(w.c_str(), L"wb");
#else
    return std::fopen(path.c_str(), "wb");
#endif
}

void removeFile(const std::string& path)
{
#ifdef _WIN32
    const int n = MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, nullptr, 0);
    std::wstring w(n > 0 ? n : 1, L'\0');
    if (n > 0) MultiByteToWideChar(CP_UTF8, 0, path.c_str(), -1, &w[0], n);
    _wremove(w.c_str());
#else
    std::remove(path.c_str());
#endif
}

// ---- PNG ----
struct PngError
{
    std::string* msg;
};
void onPngError(png_structp png, png_const_charp text)
{
    if (PngError* e = static_cast<PngError*>(png_get_error_ptr(png)))
        if (e->msg) *e->msg = text ? text : "libpng error";
    png_longjmp(png, 1);
}
void onPngWarning(png_structp, png_const_charp) {}

// The libpng part on its own (no C++ objects with destructors live across its setjmp).
bool writePngRows(FILE* f, png_bytep* rows, uint32_t w, uint32_t h, bool bgra, int level, std::string* err)
{
    PngError perr{ err };
    png_structp png = png_create_write_struct(PNG_LIBPNG_VER_STRING, &perr, onPngError, onPngWarning);
    if (!png) return false;
    png_infop info = png_create_info_struct(png);
    if (!info)
    {
        png_destroy_write_struct(&png, nullptr);
        return false;
    }
    if (setjmp(png_jmpbuf(png)))
    {
        png_destroy_write_struct(&png, &info);
        return false;
    }
    png_init_io(png, f);
    png_set_compression_level(png, level);
    png_set_filter(png, PNG_FILTER_TYPE_BASE, PNG_FILTER_SUB);   // cheap and good on rendered images
    png_set_IHDR(png, info, w, h, 8, PNG_COLOR_TYPE_RGB, PNG_INTERLACE_NONE, PNG_COMPRESSION_TYPE_DEFAULT, PNG_FILTER_TYPE_DEFAULT);
    png_write_info(png, info);
    png_set_filler(png, 0, PNG_FILLER_AFTER);   // the input has a fourth byte per pixel: dropped
    if (bgra) png_set_bgr(png);
    png_write_image(png, rows);
    png_write_end(png, nullptr);
    png_destroy_write_struct(&png, &info);
    return true;
}

// ---- JPEG ----
struct JpegError
{
    jpeg_error_mgr mgr;
    jmp_buf jump;
    char text[JMSG_LENGTH_MAX];
};
void onJpegError(j_common_ptr cinfo)
{
    JpegError* e = reinterpret_cast<JpegError*>(cinfo->err);
    (*cinfo->err->format_message)(cinfo, e->text);
    longjmp(e->jump, 1);
}

// The libjpeg part on its own (no C++ objects with destructors live across its setjmp). The output is a
// malloc'd buffer (jpeg_mem_dest): *out / *outSize, freed by the caller with free().
bool encodeJpegRaw(const uint8_t* px, uint32_t w, uint32_t h, size_t stride, bool bgra, int quality, unsigned char** out,
                   unsigned long* outSize, char* errText)
{
    jpeg_compress_struct cinfo;
    JpegError jerr;
    jerr.text[0] = 0;
    cinfo.err = jpeg_std_error(&jerr.mgr);
    jerr.mgr.error_exit = onJpegError;
    if (setjmp(jerr.jump))
    {
        std::snprintf(errText, JMSG_LENGTH_MAX, "%s", jerr.text[0] ? jerr.text : "jpeg encode failed");
        jpeg_destroy_compress(&cinfo);
        return false;
    }
    jpeg_create_compress(&cinfo);
    jpeg_mem_dest(&cinfo, out, outSize);
    cinfo.image_width = w;
    cinfo.image_height = h;
    cinfo.input_components = 4;
    cinfo.in_color_space = bgra ? JCS_EXT_BGRX : JCS_EXT_RGBX;
    jpeg_set_defaults(&cinfo);
    jpeg_set_quality(&cinfo, quality, TRUE);
    cinfo.dct_method = JDCT_ISLOW;
    jpeg_start_compress(&cinfo, TRUE);
    while (cinfo.next_scanline < cinfo.image_height)
    {
        JSAMPROW row = const_cast<JSAMPROW>(px + (size_t)cinfo.next_scanline * stride);
        jpeg_write_scanlines(&cinfo, &row, 1);
    }
    jpeg_finish_compress(&cinfo);
    jpeg_destroy_compress(&cinfo);
    return true;
}

void le32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)v;
    p[1] = (uint8_t)(v >> 8);
    p[2] = (uint8_t)(v >> 16);
    p[3] = (uint8_t)(v >> 24);
}
} // namespace

bool slWritePng(const std::string& path, const uint8_t* px, uint32_t w, uint32_t h, size_t stride, bool bgra, int level,
                std::string& err)
{
    if (!px || !w || !h || stride < (size_t)w * 4)
    {
        err = "empty frame";
        return false;
    }
    std::vector<png_bytep> rows;
    try
    {
        rows.resize(h);
    }
    catch (const std::bad_alloc&)
    {
        err = "out of memory";
        return false;
    }
    for (uint32_t y = 0; y < h; ++y) rows[y] = const_cast<png_bytep>(px + (size_t)y * stride);
    FILE* f = openWrite(path);
    if (!f)
    {
        err = "couldn't create " + path;
        return false;
    }
    std::string pngErr;
    const bool ok = writePngRows(f, rows.data(), w, h, bgra, level, &pngErr);
    const bool closed = std::fclose(f) == 0;
    if (!ok) err = pngErr.empty() ? "png write failed" : pngErr;
    else if (!closed) err = "couldn't write " + path + " (disk full?)";
    if (!ok || !closed) removeFile(path);
    return ok && closed;
}

bool slEncodeJpeg(const uint8_t* px, uint32_t w, uint32_t h, size_t stride, bool bgra, int quality, std::vector<uint8_t>& out,
                  std::string& err)
{
    if (!px || !w || !h || stride < (size_t)w * 4)
    {
        err = "empty frame";
        return false;
    }
    unsigned char* buf = nullptr;
    unsigned long size = 0;
    char text[JMSG_LENGTH_MAX] = {};
    const bool ok = encodeJpegRaw(px, w, h, stride, bgra, std::clamp(quality, 10, 100), &buf, &size, text);
    if (ok)
    {
        try
        {
            out.assign(buf, buf + size);
        }
        catch (const std::bad_alloc&)
        {
            std::free(buf);
            err = "out of memory";
            return false;
        }
    }
    else
        err = text;
    std::free(buf);
    return ok;
}

// ---- the AVI ----
// RIFF('AVI ' LIST('hdrl' avih LIST('strl' strh strf)) LIST('movi' '00dc'...) idx1). Sizes and counts are
// written as zero and patched by close().
namespace
{
constexpr uint32_t kHdrlSize = 4 + (8 + 56) + (8 + 4 + (8 + 56) + (8 + 40));   // LIST payload
constexpr uint64_t kOffRiffSize = 4, kOffTotalFrames = 12 + 8 + 4 + 8 + 16, kOffStrhLength = 12 + 8 + 4 + (8 + 56) + 12 + 8 + 32,
                   kOffAvihBuffer = 12 + 8 + 4 + 8 + 28, kOffStrhBuffer = 12 + 8 + 4 + (8 + 56) + 12 + 8 + 36,
                   kOffMoviSize = 12 + 8 + kHdrlSize + 4;
} // namespace

SLMjpegAvi::~SLMjpegAvi()
{
    if (mFile)
    {
        std::string err;
        close(err);
    }
}

bool SLMjpegAvi::put(const void* p, size_t n)
{
    if (std::fwrite(p, 1, n, mFile) != n) return false;
    mPos += n;
    return true;
}

bool SLMjpegAvi::put32(uint32_t v)
{
    uint8_t b[4];
    le32(b, v);
    return put(b, 4);
}

bool SLMjpegAvi::open(const std::string& path, uint32_t w, uint32_t h, uint32_t fps, std::string& err)
{
    mPath = path;
    mW = w;
    mH = h;
    mFps = std::max(1u, fps);
    mFile = openWrite(path);
    if (!mFile)
    {
        err = "couldn't create " + path;
        return false;
    }
    mPos = 0;
    mIndex.clear();
    try
    {
        mIndex.reserve(4096);
    }
    catch (const std::bad_alloc&)
    {
    }
    bool ok = put("RIFF", 4) && put32(0) && put("AVI ", 4);
    // hdrl
    ok = ok && put("LIST", 4) && put32(kHdrlSize) && put("hdrl", 4);
    ok = ok && put("avih", 4) && put32(56) && put32(1000000u / mFps) && put32(0) && put32(0) && put32(0x10 /*AVIF_HASINDEX*/)
         && put32(0 /*total frames*/) && put32(0) && put32(1 /*streams*/) && put32(0 /*suggested buffer*/) && put32(w) && put32(h)
         && put32(0) && put32(0) && put32(0) && put32(0);
    ok = ok && put("LIST", 4) && put32(4 + (8 + 56) + (8 + 40)) && put("strl", 4);
    ok = ok && put("strh", 4) && put32(56) && put("vids", 4) && put("MJPG", 4) && put32(0) && put32(0 /*priority, language*/)
         && put32(0 /*initial frames*/) && put32(1 /*scale*/) && put32(mFps /*rate*/) && put32(0 /*start*/) && put32(0 /*length*/)
         && put32(0 /*suggested buffer*/) && put32(0xFFFFFFFFu /*quality*/) && put32(0 /*sample size*/);
    {
        uint8_t rc[8] = { 0, 0, 0, 0, (uint8_t)w, (uint8_t)(w >> 8), (uint8_t)h, (uint8_t)(h >> 8) };   // rcFrame (int16 x4)
        ok = ok && put(rc, 8);
    }
    ok = ok && put("strf", 4) && put32(40) && put32(40) && put32(w) && put32(h) && put32(1 | (24u << 16) /*planes, bits*/)
         && put("MJPG", 4) && put32(w * h * 3) && put32(0) && put32(0) && put32(0) && put32(0);
    // movi
    ok = ok && put("LIST", 4) && put32(0);
    mMoviStart = mPos;
    ok = ok && put("movi", 4);
    if (!ok)
    {
        err = "couldn't write " + path;
        std::fclose(mFile);
        mFile = nullptr;
        removeFile(path);
        return false;
    }
    return true;
}

bool SLMjpegAvi::add(const uint8_t* jpeg, size_t bytes, std::string& err)
{
    if (!mFile) return false;
    const uint64_t need = 8 + bytes + (bytes & 1) + 16 * (mIndex.size() + 1) + 8;
    if (mPos + need >= kMaxAviBytes || bytes > 0x7FFFFFFF)
    {
        mFull = true;
        return false;
    }
    const Entry e{ (uint32_t)(mPos - mMoviStart), (uint32_t)bytes };
    static const uint8_t zero = 0;
    if (!put("00dc", 4) || !put32((uint32_t)bytes) || !put(jpeg, bytes) || ((bytes & 1) && !put(&zero, 1)))
    {
        err = "couldn't write " + mPath + " (disk full?)";
        mFull = true;
        return false;
    }
    try
    {
        mIndex.push_back(e);
    }
    catch (const std::bad_alloc&)
    {
        err = "out of memory for the video's index";
        mFull = true;
        return false;
    }
    mMaxFrame = std::max(mMaxFrame, (uint32_t)bytes);
    return true;
}

bool SLMjpegAvi::close(std::string& err)
{
    if (!mFile) return false;
    const uint64_t moviEnd = mPos;
    bool ok = put("idx1", 4) && put32((uint32_t)(mIndex.size() * 16));
    for (const Entry& e : mIndex)
        ok = ok && put("00dc", 4) && put32(0x10 /*AVIIF_KEYFRAME*/) && put32(e.offset) && put32(e.size);
    const uint64_t end = mPos;
    auto patch = [this](uint64_t at, uint32_t v)
    {
        uint8_t b[4];
        le32(b, v);
        return std::fseek(mFile, (long)at, SEEK_SET) == 0 && std::fwrite(b, 1, 4, mFile) == 4;
    };
    const uint32_t frames = (uint32_t)mIndex.size(), buffer = mMaxFrame + 8;
    ok = ok && patch(kOffRiffSize, (uint32_t)(end - 8)) && patch(kOffTotalFrames, frames) && patch(kOffStrhLength, frames)
         && patch(kOffAvihBuffer, buffer) && patch(kOffStrhBuffer, buffer) && patch(kOffMoviSize, (uint32_t)(moviEnd - mMoviStart));
    ok = (std::fclose(mFile) == 0) && ok;
    mFile = nullptr;
    if (!ok || frames == 0)
    {
        if (!ok) err = "couldn't finish " + mPath + " (disk full?)";
        removeFile(mPath);
        return false;
    }
    return true;
}

// ---- the pool ----
SLVideoFramePool::SLVideoFramePool(std::string aviPath, std::string pngFolder, uint32_t w, uint32_t h, uint32_t fps, unsigned workers,
                                   uint64_t maxQueuedBytes)
    : mAviPath(std::move(aviPath)), mPngFolder(std::move(pngFolder)), mW(w), mH(h), mMaxBytes(maxQueuedBytes)
{
    std::string err;
    mOpened = mAvi.open(mAviPath, w, h, fps, err);
    if (!mOpened)
    {
        mFailed = true;
        mError = err;
        return;
    }
    if (!workers) workers = std::clamp(std::thread::hardware_concurrency() / 2, 2u, 8u);
    workers = std::clamp(workers, 1u, 16u);
    for (unsigned i = 0; i < workers; ++i)
    {
        try
        {
            mThreads.emplace_back([this] { run(); });
        }
        catch (const std::exception&)
        {
            break;   // fewer threads (at least the ones that started)
        }
    }
    if (mThreads.empty())
    {
        mFailed = true;
        mError = "couldn't start the frame writers";
    }
}

SLVideoFramePool::~SLVideoFramePool()
{
    finish();
}

bool SLVideoFramePool::hasRoom(size_t bytes)
{
    std::lock_guard<std::mutex> lk(mMutex);
    return !mThreads.empty() && !mFailed && !mAvi.full() && (mQueuedBytes == 0 || mQueuedBytes + bytes <= mMaxBytes);
}

void SLVideoFramePool::push(std::vector<uint8_t>&& px, bool bgra, uint64_t index)
{
    {
        std::lock_guard<std::mutex> lk(mMutex);
        mQueuedBytes += px.size();
        Frame f;
        f.px = std::move(px);
        f.bgra = bgra;
        f.index = index;
        mQueue.push_back(std::move(f));
    }
    mCv.notify_one();
}

bool SLVideoFramePool::idle()
{
    std::lock_guard<std::mutex> lk(mMutex);
    return mQueue.empty() && mBusy == 0 && mPending.empty();
}

bool SLVideoFramePool::full()
{
    std::lock_guard<std::mutex> lk(mMutex);
    return mFailed || mAvi.full();
}

void SLVideoFramePool::fail(const std::string& err)
{
    if (!mFailed)
    {
        mFailed = true;
        mError = err;
    }
}

bool SLVideoFramePool::finish()
{
    {
        std::lock_guard<std::mutex> lk(mMutex);
        mDone = true;
    }
    mCv.notify_all();
    for (std::thread& t : mThreads)
        if (t.joinable()) t.join();
    mThreads.clear();
    if (mClosed || !mOpened) return mClosed;
    mClosed = true;
    std::string err;
    const bool ok = mAvi.close(err);
    if (!ok && !err.empty())
    {
        std::lock_guard<std::mutex> lk(mMutex);
        fail(err);
    }
    return ok;
}

bool SLVideoFramePool::takeError(std::string& msg)
{
    std::lock_guard<std::mutex> lk(mMutex);
    if (mError.empty()) return false;
    msg.swap(mError);
    mError.clear();
    return true;
}

void SLVideoFramePool::run()
{
    for (;;)
    {
        Frame f;
        bool failed;
        {
            std::unique_lock<std::mutex> lk(mMutex);
            mCv.wait(lk, [this] { return mDone || !mQueue.empty(); });
            if (mQueue.empty()) return;   // done and drained
            f = std::move(mQueue.front());
            mQueue.pop_front();
            ++mBusy;
            failed = mFailed;
        }
        std::string err;
        std::vector<uint8_t> jpeg;
        const size_t raw = f.px.size();
        bool encoded = false;
        if (!failed)
        {
            encoded = slEncodeJpeg(f.px.data(), mW, mH, (size_t)mW * 4, f.bgra, 90, jpeg, err);
            if (encoded && !mPngFolder.empty())
            {
                char name[40];
                std::snprintf(name, sizeof(name), "frame_%06llu.png", (unsigned long long)f.index);
#ifdef _WIN32
                const std::string path = mPngFolder + "\\" + name;
#else
                const std::string path = mPngFolder + "/" + name;
#endif
                std::string perr;
                if (slWritePng(path, f.px.data(), mW, mH, (size_t)mW * 4, f.bgra, 1, perr)) ++mPngs;
                else err = perr;
            }
        }
        f.px = std::vector<uint8_t>();   // the raw frame is freed before the queue counts it gone
        {
            std::lock_guard<std::mutex> lk(mMutex);
            mQueuedBytes -= std::min<uint64_t>(mQueuedBytes, raw);
            if (!err.empty()) fail(err);
            // the encoded frame waits for its turn in the video (counted against the budget meanwhile);
            // a frame that failed to encode leaves an empty placeholder so the ones after it still go
            mQueuedBytes += jpeg.size();
            try
            {
                mPending[f.index] = std::move(jpeg);
            }
            catch (const std::bad_alloc&)
            {
                fail("out of memory");
            }
            --mBusy;
        }
        // Write every frame that is next in order (one writer of the file at a time).
        std::lock_guard<std::mutex> wl(mWriteMutex);
        for (;;)
        {
            std::vector<uint8_t> next;
            {
                std::lock_guard<std::mutex> lk(mMutex);
                auto it = mPending.find(mNextToWrite);
                if (it == mPending.end()) break;
                next = std::move(it->second);
                mPending.erase(it);
                ++mNextToWrite;
                mQueuedBytes -= std::min<uint64_t>(mQueuedBytes, next.size());
                if (mFailed) continue;   // (failed: drained, not written)
            }
            if (next.empty()) continue;
            std::string werr;
            if (mAvi.add(next.data(), next.size(), werr))
                ++mVideoFrames;
            else if (!werr.empty())
            {
                std::lock_guard<std::mutex> lk(mMutex);
                fail(werr);
            }
        }
    }
}
