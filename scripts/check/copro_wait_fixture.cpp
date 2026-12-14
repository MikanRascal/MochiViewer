// Real configured Boost intrusive fiber wait, no networking or viewer execution.
#include <boost/fiber/all.hpp>
#include <cassert>
#include <cstdlib>
#include <iostream>
#include <new>
static bool denyHeap=false;
void*operator new(size_t n){if(denyHeap)throw std::bad_alloc();if(void*p=std::malloc(n?n:1))return p;throw std::bad_alloc();}
void operator delete(void*p)noexcept{std::free(p);}void operator delete(void*p,size_t)noexcept{std::free(p);}
int main()
{
    boost::fibers::mutex mutex;
    boost::fibers::condition_variable condition;
    bool waiting=false,closed=false,released=false;
    boost::fibers::fiber worker(boost::fibers::launch::dispatch,[&]
    {
        std::unique_lock<boost::fibers::mutex> lock(mutex);
        waiting=true;
        denyHeap=true;
        condition.wait(lock,[&]{return closed;});
        released=true;
    });
    assert(waiting&&!released&&denyHeap);
    closed=true;condition.notify_all();worker.join();
    assert(released&&denyHeap);denyHeap=false;
    std::cout<<"real Boost fiber pause/shutdown wait with heap disabled PASS\n";
}
