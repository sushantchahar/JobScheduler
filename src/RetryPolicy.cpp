#include <JobScheduler/RetryPolicy.h>
#include <cmath>

RetryPolicy::RetryPolicy(std::size_t maxretries, std::size_t Base_Delay_In_Milliseconds,
    std::size_t Delay_Cap_In_Milliseconds) :
Max_Retries(maxretries),
Base_Delay(std::chrono::milliseconds(Base_Delay_In_Milliseconds)),
Delay_Cap(std::chrono::milliseconds(Delay_Cap_In_Milliseconds))
{}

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
