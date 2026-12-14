#include "llcleanrayarena.h"
#include <cassert>
#include <cstdint>
#include <cstdio>
int main()
{
    constexpr uint64_t pixels=3840ull*2088;
    for (uint64_t views: {1u,2u})
    {
        const uint64_t count=pixels*views;
        const uint64_t cap=llcleanray::capacity(count,0.25,true,count*2);
        assert(cap>=count && cap>=count+count/4 && cap<=count*2);
        assert(llcleanray::capacity(count,0.25,false,count*2)<cap);
        assert(llcleanray::capacity(count,1.0,true,count*2)==count*2);
        std::printf("%llu views: %llu dense rays + ordinary budget = %llu records, %llu payload bytes (bin lists excluded)\n",
                    (unsigned long long)views,(unsigned long long)count,(unsigned long long)cap,(unsigned long long)cap*128);
    }
    assert(llcleanray::capacity(17,0.25,true,34)==34);
    for (unsigned view=0;view<4;view++) for(unsigned x=0;x<32768;x+=257) for(unsigned y=0;y<32768;y+=509)
    {
        const uint32_t entry=x|(y<<15)|(view<<30);
        assert((entry&0x7fffu)==x && ((entry>>15)&0x7fffu)==y && (entry>>30)==view);
    }
    // A partial mirror preserves its ordinary reflection (including its own RT splice).
    for(double weight: {0.0,0.125,0.5,0.875,1.0})
    {
        const double env=3,ssr=7,ray=11,mirror=19,alpha=0.4,splice=0.7;
        const double ordinary=(1-alpha)*env+alpha*ssr+splice*(1-alpha)*(ray-env);
        const double result=(1-weight)*ordinary+weight*mirror;
        const double expected=(1-weight)*((1-alpha)*((1-splice)*env+splice*ray)+alpha*ssr)+weight*mirror;
        assert(std::abs(result-expected)<1e-12);
    }
}
