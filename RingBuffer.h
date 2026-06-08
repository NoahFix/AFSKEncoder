//
// Created by NoahFix on 2026/5/20.
//

#ifndef GOERTZEL_RINGBUFFER_H
#define GOERTZEL_RINGBUFFER_H

#include <thread>

template<typename T, int n>
class RingBuffer {
public:
    // 对于一个变量，修改者必须在宣布修改之前完成修改（release），读取者必须在确认可读之后进行读取（acquire）
    bool push(T a) {
        auto writeAt = (tail.load() + 1) % n;
        if (writeAt == head.load(std::memory_order::acquire))
            return false;

        // 在CPU看来，arr是一个本地的变量，所以CPU会尝试把这条赋值语句移动到if之前，如果if失败了，CPU直接恢复之前的状态就可以挽回，
        // 但是实际上arr是类似网络的共享变量，一旦向网络发送数据，就像泼出去的水，不可挽回了，所以必须禁止CPU重排，在if中head.acquire
        arr[writeAt] = a;
        // 防止索引更新了，但是数据还没真正写入。这会出现消费者看到索引处已经有可用数据，但是实际上可用数据还没写入
        // release保证writeAt写入在store之前发生
        tail.store(writeAt, std::memory_order::release);
        return true;
    }

    bool pop(T &a) {
        auto h = head.load();
        if (h == tail.load(std::memory_order::acquire)) {
            return false;
        }

        a = arr[h];
        // head的更新说明readAt处已经被废弃，必须在读取readAt处之后标记废弃！
        // release保证a的写入在store之前发生
        head.store((h + 1) % n, std::memory_order::release);

        return true;
    }
private:
    alignas(64) std::atomic<size_t> head{0};
    alignas(64) std::atomic<size_t> tail{0};
    T arr[n];
};

#endif //GOERTZEL_RINGBUFFER_H
