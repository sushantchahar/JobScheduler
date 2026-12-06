#include <stdexcept>
#include <JobScheduler/Job.h>
#include <cassert>
#include <utility>

Job::Job(JobId id, std::string name, EPriority priority, std::function<Result<Success>()> callable,
std::optional<RetryPolicy> retryPolicy, std::chrono::milliseconds delay
) :
Id(id),
Name(std::move(name)),
Priority(priority),
Callable(std::move(callable)),
retry_policy(retryPolicy),
readyAt(std::chrono::steady_clock::now() + delay)
{
    if (!Callable) {throw std::invalid_argument("Callable cannot be null");}
    if (delay < std::chrono::milliseconds(0)) {throw std::logic_error("delay must be non-negative");}
}

const std::string& Job::GetName() const
{
    return Name;
}

JobId Job::GetId() const
{
    return Id;
}

EPriority Job::GetPriority() const
{
    return Priority;
}

EJobState Job::GetState() const
{
    return State.GetState();
}

bool Job::TryTransition(EJobState NewState)
{
    return State.TryTransition(NewState);
}

Result<Success> Job::Invoke() const
{
    assert(State.GetState() == EJobState::Running);
    return Callable();
}

void Job::Complete(Result<Success> result)
{
    assert(State.GetState() == EJobState::Running);
    Outcome = std::move(result);
    const EJobState Target = (Outcome->IsOk()) ? EJobState::Succeeded : EJobState::Failed;
    const bool IsExecuted = TryTransition(Target);
    assert(IsExecuted);
    (void)IsExecuted;
}

const Result<Success>& Job::GetOutcome() const
{
    assert(Outcome.has_value());
    return *Outcome;
}

bool Job::CanRetry() const
{
    if (!retry_policy.has_value()) return false;
    else if (attempts >= retry_policy->Max_Retries) return false;
    return true;
}

void Job::PrepareRetry()
{
    if (!CanRetry()) throw std::runtime_error("No retry policy....");
    attempts++;
    readyAt = std::chrono::steady_clock::now() + retry_policy->GetDelay(attempts);
}

const std::chrono::steady_clock::time_point Job::GetReadyAt() const
{
    return readyAt;
}

std::size_t Job::GetAttempts() const
{
    return attempts;
}
