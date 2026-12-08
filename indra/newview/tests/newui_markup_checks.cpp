// Actual LLUrlRegistry + native view adapter. Public synthetic text only, no viewer or network idle.
#include "linden_common.h"
#include "ssnewuichatmarkup.h"
#include "ssnewuiavatarnames.h"
#include "llavatarname.h"
#include "ssnewuikitstyle.h"
#include "llfontgl.h"
#include <cstdlib>
#include <iostream>
// The low-level URL library delegates anonymisation to the viewer; no avatar URL
// or live identity is used in this fixture. Keep that external policy seam inert.
class LLAvatarName;
const std::string& rlvGetAnonym(const LLAvatarName&)
{
    static const std::string value="Anonymous Resident";
    return value;
}
static void require(bool ok,const char* message) { if(!ok) { std::cerr << "FAIL: " << message << '\n'; std::exit(1); } }
int main()
{
    // LLStyle constructs a default font handle even for text-only URL matching.
    // Create the registry without GL textures; this test never draws through LLFontGL.
    LLFontGL::initClass(96.f,1.f,1.f,".",false);
    LLAvatarName person;
    LLSD record;
    record["display_name"]="Aurora Example"; record["username"]="example";
    record["legacy_first_name"]="Example"; record["legacy_last_name"]="Resident";
    person.fromLLSD(record);
    LLAvatarName::setUseDisplayNames(false);
    require(ssnewui::newuiAvatarName(person,false)=="Aurora Example","native display policy independent of classic username mode");
    require(ssnewui::newuiAvatarName(person,true)=="Aurora Example (example)","optional lowercase account suffix");
    record["legacy_last_name"]="Tester"; record["username"]="example.tester"; person.fromLLSD(record);
    require(ssnewui::newuiAvatarName(person,true)=="Aurora Example (example.tester)","legacy two-part username uses dots");
    require(ssnewui::newuiAvatarSearch(person).find("example.tester")!=std::string::npos,"hidden username remains searchable");
    record["is_display_name_default"]=true; person.fromLLSD(record);
    require(ssnewui::newuiAvatarName(person,true)=="Aurora Example","default name does not duplicate username");
    record["is_display_name_default"]=false; record["display_name"]="EXAMPLE.TESTER"; person.fromLLSD(record);
    require(ssnewui::newuiAvatarName(person,true)=="EXAMPLE.TESTER","case-only equality does not duplicate name");
    person.fromString("Temporary Resident");
    require(ssnewui::newuiAvatarName(person,false)=="Loading...","unknown names never flash a legacy fallback");
    LLAvatarName::setUseDisplayNames(true);
    const std::string agentURL="secondlife:///app/agent/11111111-2222-4333-8444-555555555555/about";
    const auto agentMarkup=ssnewui::chatMarkup(agentURL,&LLUrlRegistryNullCallback,{},[](const LLUUID&) { return "Display <Name> (example.tester)"; });
    require(agentMarkup.find("Display &lt;Name&gt; (example.tester)")!=std::string::npos,"name URLs use injected shared policy and escape labels");
    const auto mention=ssnewui::chatMarkup(agentURL.substr(0,agentURL.rfind('/')+1)+"mention",&LLUrlRegistryNullCallback,{},[](const LLUUID&) { return "Display Name"; });
    require(mention.find("@Display Name")!=std::string::npos,"mentions use shared policy and preserve classic @ prefix");
    const auto gridName=ssnewui::chatMarkup("x-grid-location-info://example.invalid/app/agent/11111111-2222-4333-8444-555555555555/legacyname",&LLUrlRegistryNullCallback,{},[](const LLUUID&) { return "Grid Display"; });
    require(gridName.find("Grid Display")!=std::string::npos,"grid profile/name URLs use the same policy");
    bool resolvedAnonymous=false;
    ssnewui::chatMarkup(agentURL.substr(0,agentURL.rfind('/')+1)+"RLVANONYM",&LLUrlRegistryNullCallback,{},[&](const LLUUID&) { resolvedAnonymous=true; return "Must not reveal"; });
    require(!resolvedAnonymous,"case-insensitive explicit anonymous links never resolve a real name");
    const auto authored=ssnewui::chatMarkup("["+agentURL+" Custom authored label]",&LLUrlRegistryNullCallback,{},[](const LLUUID&) { return "Wrong replacement"; });
    require(authored.find("Custom authored label")!=std::string::npos && authored.find("Wrong replacement")==std::string::npos,"explicit authored link labels are content, not name formatting");
    const auto plain=ssnewui::chatMarkup("<nolink>https://example.invalid/plain</nolink>");
    require(plain=="https://example.invalid/plain","classic nolink label, no link or raw tags");
    const auto mixed=ssnewui::chatMarkup("<nolink>https://example.invalid/plain</nolink> https://example.invalid/link");
    require(mixed.find("chat-url=\"https://example.invalid/link\"")!=std::string::npos,"classic HTTP link metadata");
    require(mixed.find("chat-url=\"https://example.invalid/plain\"")==std::string::npos,"nolink does not become clickable");
    const auto colored=ssnewui::chatMarkup("https://example.invalid/link", &LLUrlRegistryNullCallback, "#123456ff");
    require(colored.find("style=\"color: #123456ff;\"")!=std::string::npos,"classic configured link color reaches the native link");
    const auto hostile=ssnewui::chatMarkup("<script>bad</script> {{secret}} & \"text\"");
    require(hostile.find("<script>")==std::string::npos && hostile.find("{{")==std::string::npos,"no markup or model-expression injection");
    require(hostile.find("&#123;")!=std::string::npos,"escaped binding delimiters");
    const auto slurl=ssnewui::chatMarkup("secondlife://Example/128/128/25");
    require(slurl.find("chat-url=")!=std::string::npos && slurl.find("Example")!=std::string::npos,"classic SLURL label/target");
    const auto bracket=ssnewui::chatMarkup("[https://example.invalid/path Example label]");
    require(bracket.find("chat-url=")!=std::string::npos && bracket.find("Example label")!=std::string::npos,"classic bracket URL label");
    // The stream's plain text: a chat relay's "<agent SLURL>: words" shows the speaker's name, unescaped, no markup.
    const auto relay=ssnewui::chatPlainText("secondlife:///app/agent/11111111-2222-4333-8444-555555555555/inspect: going home",
        &LLUrlRegistryNullCallback,[](const LLUUID&) { return "Display <Name>"; });
    require(relay=="Display <Name>: going home","plain text: an agent SLURL is the speaker's name");
    bool plainAnonymous=false;
    ssnewui::chatPlainText(agentURL.substr(0,agentURL.rfind('/')+1)+"rlvanonym",&LLUrlRegistryNullCallback,[&](const LLUUID&) { plainAnonymous=true; return "Must not reveal"; });
    require(!plainAnonymous,"plain text: explicit anonymous links never resolve a real name");
    require(ssnewui::chatPlainText("<nolink>https://example.invalid/plain</nolink> & more")=="https://example.invalid/plain & more","plain text: labels, nothing escaped");
    // An emoji (and its variation selector) in the emoji font's span, as classic's emoji segments; the text beside it plain.
    const auto emo=ssnewui::chatMarkup("hi \xF0\x9F\x98\x80\xEF\xB8\x8F" " & bye");
    require(emo=="hi <span class=\"chatemo\">\xF0\x9F\x98\x80\xEF\xB8\x8F" "</span> &amp; bye","emoji in the emoji font's span");
    std::cout << "PASS: real URL registry nolink/HTTP/SLURL/bracket labels; safe RML and binding escaping; plain text labels; emoji spans\n";
}
