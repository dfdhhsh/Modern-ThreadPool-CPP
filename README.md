# Modern C++ ThreadPool

A high-performance, easy-to-use thread pool implementation based on modern C++11/14/17 standards.

[![C++ Standard](https://img.shields.io/badge/C%2B%2B-17-blue.svg)](https://en.wikipedia.org/wiki/C%2B%2B17)
[![License](https://img.shields.io/badge/license-MIT-green.svg)](LICENSE)

## ? Features

*   **Modern C++ API**: Utilizes `std::future`, `std::packaged_task`, and variadic templates for a clean and type-safe interface.
*   **Header-Only Friendly**: Core logic is encapsulated in easy-to-integrate source files.
*   **Dynamic Thread Management**:
    *   **Fixed Mode**: Maintains a constant number of threads.
    *   **Cached Mode**: Dynamically scales threads based on load, with automatic recycling of idle threads.
*   **Easy Task Submission**: Supports functions, lambdas, functors, and arguments binding via `submitTask`.
*   **Graceful Shutdown**: Ensures all tasks are completed and threads are safely joined/detached upon destruction.

## ? Getting Started

### Prerequisites

*   A C++ compiler supporting C++11 or later (C++17 recommended for best experience).
    *   MSVC 2019+
    *   GCC 7+
    *   Clang 5+

### Installation

Clone the repository to your local machine:

```bash
git clone https://github.com/dfdhhsh/Modern-ThreadPool-CPP.git
```

Include `threadpool.h` in your project.

### Usage Example

```cpp
#include <iostream>
#include "threadpool.h"

int main() {
    // 1. Create ThreadPool
    ThreadPool pool;
    
    // 2. Set Mode (Optional, default is FIXED)
    // Cached mode allows the pool to grow dynamically
    pool.setMode(PoolMode::MODE_CACHED);
    
    // 3. Start the pool with initial threads
    pool.start(4);

    // 4. Submit Tasks
    // You can submit lambdas directly
    auto future1 = pool.submitTask([](int a, int b) {
        return a + b;
    }, 10, 20);

    // You can also submit normal functions
    auto future2 = pool.submitTask(sum_range, 1, 100);

    // 5. Get Results
    std::cout << "Result 1: " << future1.get() << std::endl;
    std::cout << "Result 2: " << future2.get() << std::endl;

    return 0;
}
```

## ? Documentation

For detailed implementation details and design choices, please refer to the documentation in this repository:

*   [**Improvement Report**](ImprovementReport.md): Detailed analysis of the refactoring from legacy C++ to modern C++.
*   [**C++ Core Concepts**](CppConcepts.md): Explanation of Universal References, `std::future`, and templates.
*   [**Task Packaging Logic**](TaskPackagingExplanation.md): How `std::bind` and `std::packaged_task` work together.
*   [**Thread Lifecycle**](ThreadDetachExplanation.md): Understanding Detach vs Join models.
*   [**Worker Logic**](ThreadFuncLogic.md): Flowchart of the worker thread execution loop.

## ?? Build & Test

This project uses standard C++ files. You can compile the test example using:

```bash
g++ -std=c++17 -pthread threadpool.cpp 线程池测试.cpp -o test_pool
./test_pool
```

Or open the solution file `线程池.sln` in Visual Studio.

## ? License

This project is licensed under the MIT License.
