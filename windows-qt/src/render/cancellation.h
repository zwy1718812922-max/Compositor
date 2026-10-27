#pragma once
#include <cstddef>
#include <functional>
#include <stdexcept>
#include <utility>

namespace compositor {
// Nested render operations inherit cancellation without sharing mutable state
// between worker threads. Each scope owns the callback it installs.
inline thread_local const std::function<bool()> *renderCancellation = nullptr;
class RenderCancellationScope {
    std::function<bool()> callback_;
    const std::function<bool()> *previous_;
public:
    explicit RenderCancellationScope(std::function<bool()> callback = {})
        : callback_(std::move(callback)), previous_(renderCancellation) {
        if(callback_)renderCancellation=&callback_;
    }
    ~RenderCancellationScope(){renderCancellation=previous_;}
    RenderCancellationScope(const RenderCancellationScope &)=delete;
    RenderCancellationScope &operator=(const RenderCancellationScope &)=delete;
};
inline void checkRenderCancellation(){
    if(renderCancellation&&(*renderCancellation)())throw std::runtime_error("Rendering canceled");
}
template<class Index,class Count>
inline bool renderingContinues(Index index,Count count,std::size_t interval=1){
    if(index>=count)return false;
    if(std::size_t(index)%interval==0)checkRenderCancellation();
    return true;
}
}
