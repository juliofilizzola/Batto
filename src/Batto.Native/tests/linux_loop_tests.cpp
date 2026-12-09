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

void TestScheduleOnceFiresOnce() {
    EventLoop loop;
    int count = 0;
    loop.ScheduleOnce(std::chrono::milliseconds(5), [&] { ++count; });
    loop.SetRepeating(std::chrono::milliseconds(40), [&loop] { loop.Quit(0); });
    loop.Run();
    CHECK(count == 1);
}

void TestScheduleOnceAfterQuitIsSafe() {
    EventLoop loop;
    int count = 0;
    loop.ScheduleOnce(std::chrono::milliseconds(1000), [&] { ++count; });
    loop.SetRepeating(std::chrono::milliseconds(5), [&loop] { loop.Quit(0); });
    loop.Run();
    CHECK(count == 0);  // the loop quit first; the pending callback never runs
}

}  // namespace

void RunLoopTests() {
    TestScheduleOnceFiresOnce();
    TestScheduleOnceAfterQuitIsSafe();
    TestPostFromWorkerRunsOnLoopThread();
    TestRepeatingTimer();
    TestRepeatingReplacesPrevious();
}
