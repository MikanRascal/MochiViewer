// Standalone test harness for slupdatepatch.cpp + slupdateapply.cpp + slupdateverify.cpp.
// Exercises:
//  - parseManifest (schema 2, Stable/Matcha lane checks, tamper/wrong-key rejection)
//  - parseFilesIndexGz + path traversal rejection
//  - coalesceZipRanges + extractZipEntryFromBuffer / extractZipEntryFromFile
//  - applyBinaryPatch (happy path, wrong SHA-256 rejection, truncated/corrupt patch rejection)

#include <boost/json/src.hpp>

#include "slupdateapply.h"
#include "slupdatepatch.h"
#include "slupdateverify.h"

#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{
    std::string read_all(const std::string& p)
    {
        std::ifstream in(p, std::ios::binary);
        return std::string((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
    }
}

int main(int argc, char** argv)
{
    if (argc < 2) return 2;
    const std::string cmd = argv[1];

    if (cmd == "verify-manifest" && argc == 6)
    {
        // verify-manifest <manifest_txt> <sig_b64> <pubkey_hex> <lane>
        SLUpdateApply::Manifest m;
        std::string err;
        const std::string manifest = read_all(argv[2]);
        const std::string sig = argv[3];
        const std::string pub = argv[4];
        const std::string lane = argv[5];
        if (!SLUpdateApply::parseManifest(manifest, sig, m, err, pub.c_str()))
        {
            std::cerr << "parseManifest failed: " << err << "\n";
            return 10;
        }
        if (!SLUpdateApply::laneAllowsChannel(lane, m.channel))
        {
            std::cerr << "lane " << lane << " rejected channel " << m.channel << "\n";
            return 11;
        }
        std::cout << "OK schema=" << m.schema << " build=" << m.build
                  << " channel=" << m.channel << " patches=" << m.patches.size() << "\n";
        return 0;
    }

    if (cmd == "apply-patch" && argc == 7)
    {
        // apply-patch <old> <patch> <out> <expected_sha256> <expected_size>
        std::string err;
        const unsigned long long sz = std::strtoull(argv[6], nullptr, 10);
        if (!SLUpdatePatch::applyBinaryPatch(argv[2], argv[3], argv[4], argv[5], sz, err))
        {
            std::cerr << "applyBinaryPatch failed: " << err << "\n";
            return 12;
        }
        std::cout << "PATCH_OK\n";
        return 0;
    }

    if (cmd == "extract-zip-range" && argc == 6)
    {
        // extract-zip-range <files_gz> <zip_path> <rel_path> <out_path>
        std::vector<SLUpdatePatch::FileEntry> files;
        std::string err;
        if (!SLUpdatePatch::parseFilesIndexGz(argv[2], files, err))
        {
            std::cerr << "parseFilesIndexGz failed: " << err << "\n";
            return 13;
        }
        std::vector<SLUpdatePatch::FileEntry> pick;
        for (const auto& f : files)
        {
            if (f.path == argv[4]) pick.push_back(f);
        }
        if (pick.size() != 1)
        {
            std::cerr << "target path not found in index: " << argv[4] << "\n";
            return 14;
        }
        std::vector<SLUpdatePatch::RangeBatch> batches;
        SLUpdatePatch::coalesceZipRanges(pick, batches);
        if (batches.size() != 1) return 15;
        const auto& b = batches[0];
        const size_t len = (size_t)(b.last_byte - b.first_byte + 1);
        std::ifstream zf(argv[3], std::ios::binary);
        zf.seekg((std::streamoff)b.first_byte, std::ios::beg);
        std::vector<uint8_t> buf(len);
        if (!zf.read(reinterpret_cast<char*>(buf.data()), (std::streamsize)len)) return 16;

        if (!SLUpdatePatch::extractZipEntryFromBuffer(buf.data(), buf.size(), b.first_byte, pick[0], argv[5], err))
        {
            std::cerr << "extractZipEntryFromBuffer failed: " << err << "\n";
            return 17;
        }
        // Also verify extractZipEntryFromFile on the whole ZIP starting at offset 0.
        const std::string out2 = std::string(argv[5]) + ".filemode";
        if (!SLUpdatePatch::extractZipEntryFromFile(argv[3], 0, pick[0], out2, err))
        {
            std::cerr << "extractZipEntryFromFile failed: " << err << "\n";
            return 18;
        }
        std::cout << "EXTRACT_OK batches=" << batches.size() << " bytes=" << len << "\n";
        return 0;
    }

    if (cmd == "path-safety")
    {
        const char* bad[] = {
            "", "/abs", "a/../b", "../escape", "C:drive", "a\\b", "CON", "aux.txt", "trail ", "dot.", "a//b"
        };
        for (const char* p : bad)
        {
            if (SLUpdatePatch::isSafeRelPath(p))
            {
                std::cerr << "unsafe path accepted: " << p << "\n";
                return 20;
            }
        }
        const char* good[] = { "MochiViewer.exe", "llplugin/libcef.dll", "skins/default/xui/en/notifications.xml" };
        for (const char* p : good)
        {
            if (!SLUpdatePatch::isSafeRelPath(p))
            {
                std::cerr << "safe path rejected: " << p << "\n";
                return 21;
            }
        }
        std::cout << "PATH_SAFETY_OK\n";
        return 0;
    }

    return 2;
}
