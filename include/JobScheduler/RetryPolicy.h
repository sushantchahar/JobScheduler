#ifndef JOBSCHEDULER_RETRYPOLICY_H
#define JOBSCHEDULER_RETRYPOLICY_H
#include <cstddef>
#include <chrono>

struct RetryPolicy
{
    std::size_t Max_Retries = 3;
    std::chrono::milliseconds Base_Delay = std::chrono::milliseconds(5000);
    std::chrono::milliseconds Delay_Cap = std::chrono::milliseconds(60000);
};

#endif //JOBSCHEDULER_RETRYPOLICY_H
