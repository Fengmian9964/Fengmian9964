// Build: g++ -std=c++11 -Wall -Wextra -pedantic -pthread cpp-memory-security.cpp -o cpp-memory-security

#include <array>
#include <atomic>
#include <condition_variable>
#include <cstddef>
#include <iostream>
#include <memory>
#include <mutex>
#include <new>
#include <stdexcept>
#include <thread>
#include <type_traits>
#include <utility>

namespace {

struct Sample {
    explicit Sample(int number) : value(number) {
        if (number < 0) {
            throw std::invalid_argument("Sample values must be nonnegative");
        }
    }

    int value;
};

bool run_memory_basics() {
    int* number = new int(21);
    const int doubled = 2 * *number;
    delete number;

    // The buffer owns raw storage. Placement new begins Sample's lifetime.
    alignas(Sample) unsigned char storage[sizeof(Sample)];
    Sample* sample = ::new (static_cast<void*>(storage)) Sample(doubled);
    const bool correct = sample->value == 42;
    sample->~Sample();

    std::cout << "Sample size: " << sizeof(Sample)
              << ", alignment: " << alignof(Sample) << '\n';
    return correct;
}

bool run_producer_consumer() {
    std::mutex mutex;
    std::condition_variable changed;
    std::atomic<int> published(0);
    bool ready = false;
    int value = 0;
    const int count = 100;

    std::thread producer([&] {
        for (int next = 1; next <= count; ++next) {
            std::unique_lock<std::mutex> lock(mutex);
            changed.wait(lock, [&] { return !ready; });
            value = next;
            ready = true;
            published.fetch_add(1, std::memory_order_relaxed);
            lock.unlock();
            changed.notify_one();
        }
    });

    int sum = 0;
    for (int index = 0; index < count; ++index) {
        std::unique_lock<std::mutex> lock(mutex);
        changed.wait(lock, [&] { return ready; });
        sum += value;
        ready = false;
        lock.unlock();
        changed.notify_one();
    }
    producer.join();

    return sum == count * (count + 1) / 2 &&
           published.load(std::memory_order_relaxed) == count;
}

// A fixed-size pool with a LIFO free list. The pool must outlive its handles.
// A handle destroys its object before returning that slot to the free list.
template <typename T, std::size_t Capacity>
class MiniAlloc {
    static_assert(Capacity > 0, "A pool needs at least one slot");
    static_assert(std::is_nothrow_destructible<T>::value,
                  "Objects returned by a pool handle must not throw on destruction");

    struct Slot {
        alignas(T) unsigned char storage[sizeof(T)];
        std::size_t next;
    };

    struct ReturnSlot {
        MiniAlloc* pool;
        std::size_t index;

        void operator()(T* object) const noexcept {
            object->~T();
            pool->return_slot(index);
        }
    };

public:
    using Handle = std::unique_ptr<T, ReturnSlot>;

    MiniAlloc() : head_(0) {
        for (std::size_t index = 0; index < Capacity; ++index) {
            slots_[index].next = index + 1;
        }
    }

    MiniAlloc(const MiniAlloc&) = delete;
    MiniAlloc& operator=(const MiniAlloc&) = delete;

    template <typename... Args>
    Handle create(Args&&... args) {
        const std::size_t index = take_slot();
        try {
            void* storage = static_cast<void*>(slots_[index].storage);
            T* object = ::new (storage) T(std::forward<Args>(args)...);
            return Handle(object, ReturnSlot{this, index});
        } catch (...) {
            return_slot(index);
            throw;
        }
    }

private:
    std::size_t take_slot() {
        std::lock_guard<std::mutex> lock(mutex_);
        if (head_ == Capacity) {
            throw std::bad_alloc();
        }
        const std::size_t index = head_;
        head_ = slots_[index].next;
        return index;
    }

    void return_slot(std::size_t index) noexcept {
        std::lock_guard<std::mutex> lock(mutex_);
        slots_[index].next = head_;
        head_ = index;
    }

    std::array<Slot, Capacity> slots_;
    std::size_t head_;
    std::mutex mutex_;
};

bool check_slot_reuse() {
    MiniAlloc<Sample, 1> pool;

    try {
        pool.create(-1);
        return false;
    } catch (const std::invalid_argument&) {
        // Construction failed. The next call should still get a slot.
    }

    auto first = pool.create(10);
    if (first->value != 10) {
        return false;
    }

    try {
        pool.create(20);
        return false;
    } catch (const std::bad_alloc&) {
        // One live object occupies the only slot.
    }

    first.reset();
    auto second = pool.create(30);
    return second->value == 30;
}

bool check_concurrent_pool() {
    MiniAlloc<Sample, 2> pool;
    std::atomic<int> total(0);
    const int count = 1000;
    const auto allocate_samples = [&] {
        for (int value = 1; value <= count; ++value) {
            auto sample = pool.create(value);
            total.fetch_add(sample->value, std::memory_order_relaxed);
        }
    };

    std::thread worker(allocate_samples);
    allocate_samples();
    worker.join();

    return total.load(std::memory_order_relaxed) == count * (count + 1);
}

}  // namespace

int main() {
    if (!run_memory_basics() || !run_producer_consumer() ||
        !check_slot_reuse() || !check_concurrent_pool()) {
        std::cerr << "A memory or concurrency exercise failed\n";
        return 1;
    }

    std::cout << "Memory, producer-consumer, and MiniAlloc exercises passed\n";
    return 0;
}
