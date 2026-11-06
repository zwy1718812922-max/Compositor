#pragma once
#include <memory>

namespace compositor {
// Read large sources without replacing the shared pixel working set. Its
// 16 MiB temporary cache is covered by the renderer's workspace reservation.
class PixelReadScope {
public:
    explicit PixelReadScope(bool enabled=true);
    ~PixelReadScope();
    PixelReadScope(const PixelReadScope &)=delete;
    PixelReadScope &operator=(const PixelReadScope &)=delete;
private:
    friend class PagePool;
    struct State;
    std::unique_ptr<State> state_;
    State *previous_=nullptr;
    static thread_local State *current_;
};
}
