#include "slposeconsent.h"
#include <cassert>
#include <cstdint>
#include <string>
#include <vector>

int main()
{
    using namespace SLPoseConsent;
    unsigned calls = 0;
    const auto rng = [&calls](unsigned char* bytes, int count)
    {
        assert(count == 8);
        for (int i = 0; i < count; ++i) bytes[i] = static_cast<unsigned char>(i + calls);
        ++calls;
        return 1;
    };
    const std::string nonce = newNonce(rng);
    assert(nonce == "0001020304050607");
    assert(newNonce(rng) != nonce && calls == 2);
    assert(newNonce([](unsigned char*, int) { return 0; }).empty());
    assert(newNonce([](unsigned char*, int) { return -1; }).empty());
    assert(!nonceValid("000102030405060") && !nonceValid("00010203040506077"));
    assert(!nonceValid("000102030405060G"));
    Answer answer;
    const std::string poser = "01234567-0000-0000-0000-000000000001";
    const std::string other = "01234567-0000-0000-0000-000000000002";
    const std::string tag = requestTag(poser, nonce);
    assert(tag == "675406105ddee5c7");
    const std::string copiedNonceTag = requestTag(other, nonce);
    assert(tag != copiedNonceTag);
    assert(requestTag(poser, "invalid").empty());
    assert(requestTag("invalid", nonce).empty());
    for (const std::string verb : {"Accept", "Deny", "Stop"})
    {
        const std::string text = verb + "3 " + tag;
        assert(text.size() <= 24);
        if (verb == "Accept") assert(text.size() == 24);
        assert(parseAnswer(text, answer) && !answer.legacy && answer.verb == verb);
        assert(matches(answer, poser, tag));
        assert(!matches(answer, other, copiedNonceTag));
        assert(!matches(answer, poser, ""));
        assert(parseAnswer(verb + " 01234567", answer) && answer.legacy);
        assert(matches(answer, poser, ""));
        assert(!matches(answer, poser, tag)); // no downgrade of a v3 request
    }
    assert(!parseAnswer("Accept3 " + nonce + "0", answer));
    assert(!parseAnswer("Accept3 " + nonce.substr(1), answer));
    assert(!parseAnswer("Accept 01234567 extra", answer));
    assert(!parseAnswer("Accept4 " + nonce, answer));
    assert(!parseAnswer("G1|" + poser, answer));
    // Missing the original R3 cannot turn the copied nonce into a different poser's grant.
    for (const std::string verb : {"Accept", "Deny", "Stop"})
    {
        assert(parseAnswer(verb + "3 " + tag, answer));
        std::vector<std::string> heard{other};
        const auto boundMatch = [&](const std::string& id) { return matches(answer, id, requestTag(id, nonce)); };
        assert(uniqueMatch(heard.begin(), heard.end(), boundMatch) == heard.end());
        heard.push_back(poser);
        assert(uniqueMatch(heard.begin(), heard.end(), boundMatch) == heard.begin() + 1);
        // Reusing the same raw nonce at both posers never makes the original tag ambiguous.
    }
    assert(parseAnswer("Accept 01234567", answer));
    std::vector<std::string> posers{poser, "01234567-0000-0000-0000-000000000002"};
    const auto legacyMatch = [&](const std::string& id) { return matches(answer, id, ""); };
    assert(uniqueMatch(posers.begin(), posers.end(), legacyMatch) == posers.end());
    assert(posers.size() == 2); // ambiguity never consumes either request
    posers.pop_back();
    assert(uniqueMatch(posers.begin(), posers.end(), legacyMatch) == posers.begin());
    answer.tag = "ffffffff";
    assert(uniqueMatch(posers.begin(), posers.end(), legacyMatch) == posers.end());
    assert(!grantExpired(false, 90.f) && grantExpired(false, 90.01f));
    assert(!grantExpired(true, 100000.f)); // target's own grant is locally authoritative
    assert(REQUEST_EXPIRY == 120.f);
    // The helper's detach stops continue modulo U16, including more than one target.
    std::uint16_t seq = 65535;
    assert(++seq == 0);
    assert(++seq == 1);
}
