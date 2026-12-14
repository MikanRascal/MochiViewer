#include "llvkhitch.h"
#include <cassert>
#include <cstring>

int main()
{
    LLVKHitch::frameBoundary(false);
    {
        LLVKHitch::Scope disabled("disabled", false);
        assert(!disabled.owner && disabled.t0 == std::chrono::steady_clock::time_point{});
        VK_UI_HITCH_SCOPE("disabled_macro");
        assert(LLVKHitch::breadcrumb().depth == 0);
    }
    for (auto& slot : LLVKHitch::state().slots) assert(!slot.name);
    LLVKHitch::frameBoundary(false, true);
    {
        VK_HITCH_SCOPE("parent");
        { VK_UI_HITCH_SCOPE("detail"); }
        assert(LLVKHitch::breadcrumb().depth == 1);
    }
    assert(LLVKHitch::breadcrumb().depth == 0);
    auto* detail = LLVKHitch::slot("detail");
    assert(detail->timed && detail->parent && !std::strcmp(detail->parent, "parent"));
    LLVKHitch::frameBoundary(false);
    assert(!LLVKHitch::state().ui_detail);
}
