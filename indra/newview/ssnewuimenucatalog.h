// The top bar's pins as the setting holds them (UINewTopPins): command ids, one a line, at most 8,
// each at most 512 bytes; garbage loads what is valid and leaves the setting alone.
#pragma once
#include <algorithm>
#include <string>
#include <string_view>
#include <vector>
namespace ssnewui
{
inline std::vector<std::string> menuPinIDs(const std::string& encoded)
{
    std::vector<std::string> result;
    constexpr size_t limit=8*513;
    const std::string_view input(encoded.data(),std::min(limit,encoded.size()));
    size_t at=0;
    while(at<input.size() && result.size()<8)
    {
        const size_t end=input.find('\n',at);
        if(end==std::string_view::npos && input.size()<encoded.size()) break;
        const size_t length=(end==std::string_view::npos?input.size():end)-at;
        if(length && length<=512)
        {
            const std::string id(input.substr(at,length));
            if(std::find(result.begin(),result.end(),id)==result.end()) result.push_back(id);
        }
        if(end==std::string_view::npos) break;
        at=end+1;
    }
    return result;
}
inline std::string encodeMenuPins(const std::vector<std::string>& ids)
{
    std::string result;
    for(size_t i=0;i<ids.size() && i<8;++i) if(ids[i].size()<=512 && ids[i].find('\n')==std::string::npos)
        { if(!result.empty()) result+='\n'; result+=ids[i]; }
    return result;
}
}
