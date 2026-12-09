#include "batto/linux/loop.h"

#include <systemd/sd-bus.h>
#include <systemd/sd-event.h>
#include <sys/epoll.h>
#include <sys/eventfd.h>
#include <time.h>
#include <unistd.h>

#include <stdexcept>
#include <utility>

namespace batto::lx {
namespace {

constexpr uint64_t kMicrosPerMilli = 1000;
constexpr uint64_t kWakeCount = 1;

uint64_t ToMicros(std::chrono::milliseconds period) {
    return static_cast<uint64_t>(period.count()) * kMicrosPerMilli;
}

// Hands the bus to the loop. On failure the bus is released and nullptr is returned.
sd_bus* AttachToLoop(sd_bus* bus, EventLoop& loop) {
    if (sd_bus_attach_event(bus, loop.Raw(), SD_EVENT_PRIORITY_NORMAL) < 0) {
        sd_bus_unref(bus);
        return nullptr;
    }
    return bus;
}

}  // namespace

EventLoop::EventLoop() {
    if (sd_event_new(&event_) < 0) throw std::runtime_error("sd_event_new failed");

    wakeFd_ = eventfd(0, EFD_CLOEXEC | EFD_NONBLOCK);
    if (wakeFd_ < 0) throw std::runtime_error("eventfd failed");

    if (sd_event_add_io(event_, &wakeSource_, wakeFd_, EPOLLIN, OnWake, this) < 0) {
        throw std::runtime_error("sd_event_add_io failed");
    }
}

EventLoop::~EventLoop() {
    sd_event_source_unref(timer_);  // NULL-safe
    sd_event_source_unref(wakeSource_);
    sd_event_unref(event_);
    if (wakeFd_ >= 0) close(wakeFd_);
}

void EventLoop::Post(std::function<void()> fn) {
    {
        std::lock_guard lock(mutex_);
        queue_.push_back(std::move(fn));
    }
    uint64_t one = kWakeCount;
    [[maybe_unused]] ssize_t written = write(wakeFd_, &one, sizeof one);  // a full counter still wakes the loop
}

int EventLoop::Run() {
    return sd_event_loop(event_);
}

void EventLoop::Quit(int code) {
    sd_event_exit(event_, code);
}

void EventLoop::SetRepeating(std::chrono::milliseconds period, std::function<void()> fn) {
    period_ = period;
    repeating_ = std::move(fn);
    const uint64_t micros = ToMicros(period);

    if (timer_) {
        sd_event_source_set_time_relative(timer_, micros);
        sd_event_source_set_enabled(timer_, SD_EVENT_ON);
        return;
    }
    if (sd_event_add_time_relative(event_, &timer_, CLOCK_MONOTONIC, micros, 0, OnTimer, this) < 0) {
        throw std::runtime_error("sd_event_add_time_relative failed");
    }
    sd_event_source_set_enabled(timer_, SD_EVENT_ON);
}

namespace {

int OnceFired(sd_event_source* /*source*/, uint64_t /*usec*/, void* userdata) {
    (*static_cast<std::function<void()>*>(userdata))();
    return 0;
}

void FreeOnce(void* userdata) {
    delete static_cast<std::function<void()>*>(userdata);
}

}  // namespace

void EventLoop::ScheduleOnce(std::chrono::milliseconds delay, std::function<void()> fn) {
    auto* holder = new std::function<void()>(std::move(fn));
    sd_event_source* source = nullptr;
    if (sd_event_add_time_relative(event_, &source, CLOCK_MONOTONIC, ToMicros(delay), 0, OnceFired, holder) < 0) {
        delete holder;
        throw std::runtime_error("sd_event_add_time_relative failed");
    }
    sd_event_source_set_destroy_callback(source, FreeOnce);
    // The loop owns a floating source: it is freed once it has fired (a one-shot timer disables itself).
    sd_event_source_set_floating(source, 1);
}

int EventLoop::OnWake(sd_event_source* /*source*/, int fd, uint32_t /*revents*/, void* userdata) {
    uint64_t counter = 0;
    [[maybe_unused]] ssize_t read_bytes = read(fd, &counter, sizeof counter);  // reset the counter
    static_cast<EventLoop*>(userdata)->DrainQueue();
    return 0;
}

int EventLoop::OnTimer(sd_event_source* source, uint64_t /*usec*/, void* userdata) {
    auto* self = static_cast<EventLoop*>(userdata);
    // Time sources fire once; set the next deadline and re-enable before running the callback.
    sd_event_source_set_time_relative(source, ToMicros(self->period_));
    sd_event_source_set_enabled(source, SD_EVENT_ON);

    auto callback = self->repeating_;  // copy: the callback may replace it
    if (callback) callback();
    return 0;
}

void EventLoop::DrainQueue() {
    std::deque<std::function<void()>> batch;
    {
        std::lock_guard lock(mutex_);
        batch.swap(queue_);
    }
    for (auto& fn : batch) fn();
}

std::unique_ptr<Bus> Bus::OpenSystem(EventLoop& loop) {
    sd_bus* bus = nullptr;
    if (sd_bus_open_system(&bus) < 0) return nullptr;
    sd_bus* attached = AttachToLoop(bus, loop);
    return attached ? std::unique_ptr<Bus>(new Bus(attached)) : nullptr;
}

std::unique_ptr<Bus> Bus::OpenUser(EventLoop& loop) {
    sd_bus* bus = nullptr;
    if (sd_bus_open_user(&bus) < 0) return nullptr;
    sd_bus* attached = AttachToLoop(bus, loop);
    return attached ? std::unique_ptr<Bus>(new Bus(attached)) : nullptr;
}

Bus::~Bus() {
    if (bus_) sd_bus_flush_close_unref(bus_);
}

}  // namespace batto::lx
