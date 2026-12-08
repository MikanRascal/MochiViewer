// The top bar's pins as UINewTopPins holds them (ssnewuimenucatalog.h): parsed, deduplicated and
// bounded; garbage loads what is valid. Built and run by scripts/check/checks/newui_menu.py.
#include "ssnewuimenucatalog.h"
#include <cassert>
#include <iostream>
int main()
{
    using namespace ssnewui;
    auto ids=menuPinIDs("menu:a\nmenu:b\nmenu:a\n");
    assert(ids.size()==2 && menuPinIDs(encodeMenuPins(ids))==ids);
    assert(menuPinIDs(std::string(513,'x')).empty());
    assert(menuPinIDs(std::string(50000,'\n')).empty());
    std::string encoded;
    for(int i=0;i<20;++i)encoded+="id:"+std::to_string(i)+"\n";
    assert(menuPinIDs(encoded).size()==8);
    // The defaults (decision 1): Map and Upload.
    assert((menuPinIDs("newui:map\nnewui:upload")==std::vector<std::string>{"newui:map","newui:upload"}));
    std::cout<<"PASS: pin round-trip/dedup/limits\n";
}
