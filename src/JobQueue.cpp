#include <JobScheduler/JobQueue.h>
#include <cassert>
#include <algorithm>

void JobQueue::Push(Job&& job)
{
    std::lock_guard<std::mutex> lock(QueueMutex);
    [[maybe_unused]] bool IsJobTransition = job.TryTransition(EJobState::Pending);
    assert(IsJobTransition);

    const auto readyAt = job.GetReadyAt();
    Entry entry(std::move(job), NextSequence++);
    if (readyAt <= std::chrono::steady_clock::now())
    {
        Heap.push_back(std::move(entry));
        std::push_heap(Heap.begin(), Heap.end(), EntryCompare{});
        QueueCondition.notify_one();
    }

    else
    {
        Waiting.push_back(std::move(entry));
        std::push_heap(Waiting.begin(), Waiting.end(), WaitingCompare{});
        QueueCondition.notify_all();
    }

}

std::optional<Job> JobQueue::TryPop()
{
    std::lock_guard<std::mutex> lock(QueueMutex);
    return PopLocked();
}

std::optional<Job> JobQueue::PopLocked()
{
    PromoteDueLocked();
    if (Heap.empty()) return std::nullopt;
    std::pop_heap(Heap.begin(), Heap.end(), EntryCompare{});
    std::optional<Job> job = std::move(Heap.back().job);
    Heap.pop_back();
    return job;
}

void JobQueue::PromoteDueLocked()
{
    const auto now = std::chrono::steady_clock::now();

    while (!Waiting.empty() && Waiting.front().job.GetReadyAt() <= now)
    {
        std::pop_heap(Waiting.begin(), Waiting.end(), WaitingCompare{});
        Heap.push_back(std::move(Waiting.back()));
        Waiting.pop_back();
        std::push_heap(Heap.begin(), Heap.end(), EntryCompare{});
    }
}

std::optional<Job> JobQueue::Pop()
{
    return Pop(std::stop_token{});
}

std::optional<Job> JobQueue::Pop(std::stop_token token)
{
    std::unique_lock<std::mutex> lock(QueueMutex);
    while (true)
    {
        if (token.stop_requested()) return std::nullopt;

        if (auto job = PopLocked()) return job;

        if (Waiting.empty())
        {
            // Nothing at all: sleep until any job arrives or stop is requested.
            QueueCondition.wait(lock, token, [this]() {
                return !Heap.empty() || !Waiting.empty();
            });
        }
        else
        {
            // Only not-yet-due jobs: sleep until the earliest is due.
            const auto deadline = Waiting.front().job.GetReadyAt();
            QueueCondition.wait_until(lock, token, deadline, [this, deadline]() {
                return !Heap.empty() ||
                       (!Waiting.empty() && Waiting.front().job.GetReadyAt() < deadline);
            });
        }
    }
}

std::size_t JobQueue::Size() const
{
    std::lock_guard<std::mutex> lock(QueueMutex);
    return Heap.size() + Waiting.size();
}

bool JobQueue::Empty() const
{
    std::lock_guard<std::mutex> lock(QueueMutex);
    return Heap.empty() && Waiting.empty();
}
