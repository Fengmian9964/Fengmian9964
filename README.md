# 你好，我是 Fengmian9964 👋

我在学习 C++ 底层内存管理与并发，关注内存分配、对象生命周期和共享资源中的安全问题。

## MiniAlloc · v0.1.1

用 C++11 实现一个可容纳两个 `Sample` 对象的内存池，练习空闲链表、对象生命周期和线程同步。

[查看源码](cpp-memory-security.cpp) · [v0.1.1 发布与下载](https://github.com/Fengmian9964/Fengmian9964/releases/tag/v0.1.1)

```mermaid
flowchart LR
    Take["从 Free List 取槽位"] --> Construct["原位构造"]
    Construct --> Use["使用对象"]
    Use --> Destroy["显式析构"]
    Destroy --> Return["归还槽位"]
    Take -- 无空槽位 --> Empty["返回 nullptr"]
```

`allocate()` 从链表头取出一个槽位，用 Placement New 构造对象。使用完调用 `release()`，它会先析构对象，再把空闲槽位插回链表头。`std::mutex` 保护取出和归还操作。

### 快速运行

使用 GCC 或 Clang，在仓库目录执行：

```bash
c++ -std=c++11 -Wall -Wextra -pedantic -pthread cpp-memory-security.cpp -o cpp-memory-security
./cpp-memory-security
```

使用 Windows 的 x64 Native Tools Command Prompt for VS：

```bat
cl /nologo /EHsc /W4 /std:c++14 cpp-memory-security.cpp
cpp-memory-security.exe
```

自测通过时，程序以状态码 `0` 退出，最后一行为：

```text
Memory, producer-consumer, and MiniAlloc exercises passed
```

### 已验证的行为

- 两个槽位用完后，下一次分配返回 `nullptr`。释放一个对象后，下一次分配复用同一个槽位。
- 在满足 `alignas` 要求的存储中原位构造对象，读取对象值后显式析构。
- 条件变量协调生产者与消费者，两条线程可以并发使用同一个对象池。

本版使用 Clang 做了 C++11 语法检查，并在 Windows x64 上使用 MSVC 编译和运行自测。

## 学习概览

![C++ 学习概览。三组实践涵盖分配与回收、对象生命周期、并发与通信。示例演示槽位复用、显式析构、生产者—消费者同步和双线程分配。](assets/cpp-learning-overview.png)

| 主题 | 实践内容 |
| --- | --- |
| 内存分配与回收 | `new`、`delete`，以及 Free List 的初始化、头插和头删。 |
| 对象生命周期与内存对齐 | Placement New、显式析构，以及 `sizeof`、`alignof` 和 `alignas`。 |
| 并发与线程通信 | `std::thread`、`join`、互斥锁与 RAII、条件变量、生产者—消费者和原子操作。 |
| 线程安全内存池 | 用 `std::mutex` 保护 Free List 的访问与更新。 |

## 内存安全学习方向

- **分配与回收** · 重复释放、释放后使用、越界访问，以及内存复用时的数据残留。
- **生命周期与并发** · 对象过早销毁、遗漏析构、资源泄漏、数据竞争和死锁。
- **后续验证** · GDB 调试、AddressSanitizer 和 ThreadSanitizer 检查、回归测试、压力测试与性能评估。

## 后续研究方向

- **MemSecLab** · 以内存管理和内存安全为主线，围绕 `MiniAlloc` 扩展并发同步、共享资源管理、隔离实验和性能评估。
- **操作系统与 LLM 推理** · 从操作系统资源隔离延伸到 KV Cache 的块分配与回收、前缀缓存共享、缓存生命周期，以及跨请求和跨租户的数据隔离。
