# 线程工作函数 `threadFunc` 逻辑详解

`threadFunc` 是线程池中每个工作线程（Worker Thread）的**主循环**。你可以把它想象成一个工人的**工作手册**。这个工人一旦上岗（线程启动），就一直照着这个手册干活，直到下班。

该函数主要分为三个阶段：**抢任务（Consumer）**、**等任务（Wait & Recycle）**、**干活（Execute）**。

## 1. 核心流程图 (Flowchart)

```mermaid
graph TD
    A[Start Thread] --> B[Wait Loop (持有锁)]
    B --> C{检查停止信号 isPoolRunning_?}
    C -- No (停止) --> D[退出清理: currentThreadSize--]
    D --> E[Notify exitCond_]
    E --> F[Return (线程结束)]
    
    C -- Yes (运行中) --> G{检查队列是否为空?}
    G -- Not Empty (有任务) --> H[取任务: task = queue.front()]
    H --> I[Notify notFull_ & Unlock]
    I --> J[执行任务: task()]
    J --> B
    
    G -- Empty (没任务) --> K{检查模式: Cached?}
    K -- No (Fixed) --> L[wait(lock) 无限等待]
    L --> B
    
    K -- Yes (Cached) --> M[wait_for(1s) 超时等待]
    M --> N{超时了?}
    N -- No (被唤醒) --> B
    N -- Yes (超时) --> O{空闲时间 > 60s 且 线程数 > Init?}
    O -- Yes (裁员) --> D
    O -- No (继续等) --> B
```

## 2. 关键代码分段解析

### 第一阶段：获取锁与等待 (Wait Loop)

```cpp
std::unique_lock<std::mutex> lock(taskQueMtx_);
while (taskQueue_.empty()) { ... }
```
*   **为什么要在 while 里等？**
    为了防止**虚假唤醒 (Spurious Wakeup)**。即使没有人通知，`wait` 也有可能偶尔返回。所以醒来后必须再次检查 `empty()`，确保真的有任务。

### 第二阶段：检查停止信号 (Shutdown Check)

```cpp
if (!isPoolRunning_) {
    currentThreadSize_--; 
    exitCond_.notify_all();
    return; 
}
```
*   如果老板说“下班了”（`isPoolRunning_ == false`），工人就得收拾东西走人。
*   走之前必须**注销户口**（`currentThreadSize_--`），并通知老板（`exitCond_`），否则老板（析构函数）会一直等在门口不敢关门。

### 第三阶段：动态回收 (Cached Mode Only)

```cpp
if (poolMode_ == PoolMode::MODE_CACHED) {
    if (std::cv_status::timeout == notEmpty_.wait_for(...)) {
        // ... 计算空闲时间 ...
        if (dur.count() >= 60 && currentThreadSize_ > initThreadSize_) {
            return; // 裁员
        }
    }
}
```
*   如果是 Cached 模式，工人不能死等。
*   他每等 1 秒钟就看一眼表。如果发现自己闲了超过 60 秒，而且现在的工人数量比最初定的要多，他就**主动辞职**（`return`），帮公司省钱（释放资源）。

### 第四阶段：取任务 (Fetch Task)

```cpp
task = taskQueue_.front();
taskQueue_.pop();
if (taskQueue_.size() > 0) notEmpty_.notify_all(); // 叫醒其他兄弟
notFull_.notify_all(); // 告诉生产者可以发货了
```
*   取走任务后，通知其他消费者（防止大家都在睡），也通知生产者（队列有空位了）。

### 第五阶段：执行任务 (Execute)

```cpp
} // 锁在这里自动释放！

if (task) {
    task(); // 干活
}
```
*   **最关键的一点**：**必须在锁外执行任务！**
*   如果你拿着锁执行任务，别的线程就进不来抢任务了，多线程瞬间变成单线程（串行），性能极其低下。
