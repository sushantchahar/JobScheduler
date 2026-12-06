#ifndef JOBSCHEDULER_JOB_H
#define JOBSCHEDULER_JOB_H
#include <JobScheduler/EPriority.h>
#include <JobScheduler/JobState.h>
#include <JobScheduler/JobId.h>
#include <JobScheduler/Result.h>
#include <JobScheduler/Success.h>
#include <functional>
#include <string>
#include <optional>
#include <chrono>
#include <JobScheduler/RetryPolicy.h>

class Job
{
private:
    JobId Id;
    std::string Name;
    JobState State;
    EPriority Priority;
    std::function<Result<Success>()> Callable;
    std::optional<Result<Success>> Outcome;
    std::size_t attempts = 0;
    std::optional<RetryPolicy> retry_policy = std::nullopt;
    std::chrono::steady_clock::time_point readyAt = std::chrono::steady_clock::now();
    bool retry = false;

public:
    Job(JobId id, std::string name, EPriority priority, std::function<Result<Success>()> callable,
        std::optional<RetryPolicy> retryPolicy = std::nullopt,
        std::chrono::milliseconds delay = std::chrono::milliseconds(0)
    );
    const std::string& GetName() const;
    JobId GetId() const;
    EPriority GetPriority() const;
    EJobState GetState() const;
    [[nodiscard]] bool TryTransition(EJobState NewState);
    Result<Success> Invoke() const;
    void Complete(Result<Success> result);
    const Result<Success>& GetOutcome() const;
    bool CanRetry() const;
    void PrepareRetry();
    const std::chrono::steady_clock::time_point GetReadyAt() const;
    std::size_t GetAttempts() const;
};

#endif //JOBSCHEDULER_JOB_H
