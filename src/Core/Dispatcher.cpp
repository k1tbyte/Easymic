#include "Dispatcher.hpp"

#include <atomic>
#include <condition_variable>
#include <deque>
#include <exception>
#include <memory>
#include <mutex>
#include <thread>

#include "definitions.h"

namespace Dispatcher {

namespace {

    std::thread _worker;
    std::mutex _mutex;
    std::condition_variable _cv;
    std::deque<std::function<void()>> _queue;
    bool _stop = false;

    /// Actions are user code: an exception must not reach the worker's root (terminate) or a window procedure.
    void _run(const std::function<void()>& action) {
        try {
            action();
        } catch (const std::exception& e) {
            LOG_ERROR("Dispatcher: action threw: %s", e.what());
        } catch (...) {
            LOG_ERROR("Dispatcher: action threw an unknown exception");
        }
    }

    void _loop() {
        std::unique_lock lock(_mutex);
        while (true) {
            _cv.wait(lock, [] { return _stop || !_queue.empty(); });
            if (_stop) {
                return;
            }
            auto action = std::move(_queue.front());
            _queue.pop_front();
            lock.unlock();
            _run(action);
            lock.lock();
        }
    }

    /// Module threads start before the frame binds it.
    std::atomic<HWND> _uiTarget = nullptr;

} // anonymous namespace

bool Start() {
    if (_worker.joinable()) {
        return false;
    }

    {
        // A hook can post between Stop and its stage going quiet; that press is stale
        std::lock_guard lock(_mutex);
        _stop = false;
        _queue.clear();
    }
    _worker = std::thread(_loop);
    return true;
}

void Stop() {
    {
        std::lock_guard lock(_mutex);
        _stop = true;
        _queue.clear();
    }
    _cv.notify_one();

    if (_worker.joinable()) {
        _worker.join();
    }
}

void Post(std::function<void()> action) {
    if (!action) {
        return;
    }
    {
        std::lock_guard lock(_mutex);
        _queue.push_back(std::move(action));
    }
    _cv.notify_one();
}

void BindUi(const HWND target) {
    _uiTarget = target;
}

bool PostUi(const UINT message, const WPARAM wParam, const LPARAM lParam) {
    const HWND target = _uiTarget;
    return target && PostMessageW(target, message, wParam, lParam);
}

void ToUi(std::function<void()> action) {
    if (!action) {
        return;
    }

    // RunPosted owns the heap copy once posted; a failed post frees it here
    auto* posted = new std::function<void()>(std::move(action));
    if (!PostUi(WM_DISPATCH_RUN, 0, reinterpret_cast<LPARAM>(posted))) {
        delete posted;
    }
}

void RunPosted(const LPARAM lParam) {
    const std::unique_ptr<std::function<void()>> posted(
        reinterpret_cast<std::function<void()>*>(lParam));
    if (posted && *posted) {
        _run(*posted);
    }
}

}
