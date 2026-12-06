// A thread that runs one job at a time: start() hands it over, wait() returns when it is done.
#pragma once

#include "cores.h"

#include <condition_variable>
#include <functional>
#include <mutex>
#include <thread>

namespace vemu {

class Worker {
public:
    explicit Worker(std::function<void()> job) : job_(std::move(job)), thread_([this] { run(); }) {}
    ~Worker()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            quit_ = true;
        }
        wake_.notify_all();
        thread_.join();
    }
    void start()
    {
        {
            std::lock_guard<std::mutex> lock(mutex_);
            busy_ = true;
        }
        wake_.notify_all();
    }
    void wait()
    {
        std::unique_lock<std::mutex> lock(mutex_);
        wake_.wait(lock, [this] { return !busy_; });
    }
    std::thread::native_handle_type handle() { return thread_.native_handle(); }

private:
    std::function<void()> job_;
    std::mutex mutex_;
    std::condition_variable wake_;
    bool busy_ = false, quit_ = false;
    std::thread thread_;                    // last: starts when the rest exists

    void run()
    {
        useFastCores();
        std::unique_lock<std::mutex> lock(mutex_);
        while (true) {
            wake_.wait(lock, [this] { return busy_ || quit_; });
            if (quit_) return;
            lock.unlock();
            job_();
            lock.lock();
            busy_ = false;
            wake_.notify_all();
        }
    }
};

} // namespace vemu
