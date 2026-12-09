#pragma once
#include <chrono>
#include <cstdint>
#include <deque>
#include <functional>
#include <memory>
#include <mutex>

// Opaque systemd handles (sd-event.h and sd-bus.h declare these same tags).
struct sd_event;
struct sd_event_source;
struct sd_bus;

namespace batto::lx {

// Single-threaded event loop on sd-event. Everything that touches the core runs on the thread that calls Run().
// Post() may be called from any thread; it queues the function and wakes the loop.
// Quit() must be called on the loop thread (for example from a Post'ed function).
class EventLoop {
public:
    EventLoop();
    ~EventLoop();
    EventLoop(const EventLoop&) = delete;
    EventLoop& operator=(const EventLoop&) = delete;

    void Post(std::function<void()> fn);

    // Blocks until Quit(); returns the code given to Quit().
    int Run();
    void Quit(int code = 0);

    // Calls fn every `period` on the loop thread. A second call replaces the first. Do not call it from inside fn.
    void SetRepeating(std::chrono::milliseconds period, std::function<void()> fn);

    // Calls fn once, `delay` from now, on the loop thread. Pending calls are dropped when the loop is destroyed.
    void ScheduleOnce(std::chrono::milliseconds delay, std::function<void()> fn);

    sd_event* Raw() const { return event_; }

private:
    static int OnWake(sd_event_source* source, int fd, uint32_t revents, void* userdata);
    static int OnTimer(sd_event_source* source, uint64_t usec, void* userdata);
    void DrainQueue();

    sd_event* event_ = nullptr;
    int wakeFd_ = -1;
    sd_event_source* wakeSource_ = nullptr;
    sd_event_source* timer_ = nullptr;
    std::chrono::milliseconds period_{0};
    std::function<void()> repeating_;

    std::mutex mutex_;
    std::deque<std::function<void()>> queue_;
};

// A D-Bus connection attached to an EventLoop. The loop must outlive the bus.
class Bus {
public:
    // nullptr when the bus cannot be reached (no system or session bus).
    static std::unique_ptr<Bus> OpenSystem(EventLoop& loop);
    static std::unique_ptr<Bus> OpenUser(EventLoop& loop);

    ~Bus();
    Bus(const Bus&) = delete;
    Bus& operator=(const Bus&) = delete;

    sd_bus* Raw() const { return bus_; }

private:
    explicit Bus(sd_bus* bus) : bus_(bus) {}
    sd_bus* bus_;
};

}  // namespace batto::lx
