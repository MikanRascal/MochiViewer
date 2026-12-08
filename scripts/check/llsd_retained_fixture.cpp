// Real LLSD private implementation linked from the configured llcommon archive.
#include "llsd.h"
#include "lladmissionutil.h"
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <new>
static bool denyHeap=false;
void* operator new(std::size_t n){if(denyHeap)throw std::bad_alloc();if(auto p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void*p)noexcept{std::free(p);}void operator delete(void*p,std::size_t)noexcept{std::free(p);}
static size_t measure(const LLSD& value)
{
    size_t charge=0;denyHeap=true;
    assert(value.retainedBytes(std::numeric_limits<size_t>::max(),charge));
    size_t output=91;assert(!value.retainedBytes(charge-1,output)&&output==91);
    for(unsigned i=0;i<10000;++i){output=0;assert(value.retainedBytes(charge,output)&&output==charge);}
    denyHeap=false;return charge;
}
int main()
{
    LLSD small=LLSD::emptyMap();small["a"]=1;auto basic=measure(small);
    LLSD copy=small;assert(measure(copy)==basic);copy["a"]="changed";
    assert(small["a"].asInteger()==1&&copy["a"].asString()=="changed");
    LLSD text(std::string(1<<20,'x'));text=std::string("x");
    assert(measure(text)>=text.asStringRef().capacity());
    assert(text.asStringRef().capacity()>100000);
    LLSD binary(LLSD::Binary(1<<20,7));const LLSD::Binary shortBinary(1,7);binary=shortBinary;
    assert(measure(binary)>=binary.asBinary().capacity()&&binary.asBinary().capacity()>100000);
    LLSD array=LLSD::emptyArray();for(unsigned i=0;i<10000;++i)array.append(LLSD());
    for(unsigned i=0;i<9999;++i)array.erase(0);
    assert(array.size()==1&&measure(array)>10000*sizeof(LLSD));
    LLSD key=LLSD::emptyMap();key[std::string(10000,'k')]=1;assert(measure(key)>10000);
    LLSD deep;for(unsigned i=0;i<65;++i){LLSD next=LLSD::emptyArray();next.append(deep);deep=next;}
    LLSD wide=LLSD::emptyArray();for(unsigned i=0;i<65536;++i)wide.append(LLSD());
    LLSD uri(LLURI("https://example.invalid/"));
    for(const LLSD* value:{&deep,&wide,&uri}){size_t out=88;denyHeap=true;assert(!value->retainedBytes(SIZE_MAX,out)&&out==88);assert(llAdmissionPayloadBytes(*value)==LL_ADMISSION_BYTE_LIMIT+1);denyHeap=false;}
    denyHeap=true;assert(llAdmissionPayloadBytes(small)==basic);denyHeap=false;
    std::cout<<"real llcommon LLSD retained capacity PASS: COW, spare storage, atomic refusal, no allocation, graph limits\n";
}
