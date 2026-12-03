#include <JobScheduler/RetryPolicy.h>
#include <cmath>

std::chrono::milliseconds RetryPolicy::GetDelay(std::size_t currentretry)
{
    auto delay = Base_Delay;
    for (std::size_t i = 1; i < currentretry; i++)
    {
        delay *= 2;
        if (delay >= Delay_Cap)
            return Delay_Cap;
    }
    return delay;
}
