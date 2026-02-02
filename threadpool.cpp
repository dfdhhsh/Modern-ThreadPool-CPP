#include "ThreadPool.h"
#include <iostream>
#include <chrono>

const int TASK_MAX_THREADHOLD = 1024;
const int THREAD_MAX_THREADHOLD = 100;
const int THREAD_IDLE_TIME = 60; // seconds

ThreadPool::ThreadPool() :
    initThreadSize_(4),
    taskSize_(0),
    idleThreadSize_(0),
    currentThreadSize_(0),
    taskSizeThreadHold_(TASK_MAX_THREADHOLD),
    threadSizeThreadHold_(THREAD_MAX_THREADHOLD),
    poolMode_(PoolMode::MODE_FIXED),
    isPoolRunning_(false),
    threadIdCounter_(0)
{
}

ThreadPool::~ThreadPool()
{
    isPoolRunning_ = false;

    // 知识点：线程同步与优雅退出
    // 1. 获取锁，确保操作原子性
    std::unique_lock<std::mutex> lock(taskQueMtx_);
    
    // 2. 唤醒所有正在等待任务的线程
    // 它们醒来后会检查 isPoolRunning_ == false，然后自动退出
    notEmpty_.notify_all();
    
    // 3. 等待所有线程退出
    // 使用 lambda 谓词：当 currentThreadSize_ 降为 0 时，wait 返回。
    // 这比原来的 join() 更灵活，因为 detached 线程不能 join。
    exitCond_.wait(lock, [&]()->bool { return currentThreadSize_ == 0; });
}

void ThreadPool::setMode(PoolMode mode)
{
    if (checkRunningState())
        return;
    poolMode_ = mode;
}

void ThreadPool::setInitThreadSize(int size)
{
    if (checkRunningState())
        return;
    initThreadSize_ = size;
}

bool ThreadPool::checkRunningState() const
{
    return isPoolRunning_;
}

void ThreadPool::setTaskQueMaxThrHold(int threadHold)
{
    if (checkRunningState())
        return;
    taskSizeThreadHold_ = threadHold;
}

void ThreadPool::setThreadSizeHold(int threadHold)
{
    if (checkRunningState())
        return;
    if (poolMode_ == PoolMode::MODE_CACHED)
    {
        threadSizeThreadHold_ = threadHold;
    }
}

void ThreadPool::start(int initThreadSize)
{
    initThreadSize_ = initThreadSize;
    isPoolRunning_ = true;

    // 创建初始线程
    for (int i = 0; i < initThreadSize_; i++)
    {
        addNewThread();
    }
}

void ThreadPool::addNewThread() 
{
    int id = threadIdCounter_++;
    
    // 知识点：Detach 线程
    // 1. 创建 std::thread 对象 t，它立即开始执行 threadFunc。
    // 2. 调用 t.detach()，将 C++ 对象与底层 OS 线程分离。
    // 3. 分离后，t 对象析构时不会 terminate 程序。
    // 4. 底层线程在 threadFunc 返回时自动结束，OS 回收资源。
    // 5. 我们必须自己维护 currentThreadSize_，否则不知道什么时候线程都跑完了。
    std::thread t(&ThreadPool::threadFunc, this, id);
    t.detach();
    
    // 原子操作：增加当前线程计数
    currentThreadSize_++;
    idleThreadSize_++;
}

void ThreadPool::threadFunc(int threadId)
{
    auto lastTime = std::chrono::high_resolution_clock().now();

    for (;;)
    {
        Task task;
        {
            // 获取锁
            std::unique_lock<std::mutex> lock(taskQueMtx_);
            
            // 等待循环 (Wait Loop)
            // 必须在 while 中等待，防止虚假唤醒 (Spurious Wakeup)
            while (taskQueue_.empty())
            {
                // 如果线程池停止运行
                if (!isPoolRunning_)
                {
                    // 知识点：线程退出清理
                    // 1. 递减当前线程数
                    // 2. 通知主线程 (exitCond_)，可能主线程正在析构函数里等我们呢
                    currentThreadSize_--;
                    idleThreadSize_--;
                    exitCond_.notify_all();
                    return; // 线程函数返回，线程结束
                }

                // Cached 模式下的超时回收机制
                if (poolMode_ == PoolMode::MODE_CACHED)
                {
                    // 等待 1 秒
                    if (std::cv_status::timeout ==
                        notEmpty_.wait_for(lock, std::chrono::seconds(1)))
                    {
                        auto now = std::chrono::high_resolution_clock().now();
                        auto dur = std::chrono::duration_cast<std::chrono::seconds>(now - lastTime);
                        
                        // 如果空闲时间超过阈值，且当前线程数多于初始线程数
                        if (dur.count() >= THREAD_IDLE_TIME
                            && currentThreadSize_ > initThreadSize_)
                        {
                            // 回收当前线程
                            currentThreadSize_--;
                            idleThreadSize_--;
                            return;
                        }
                    }
                }
                else
                {
                    // Fixed 模式：一直等待直到有任务
                    notEmpty_.wait(lock);
                }
            }
            
            // 获取任务
            idleThreadSize_--;
            task = taskQueue_.front();
            taskQueue_.pop();
            taskSize_--;
            
            // 如果还有任务，继续通知其他空闲线程
            if (taskQueue_.size() > 0)
            {
                notEmpty_.notify_all();
            }
            
            // 队列不满，通知生产者可以继续提交
            notFull_.notify_all();
            
        } // 锁在这里释放 (lock 析构)，让出 CPU 给其他线程

        // 执行任务
        // 知识点：在锁外执行任务
        // 千万不要在持有锁的时候执行任务，否则会变成串行执行！
        if (task)
        {
            task(); // 执行 std::function
        }

        idleThreadSize_++;
        lastTime = std::chrono::high_resolution_clock().now();
    }
}
