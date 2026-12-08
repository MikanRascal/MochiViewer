// #703 The login card's last-screen backdrop (ssnewuiloginbackdrop.h): screen_last read, scaled, blurred and dithered
// (ssblur, ssnewuiloginblur.h) off the main thread, written as a small PNG in the cache.
#include "llviewerprecompiledheaders.h"
#include "ssnewuiloginbackdrop.h"

#include "lldir.h"
#include "llfile.h"
#include "llimagepng.h"
#include "llstring.h"
#include "ssnewuiloginblur.h"

#include <atomic>
#include <cstring>
#include <functional>
#include <iterator>
#include <map>
#include <memory>
#include <mutex>
#include <thread>

namespace
{
struct Job
{
    std::atomic<bool> done{ false };
    bool              ok = false;
    std::string       file; // the prepared picture
};
std::mutex                                  sMutex;
std::map<std::string, std::shared_ptr<Job>> sJobs;     // by picture key (path, size, time)
std::atomic<bool>                           sFinished{ false };

std::string keyFor(const std::string& path)
{
    llstat st{};
    if (LLFile::stat(path, &st) != 0)
        return std::string();
    return path + "|" + std::to_string((long long)st.st_size) + "|" + std::to_string((long long)st.st_mtime);
}

bool writePng(const std::vector<unsigned char>& rgba, int w, int h, const std::string& path)
{
    LLPointer<LLImageRaw> raw = new LLImageRaw(U16(w), U16(h), S8(4));
    if (raw->isBufferInvalid())
        return false;
    std::memcpy(raw->getData(), rgba.data(), rgba.size());
    // (LLImageRaw rows are bottom first; the blur's are top first)
    raw->verticalFlip();
    LLPointer<LLImagePNG> png = new LLImagePNG();
    if (!png->encode(raw, 0.f) || !png->getData() || png->getDataSize() <= 0)
        return false;
    // (plain streams, no APR file pool: this runs on its own thread)
    const std::string part = path + ".part";
    {
        llofstream out(part, std::ios::binary | std::ios::trunc);
        if (!out.is_open())
            return false;
        out.write(reinterpret_cast<const char*>(png->getData()), png->getDataSize());
        if (!out.good())
            return false;
    }
    return LLFile::rename(part, path) == 0;
}

void prepare(std::string source, std::shared_ptr<Job> job)
{
    try
    {
        std::string bytes;
        {
            llifstream in(source, std::ios::binary);
            if (in.is_open())
                bytes.assign(std::istreambuf_iterator<char>(in), std::istreambuf_iterator<char>());
        }
        LLPointer<LLImagePNG> png = new LLImagePNG();
        LLPointer<LLImageRaw> raw = new LLImageRaw();
        U8* dst = bytes.empty() || bytes.size() > (64u << 20) ? nullptr : png->allocateData(S32(bytes.size()));
        if (dst)
            std::memcpy(dst, bytes.data(), bytes.size());
        if (dst && png->updateData() && png->decode(raw, 0.f) && !raw->isBufferInvalid() && raw->getComponents() >= 3)
        {
            raw->verticalFlip(); // top row first
            const ssblur::Size t = ssblur::target(raw->getWidth(), raw->getHeight());
            ssblur::Image img = ssblur::downscale(raw->getData(), raw->getWidth(), raw->getHeight(), raw->getComponents(), t.w, t.h);
            ssblur::gaussian(img, ssblur::kSigma);
            job->ok = writePng(ssblur::quantize(img), img.w, img.h, job->file);
        }
    }
    catch (...)
    {
        job->ok = false;
    }
    job->done.store(true, std::memory_order_release);
    sFinished.store(true, std::memory_order_release);
}
} // namespace

std::string SSNewUILoginBackdrop::prepared(const std::string& screenLast)
{
    const std::string key = keyFor(screenLast);
    if (key.empty())
        return std::string();
    std::shared_ptr<Job> job;
    {
        std::lock_guard<std::mutex> lock(sMutex);
        auto it = sJobs.find(key);
        if (it == sJobs.end())
        {
            job = std::make_shared<Job>();
            const std::string stem = gDirUtilp->getExpandedFilename(LL_PATH_CACHE, "login_backdrop_v3_" + std::to_string(std::hash<std::string>()(key)));
            job->file = stem + ".png";
            sJobs.emplace(key, job);
            // A picture prepared by an earlier launch is used as it is.
            if (gDirUtilp->fileExists(job->file))
            {
                job->ok = true;
                job->done.store(true);
            }
            else
            {
                try
                {
                    std::thread(prepare, screenLast, job).detach(); // (a few tens of ms of decoding: never in a frame)
                }
                catch (...)
                {
                    job->done.store(true);
                }
            }
        }
        else
            job = it->second;
    }
    if (!job->done.load(std::memory_order_acquire) || !job->ok)
        return std::string();
    return job->file;
}

bool SSNewUILoginBackdrop::poll()
{
    return sFinished.exchange(false, std::memory_order_acq_rel);
}
