#ifndef THREADPOOL_H
#define THREADPOOL_H

#include <vector>
#include <queue>
#include <memory>
#include <atomic>
#include <mutex>
#include <condition_variable>
#include <functional>
#include <unordered_map>
#include <thread>
#include <future>
#include <iostream>

// Pool modes
enum class PoolMode {
    MODE_FIXED,  // 固定数量线程模式
    MODE_CACHED  // 动态增长线程模式
};

/**
 * @brief 现代 C++ 线程池实现
 * 
 * 核心改进点：
 * 1. 移除自定义 Task 类，使用 std::function 和 std::bind，支持任意可调用对象。
 * 2. 移除自定义 Result 类，使用 std::future 和 std::packaged_task 获取异步结果。
 * 3. 移除 threads_ 容器，采用 detach + 原子计数器管理线程生命周期，简化逻辑。
 */
class ThreadPool {
public:
    ThreadPool();
    ~ThreadPool();

    // Configuration methods
    void setMode(PoolMode mode);
    void setInitThreadSize(int size);
    void setTaskQueMaxThrHold(int threadHold);
    void setThreadSizeHold(int threadHold);
    
    // Start the pool
    void start(int initThreadSize = 4);

    /**
     * @brief 提交任务的模板方法
     * 
     * @tparam Func 任务函数类型
     * @tparam Args 参数包类型
     * @param func 任务函数
     * @param args 任务参数
     * @return std::future<ReturnType> 异步结果句柄
     * 
     * 知识点讲解：
     * 1. **变参模板 (Variadic Templates)**: template<typename... Args> 允许接收任意数量的参数。
     * 2. **完美转发 (Perfect Forwarding)**: std::forward<Args>(args)... 保持参数的左值/右值属性，
     *    避免不必要的拷贝，这是现代 C++ 高性能编程的关键。
     * 3. **类型推导 (Type Deduction)**: std::result_of<Func(Args...)>::type 用于在编译期推导函数返回值类型。
     */
    template<typename Func, typename... Args>
    auto submitTask(Func&& func, Args&&... args) -> std::future<typename std::result_of<Func(Args...)>::type> {
        using ReturnType = typename std::result_of<Func(Args...)>::type;

        // 知识点：std::packaged_task
        // 它将一个可调用对象（函数、lambda等）包装起来，以便可以异步获取其结果。
        // 它的结果存储在关联的 std::future 中。
        auto task = std::make_shared<std::packaged_task<ReturnType()>>(
            std::bind(std::forward<Func>(func), std::forward<Args>(args)...)
        );

        // 获取 future，用户稍后可以通过它获取结果
        std::future<ReturnType> result = task->get_future();

        // 获取锁，准备放入任务队列
        // 知识点：std::unique_lock 是 RAII 风格的锁，作用域结束自动解锁，异常安全。
        std::unique_lock<std::mutex> lock(taskQueMtx_);

        // 等待队列不满 (最长等待 1s)
        if (!notFull_.wait_for(lock, std::chrono::seconds(1),
            [&]()->bool { return taskQueue_.size() < (size_t)taskSizeThreadHold_; })) {
            std::cerr << "Task queue is full, submit task failed." << std::endl;
            return std::future<ReturnType>(); 
        }

        // 将任务放入队列
        // 知识点：Type Erasure (类型擦除)
        // taskQueue_ 存储的是 std::function<void()>。
        // 我们用一个 lambda 表达式 [task](){ (*task)(); } 包装了具体的 packaged_task。
        // 这样，无论用户提交什么返回值的任务，在队列里统一变成了 void() 类型。
        taskQueue_.emplace([task]() { (*task)(); });
        taskSize_++;

        // 通知一个等待的线程
        notEmpty_.notify_all();

        // Cached 模式下的动态扩容逻辑
        if (poolMode_ == PoolMode::MODE_CACHED
            && taskSize_ > idleThreadSize_
            && currentThreadSize_ < threadSizeThreadHold_) {
            addNewThread();
        }

        return result;
    }

    ThreadPool(const ThreadPool&) = delete;
    ThreadPool& operator=(const ThreadPool&) = delete;

private:
    void threadFunc(int threadId);
    bool checkRunningState() const;
    void addNewThread(); 

private:
    // 知识点：为什么不需要 std::map<int, std::thread> threads_？
    // 1. 在 Detached 模型下，std::thread 对象一旦调用 .detach()，就与底层的执行线程分离了。
    //    std::thread 对象本身失去了对线程的控制权，它的生命周期结束（析构）不会影响后台运行的线程。
    // 2. 既然我们不需要在主线程中 join() 这些线程（因为它们是 detached 的），
    //    那么保存这些 std::thread 对象就失去了主要意义。
    // 3. 我们只需要通过 std::atomic 变量 currentThreadSize_ 来追踪当前有多少线程在运行，
    //    以便在析构时正确等待它们全部退出。
    // std::unordered_map<int, std::unique_ptr<std::thread>> threads_; // 已移除
    
    int initThreadSize_;
    int threadSizeThreadHold_;
    
    std::atomic_int idleThreadSize_;
    std::atomic_int currentThreadSize_;
    
    // 任务队列，存储类型擦除后的 void 函数
    using Task = std::function<void()>;
    std::queue<Task> taskQueue_;
    
    std::atomic_int taskSize_;
    int taskSizeThreadHold_;

    mutable std::mutex taskQueMtx_; // 保护任务队列和相关变量的互斥锁
    std::condition_variable notFull_; // 任务队列不满条件
    std::condition_variable notEmpty_; // 任务队列不空条件
    std::condition_variable exitCond_; // 等待所有线程退出的条件变量

    PoolMode poolMode_;
    std::atomic_bool isPoolRunning_;
    
    std::atomic_int threadIdCounter_;
};

#endif
