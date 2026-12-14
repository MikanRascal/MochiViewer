// Actual viewer SVG parser/rasterizer. No viewer, account, GL or GPU.
#include "llimagesvg.h"
#include "llimage.h"
#include "llimagepng.h"
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <iterator>

static void require(bool value, const char* message)
{
    if (!value) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); }
}

int main(int argc, char** argv)
{
    require(argc == 3, "pass Phosphor source directory and owned output directory");
    const std::filesystem::path input(argv[1]), output(argv[2]);
    std::filesystem::create_directories(output);
    const F32 box[4] = {0.f, 0.f, 1.f, 1.f};
    // The parcel marks that say no (the icon set, scripts/ui/newui_board_icons.py): a line, then the thing it crosses out.
    for (const char* name : {"newui-no-voice", "newui-no-fly", "newui-no-push", "newui-no-build", "newui-no-scripts", "newui-hidden-avatars"})
    {
        std::ifstream stream(input / (std::string(name) + ".svg"));
        require(stream.good(), "read bundled status SVG");
        const std::string text((std::istreambuf_iterator<char>(stream)), {});
        const auto svg = LLImageSVG::parse(text);
        require(svg.notNull(), "native SVG parse");
        auto image = svg->rasterize(96, 96, LLColor4U(255,255,255,255), box);
        require(image.notNull() && image->getComponents() == 4, "native RGBA rasterization");
        std::string lineOnly = text;
        const std::string line = "<path d=\"M4 4l16 16\"/>";
        const auto lineStart = lineOnly.find(line), drawingEnd = lineOnly.find("</svg>");
        require(lineStart != std::string::npos && drawingEnd != std::string::npos && drawingEnd > lineStart + line.size(), "the line, then the pictogram");
        lineOnly.erase(lineStart + line.size(), drawingEnd - lineStart - line.size());
        const auto baselineSvg = LLImageSVG::parse(lineOnly);
        require(baselineSvg.notNull(), "line-only reference parse");
        const auto baseline = baselineSvg->rasterize(96,96,LLColor4U(255,255,255,255),box);
        require(baseline.notNull(), "line-only reference rasterization");
        unsigned interior = 0;
        // Compare actual loader output against a line-only document. This
        // is orientation-independent and catches unsupported SVG shapes.
        for (int pixel = 0; pixel < 96*96; ++pixel)
            if (int(image->getData()[pixel*4+3]) > int(baseline->getData()[pixel*4+3])+64) ++interior;
        require(interior > 8, "action pictogram survives native parsing, not only the line");
        auto compact = svg->rasterize(14, 14, LLColor4U(255,255,255,255), box);
        require(compact.notNull(), "native 14-pixel status icon");
        LLPointer<LLImagePNG> png = new LLImagePNG;
        require(png->encode(image, 0.f), "encode native icon receipt");
        // Standalone fixture: do not use the viewer's APR-global file pool.
        std::ofstream receipt(output/(std::string(name)+".png"), std::ios::binary);
        receipt.write(reinterpret_cast<const char*>(png->getData()), png->getDataSize());
        require(receipt.good(), "write native icon receipt");
        std::cout << name << " interior=" << interior << '\n';
    }
    std::cout << "PASS: actual native SVG parser, inner pictograms and 14/96px rasterization\n";
}
