#include <chrono>
#include <thread>

#include "batto/linux/loop.h"
#include "check.h"

using namespace batto::lx;

namespace {

void TestPostFromWorkerRunsOnLoopThread() {
    EventLoop loop;
    std::thread::id runThread = std::this_thread::get_id();
    std::thread::id postedOn;
    int code = -1;

    std::thread worker([&] {
        loop.Post([&] {
            postedOn = std::this_thread::get_id();
            loop.Quit(7);
        });
    });
    worker.join();

    code = loop.Run();
    CHECK(code == 7);
    CHECK(postedOn == runThread);
}

void TestRepeatingTimer() {
    EventLoop loop;
    int count = 0;
    loop.SetRepeating(std::chrono::milliseconds(5), [&] {
        if (++count == 3) loop.Quit(0);
    });
    loop.Run();
    CHECK(count == 3);
}

void TestRepeatingReplacesPrevious() {
    EventLoop loop;
    int first = 0;
    int second = 0;
    loop.SetRepeating(std::chrono::milliseconds(5), [&] { ++first; });
    loop.SetRepeating(std::chrono::milliseconds(5), [&] {
        if (++second == 2) loop.Quit(0);
    });
    loop.Run();
    CHECK(first == 0);
    CHECK(second == 2);
}

}  // namespace

void RunLoopTests() {
    TestPostFromWorkerRunsOnLoopThread();
    TestRepeatingTimer();
    TestRepeatingReplacesPrevious();
}
