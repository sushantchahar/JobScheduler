#ifndef JOBSCHEDULER_RETRYPOLICY_H
#define JOBSCHEDULER_RETRYPOLICY_H
#include <cstddef>
#include <chrono>

struct RetryPolicy
{
    std::size_t Max_Retries = 3;
    std::chrono::milliseconds Base_Delay = std::chrono::milliseconds(5);
    std::chrono::milliseconds Delay_Cap = std::chrono::milliseconds(60);

public:
    RetryPolicy (
        std::size_t maxretries,
        std::size_t Base_Delay_In_Milliseconds,
        std::size_t Delay_Cap_In_Milliseconds
    );

    RetryPolicy() = default;
    [[nodiscard]] std::chrono::milliseconds GetDelay(std::size_t currentretry);
};

#endif //JOBSCHEDULER_RETRYPOLICY_H
