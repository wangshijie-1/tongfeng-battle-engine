

#include "rand_helper.h"
#include <chrono>

// 定义全局mt19937随机引擎，只实例化一次
std::mt19937 g_rng(std::chrono::steady_clock::now().time_since_epoch().count());

int rand_int(int min, int max)
{
    // min>max 时交换
    if (min > max)
    {
        int t = min; min = max; max = t;
    }
    std::uniform_int_distribution<int> dist(min, max);
    return dist(g_rng);
}