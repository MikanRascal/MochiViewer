#include "slaowire.h"
#include <cassert>
#include <string>
#include <vector>
int main()
{
    using namespace SLAOWire;
    assert(VERSION == 2 && validChannel(ERROR_CHANNEL));
    for (int channel : {0, -1, -2147483647, 2147483647}) assert(!validChannel(channel));
    for (int channel : {1, 4711, 2147483646}) assert(validChannel(channel));
    const std::vector<std::string> names{"", "Dance", "Dance, A=B", "Literal%2C", "\"quote\"",
        "space name", "line\nbreak\r", u8"Café,踊る=♥"};
    for (const auto& name : names)
    {
        const std::string encoded = encodeName(name);
        assert(encoded.find_first_of(",=\" \r\n") == std::string::npos);
        std::string decoded;
        assert(decodeName(encoded, decoded) && decoded == name);
        const std::string command = "slao:set2:" + encoded + "=force";
        assert(command.find(',') == std::string::npos);
        const auto eq = command.find('=');
        assert(command.substr(eq + 1) == "force");
        assert(decodeName(command.substr(10, eq - 10), decoded) && decoded == name);
    }
    assert(encodeName("Dance, A=B%") == "Dance%2C%20A%3DB%25");
    std::string output = "unchanged";
    for (const std::string bad : {"%", "%0", "%Q1", "%1Q"})
    {
        assert(!decodeName(bad, output) && output == "unchanged");
    }
    assert(decodeName("%2c%3d%25", output) && output == ",=%");
    // Legacy set: remains literal: a pre-existing set named %2C can still be selected.
    const std::string literal = "slao:set:%2C";
    assert(literal.substr(9) == "%2C");
}
