// Value-only native view of the existing notification form.
#pragma once
#include <string>
#include <cstdint>
#include <cstddef>
#include <vector>
namespace ssnewui
{
inline uint64_t nearbyRequestIndex(uint64_t revision, size_t retained, size_t localIndex)
{ return revision - static_cast<uint64_t>(retained) + static_cast<uint64_t>(localIndex); }

struct ChatRequestButton
{
    std::string name, label;
    bool disabled = false;
    bool operator==(const ChatRequestButton&) const = default;
};
struct ChatRequestView
{
    std::string message, status;
    std::vector<ChatRequestButton> buttons;
};
}
