// Retain an opt-in inventory command owner through an asynchronous classic bridge callback.
#pragma once
#include <memory>
#include <utility>

template<class Callback>
auto llRetainInventoryOperation(const std::weak_ptr<void>& operation_owner, Callback callback)
{
    return [owner = operation_owner.lock(), callback](auto&&... args) -> decltype(auto)
    {
        return callback(std::forward<decltype(args)>(args)...);
    };
}
