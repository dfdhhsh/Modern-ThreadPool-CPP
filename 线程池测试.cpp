#include <iostream>
#include "threadpool.h"
#include <chrono>
#include <thread>
#include <future>

using namespace std;
using uLong = unsigned long long;

uLong sum_range(int begin, int end) {
    std::cout << "tid " << std::this_thread::get_id() << " begin!" << std::endl;
    std::this_thread::sleep_for(std::chrono::seconds(3));
    uLong sum = 0;
    for (uLong i = begin; i <= end; i++) {
        sum += i;
    }
    std::cout << "tid " << std::this_thread::get_id() << " end!" << std::endl;
    return sum;
}

int main()
{
    {
        ThreadPool pool;
        // Set mode to cached
        pool.setMode(PoolMode::MODE_CACHED);
        // Start thread pool
        pool.start(4);

        // Submit tasks using lambdas or function pointers
        // The new submitTask returns a std::future<ReturnType>
        auto res1 = pool.submitTask(sum_range, 1, 100000000);
        auto res2 = pool.submitTask(sum_range, 100000001, 200000000);
        auto res3 = pool.submitTask(sum_range, 200000001, 300000000);

        auto res4 = pool.submitTask(sum_range, 200000001, 300000000);
        auto res5 = pool.submitTask(sum_range, 200000001, 300000000);
        auto res6 = pool.submitTask(sum_range, 200000001, 300000000);

        // Get results (blocking wait if not ready)
        uLong sum1 = res1.get();
        uLong sum2 = res2.get();
        uLong sum3 = res3.get();

        cout << "Result: " << (sum1 + sum2 + sum3) << endl;

        // Verification
        uLong sum = 0;
        for (uLong i = 1; i <= 300000000; i++)
            sum += i;
        cout << "Verify: " << sum << endl;
    }
    
    // ThreadPool destructor will wait for all threads to finish
    cout << "ThreadPool destroyed." << endl;
    
    // getchar(); 
}
