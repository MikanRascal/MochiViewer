/** Internal scheduling metadata, independent of numeric policy-class IDs. */
#ifndef LL_HTTPPOLICYROLE_H
#define LL_HTTPPOLICYROLE_H
namespace LLCore
{
enum class HttpPolicyRole { Ordinary, LongPoll, Texture, Mesh2, LargeMesh, TextureAux };
}
#endif
