// Build: g++ -std=c++11 -Wall -Wextra -pedantic -pthread cpp-memory-security.cpp -o cpp-memory-security

#include <atomic>
#include <condition_variable>
#include <iostream>
#include <mutex>
#include <new>
#include <thread>

namespace {

struct Sample {
    explicit Sample(int number) : value(number) {}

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

struct Mailbox {
    std::mutex mutex;
    std::condition_variable changed;
    bool ready = false;
    int value = 0;
};

void publish_values(Mailbox* mailbox, int count) {
    for (int next = 1; next <= count; ++next) {
        std::unique_lock<std::mutex> lock(mailbox->mutex);
        while (mailbox->ready) {
            mailbox->changed.wait(lock);
        }
        mailbox->value = next;
        mailbox->ready = true;
        lock.unlock();
        mailbox->changed.notify_one();
    }
}

bool run_producer_consumer() {
    Mailbox mailbox;
    const int count = 100;
    std::thread producer(publish_values, &mailbox, count);
    int sum = 0;
    for (int index = 0; index < count; ++index) {
        std::unique_lock<std::mutex> lock(mailbox.mutex);
        while (!mailbox.ready) {
            mailbox.changed.wait(lock);
        }
        sum += mailbox.value;
        mailbox.ready = false;
        lock.unlock();
        mailbox.changed.notify_one();
    }
    producer.join();

    return sum == count * (count + 1) / 2;
}

// This two-slot pool stores Sample objects. Release each object after use.
class MiniAlloc {
    static const int capacity = 2;

    struct Block {
        alignas(Sample) unsigned char storage[sizeof(Sample)];
        Block* next;
        Sample* object;
    };

public:
    MiniAlloc() : free_list_(nullptr) {
        for (int index = 0; index < capacity; ++index) {
            blocks_[index].object = nullptr;
            blocks_[index].next = free_list_;
            free_list_ = &blocks_[index];
        }
    }

    ~MiniAlloc() {
        for (int index = 0; index < capacity; ++index) {
            if (blocks_[index].object != nullptr) {
                blocks_[index].object->~Sample();
            }
        }
    }

    Sample* allocate(int value) {
        std::lock_guard<std::mutex> lock(mutex_);
        if (free_list_ == nullptr) {
            return nullptr;
        }

        // Pop the first empty block and construct an object in its storage.
        Block* block = free_list_;
        free_list_ = block->next;
        block->object = ::new (static_cast<void*>(block->storage)) Sample(value);
        return block->object;
    }

    bool release(Sample* sample) {
        if (sample == nullptr) {
            return false;
        }

        std::lock_guard<std::mutex> lock(mutex_);
        for (int index = 0; index < capacity; ++index) {
            Block& block = blocks_[index];
            if (block.object == sample) {
                block.object->~Sample();
                block.object = nullptr;

                // Link to the old head before making this block the new head.
                block.next = free_list_;
                free_list_ = &block;
                return true;
            }
        }
        return false;
    }

private:
    Block blocks_[capacity];
    Block* free_list_;
    std::mutex mutex_;
};

bool check_slot_reuse() {
    MiniAlloc pool;
    Sample* first = pool.allocate(10);
    Sample* second = pool.allocate(20);
    if (first == nullptr || second == nullptr || pool.allocate(30) != nullptr) {
        return false;
    }

    const void* first_storage = first;
    if (!pool.release(first)) {
        return false;
    }

    Sample* reused = pool.allocate(30);
    return reused != nullptr && reused == first_storage && reused->value == 30 &&
           pool.allocate(40) == nullptr &&
           pool.release(reused) && pool.release(second);
}

void allocate_samples(MiniAlloc* pool, std::atomic<int>* total, int count) {
    for (int value = 1; value <= count; ++value) {
        Sample* sample = pool->allocate(value);
        if (sample == nullptr) {
            return;
        }
        const int contribution = sample->value;
        if (!pool->release(sample)) {
            return;
        }
        total->fetch_add(contribution);
    }
}

bool check_concurrent_pool() {
    MiniAlloc pool;
    std::atomic<int> total(0);
    const int count = 1000;
    std::thread worker(allocate_samples, &pool, &total, count);
    allocate_samples(&pool, &total, count);
    worker.join();

    return total.load() == count * (count + 1);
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
