#include <JobScheduler/Scheduler.h>
#include <JobScheduler/JobQueue.h>
#include <JobScheduler/JobExecution.h>
#include <JobScheduler/WorkerPool.h>
#include <JobScheduler/JobId.h>
#include <cassert>
#include <iostream>
#include <vector>

Scheduler::Scheduler(std::size_t workerscount) :
workerPool(
    jobQueue,
    workerscount,
    [this](JobId id) {return OnJobStarted(id);},
    [this](JobId id, EJobState state, Result<Success> result) {OnJobFinished(id, state, std::move(result));},
    [this](JobId id, std::size_t attempts, Result<Success>& result) {OnJobRetry(id, attempts, result);}
    )
{}

Scheduler::~Scheduler()
{
    ShutDown();
}

Result<JobHandle> Scheduler::Submit(SubmitSpecs specs)
{
    if (!specs.Callable) return Error{EErrorCode::InvalidArgument, "Callable cannot be empty"};
    if (specs.Delay > MaxDelay) return Error{EErrorCode::InvalidArgument, "delay is overload than accepted limit"};
    if (specs.Delay < std::chrono::milliseconds(0)) return Error{EErrorCode::InvalidArgument, "Delay cannot be negative"};
    JobId id(0);
    {
        std::lock_guard<std::mutex> lock(SchedulerMutex);
        if (ShuttingDown) return Error{EErrorCode::SchedulerStopped, "Scheduler is shut down"};
        id = JobId(JobIdCounter++);
        records.emplace(id, Record());
        Job job(id, std::move(specs.Name), specs.Priority, std::move(specs.Callable), specs.retryPolicy, specs.Delay);
        jobQueue.Push(std::move(job));
    }

    JobHandle handle(id, *this);

    return handle;
}

Scheduler::Record Scheduler::FindRecord(JobId id) const
{
    std::lock_guard<std::mutex> lock(SchedulerMutex);
    auto it = records.find(id);
    assert(it != records.end());

    return it->second;
}

bool Scheduler::OnJobStarted(JobId id)
{
    std::lock_guard<std::mutex> lock(SchedulerMutex);
    auto it = records.find(id);
    assert(it != records.end());
    if (it->second.State != EJobState::Pending) {return false;}
    assert(it->second.State == EJobState::Pending);
    it->second.State = EJobState::Running;
    return true;
}

void Scheduler::OnJobFinished(JobId id, EJobState state, Result<Success> result)
{
    std::lock_guard<std::mutex> lock(SchedulerMutex);
    auto it = records.find(id);
    assert(it != records.end());
    it->second.State = state;
    it->second.Outcome = std::move(result);
}

void Scheduler::OnJobRetry(JobId id, std::size_t attempts, Result<Success>& result)
{
    {
        std::lock_guard<std::mutex> lock(SchedulerMutex);
        auto it = records.find(id);
        if (it == records.end()) return;
        if (it->second.State != EJobState::Running) return;
        it->second.State = EJobState::Pending;
    }

    std::cout << "JobId: " << id << "\n";
    std::cout << "Attempts: " << attempts << "\n";
    if (!result.IsOk()) std::cout << "Error Message: " << result.GetError().Message << "\n";
}

bool Scheduler::RunNext()
{
    assert(workerPool.WorkersCount() == 0);
    while (true)
    {
        auto job = jobQueue.TryPop();
        if (!job) return false;

        if (!OnJobStarted(job->GetId())) continue;

        [[maybe_unused]] const bool IsMoved = job->TryTransition(EJobState::Running);
        assert(IsMoved);

        const Result<Success> result = JobExecuter::RunJobSafely(*job);
        job->Complete(result);
        OnJobFinished(job->GetId(), job->GetState(), result);
        return true;
    }
}

size_t Scheduler::RunAll()
{
    std::size_t ExecutedJobCounter = 0;
    while (RunNext())
    {
        ++ExecutedJobCounter;
    }

    return ExecutedJobCounter;
}

void Scheduler::ShutDown()
{
    std::lock_guard<std::mutex> shutdownmutext(ShutDownMutex);

    {
        std::lock_guard<std::mutex> lock(SchedulerMutex);
        ShuttingDown = true;
    }

    workerPool.Stop();

    std::vector<JobId> dropped;
    while (auto job = jobQueue.TryPop())
    {
        dropped.push_back(job->GetId());
    }

    std::lock_guard<std::mutex> lock(SchedulerMutex);
    for (const JobId& id : dropped)
    {
        auto it = records.find(id);
        assert(it != records.end());
        it->second.State = EJobState::Cancelled;
    }
}

bool Scheduler::CancelJob(JobId id)
{
    std::lock_guard<std::mutex> lock(SchedulerMutex);
    auto it = records.find(id);
    assert(it != records.end());
    if (it->second.State != EJobState::Pending) {return false;}
    it->second.State = EJobState::Cancelled;
    return true;
}
