#include <gtest/gtest.h>
#include <JobScheduler/JobQueue.h>
#include <JobScheduler/Job.h>
#include <thread>
#include <chrono>
#include <set>
#include <stop_token>
#include <atomic>
#include <functional>
#include <future>

namespace
{
    using namespace std::chrono_literals;

    RetryPolicy MakePolicy(std::chrono::milliseconds base)
    {
        RetryPolicy policy;
        policy.Max_Retries = 3;
        policy.Base_Delay  = base;
        policy.Delay_Cap   = 10000ms;
        return policy;
    }

    // ADAPT THIS to your real Job constructor.
    Job MakeReadyJob(std::uint64_t id, EPriority priority = EPriority::Normal)
    {
        return Job(JobId{id}, "queue-test", priority,
                   [] { return Success{}; }, std::nullopt);
    }

    // A job whose readyAt is "now + delay".
    Job MakeWaitingJob(std::uint64_t id, std::chrono::milliseconds delay,
                       EPriority priority = EPriority::Normal)
    {
        Job job(JobId{id}, "queue-test", priority,
                [] { return Success{}; }, MakePolicy(delay));
        job.PrepareRetry();
        return job;
    }
}

TEST(JobQueueTest, EmptyQueue)
{
    JobQueue queue;
    ASSERT_TRUE(queue.Empty());
    ASSERT_EQ(queue.Size(), 0);
}

TEST(JobQueueTest, PopOnEmptyQueueReturnsNullopt)
{
    JobQueue queue;
    auto popedjob = queue.TryPop();
    ASSERT_FALSE(popedjob.has_value());
}

TEST(JobQueueTest, SizeTracksPushPop)
{
    JobQueue queue;
    JobId id(1);
    JobId id2(2);
    JobId id3(3);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::High, callable);
    Job job1(id2, "PrintReport", EPriority::Low, callable);
    Job job2(id3, "GeneratePDF", EPriority::Normal, callable);

    queue.Push(std::move(job));
    ASSERT_EQ(queue.Size(), 1);
    queue.Push(std::move(job1));
    ASSERT_EQ(queue.Size(), 2);
    queue.Push(std::move(job2));
    ASSERT_EQ(queue.Size(), 3);

    queue.TryPop();
    ASSERT_EQ(queue.Size(), 2);
    queue.TryPop();
    ASSERT_EQ(queue.Size(), 1);
    queue.TryPop();
    ASSERT_EQ(queue.Size(), 0);

    ASSERT_TRUE(queue.Empty());
    ASSERT_EQ(queue.Size(), 0);
}

TEST(JobQueueTest, HigherPriorityPopsFirst)
{
    JobQueue queue;
    JobId id(1);
    JobId id2(2);
    JobId id3(3);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::High, callable);
    Job job1(id2, "PrintReport", EPriority::Low, callable);
    Job job2(id3, "GeneratePDF", EPriority::Normal, callable);

    queue.Push(std::move(job));
    queue.Push(std::move(job1));
    queue.Push(std::move(job2));

    std::optional<Job> popedjob = queue.TryPop();
    ASSERT_EQ(popedjob->GetPriority(), EPriority::High);
    popedjob = queue.TryPop();
    ASSERT_EQ(popedjob->GetPriority(), EPriority::Normal);
    popedjob = queue.TryPop();
    ASSERT_EQ(popedjob->GetPriority(), EPriority::Low);
}

TEST(JobQueueTest, EqualPriorityPopsInPushOrder)
{
    JobQueue queue;
    JobId id(1);
    JobId id2(2);
    JobId id3(3);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);
    Job job1(id2, "PrintReport", EPriority::Normal, callable);
    Job job2(id3, "GeneratePDF", EPriority::Normal, callable);

    queue.Push(std::move(job));
    queue.Push(std::move(job1));
    queue.Push(std::move(job2));

    std::optional<Job> poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), id);
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), id2);
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), id3);
}

TEST(JobQueueTest, MixedPrioritiesKeepFifoInEachLevel)
{
    JobQueue queue;
    JobId id(1);
    JobId id1(2);
    JobId id2(3);
    JobId id3(4);
    JobId id4(5);
    JobId id5(6);
    JobId id6(7);
    JobId id7(8);
    JobId id8(9);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);
    Job job1(id1, "PrintReport", EPriority::Low, callable);
    Job job2(id2, "GeneratePDF", EPriority::Normal, callable);
    Job job3(id3, "GenerateName", EPriority::High, callable);
    Job job4(id4, "GenerateInvoide", EPriority::Low, callable);
    Job job5(id5, "SendEmail", EPriority::Normal, callable);
    Job job6(id6, "SendSms", EPriority::High, callable);
    Job job7(id7, "GenerateImage", EPriority::High, callable);
    Job job8(id8, "GenerateVideo", EPriority::Low, callable);

    queue.Push(std::move(job));
    queue.Push(std::move(job1));
    queue.Push(std::move(job2));
    queue.Push(std::move(job3));
    queue.Push(std::move(job4));
    queue.Push(std::move(job5));
    queue.Push(std::move(job6));
    queue.Push(std::move(job7));
    queue.Push(std::move(job8));

    /*
    High: 4, 7, 8
    Normal: 1, 3, 6
    Low: 2, 5, 9
    */
    std::optional<Job> poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(4));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::High);
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(7));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::High);
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(8));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::High);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(1));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Normal);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(3));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Normal);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(6));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Normal);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(2));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Low);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(5));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Low);

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(9));
    ASSERT_EQ(poppedjob->GetPriority(), EPriority::Low);
}

TEST(JobQueueTest, PushAfterPopKeepsOrder)
{
    JobQueue queue;
    JobId id(1);
    JobId id1(2);
    JobId id2(3);
    JobId id3(4);
    JobId id4(5);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);
    Job job1(id1, "PrintReport", EPriority::Low, callable);
    Job job2(id2, "GeneratePDF", EPriority::Normal, callable);
    Job job3(id3, "GenerateName", EPriority::High, callable);
    Job job4(id4, "GenerateInvoide", EPriority::Normal, callable);

    // Expected order after all push: 4, 1, 3, 5, 2
    queue.Push(std::move(job));
    queue.Push(std::move(job1));
    queue.Push(std::move(job2));
    queue.Push(std::move(job3));

    std::optional<Job> poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(4));

    queue.Push(std::move(job4));

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(1));
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(3));
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(5));
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(2));

    ASSERT_TRUE(queue.Empty());
}

TEST(JobQueueTest, PushMarksJobPending)
{
    JobQueue queue;
    JobId id(1);

    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);

    ASSERT_EQ(job.GetState(), EJobState::Created);
    queue.Push(std::move(job));

    std::optional<Job> poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetState(), EJobState::Pending);
}

TEST(JobQueueTest, SameSequenceFifoOrderFollowedAfterPoppedAndPush)
{
    JobQueue queue;
    JobId id(1);
    JobId id2(2);
    JobId id3(3);
    JobId id4(4);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);
    Job job1(id2, "PrintReport", EPriority::Normal, callable);
    Job job2(id3, "GeneratePDF", EPriority::Normal, callable);
    Job job3(id4, "GenerateName", EPriority::Normal, callable);

    queue.Push(std::move(job));
    ASSERT_EQ(queue.Size(), 1);
    queue.Push(std::move(job1));
    ASSERT_EQ(queue.Size(), 2);
    queue.Push(std::move(job2));
    ASSERT_EQ(queue.Size(), 3);

    std::optional<Job> poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(1));
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(2));

    queue.Push(std::move(job3));

    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(3));
    poppedjob = queue.TryPop();
    ASSERT_EQ(poppedjob->GetId(), JobId(4));
}

TEST(JobQueueConcurrencyTest, ManyProducersOneConsumerNoLostJobs)
{
    const int PRODUCERS = 4;
    const int JOBS_PER_PRODUCER = 1000;
    JobQueue JQueue;
    std::set<JobId> result;
    {
        std::vector<std::jthread> producers;
        for (int i = 1; i <= PRODUCERS; i++)
        {
            std::jthread producer([&JQueue, i]()
            {
                for (int j = 1; j <= JOBS_PER_PRODUCER; j++)
                {
                    JobId id(i * JOBS_PER_PRODUCER + j);
                    Job job(id, "PrintName", EPriority::Normal, [](){return Success{};});
                    JQueue.Push(std::move(job));
                }
            });
            producers.emplace_back(std::move(producer));
        }

        for (int i = 1; i <= PRODUCERS * JOBS_PER_PRODUCER; i++)
        {
            auto job = JQueue.Pop();
            ASSERT_TRUE(job.has_value());
            result.emplace(job->GetId());
        }
    }
    EXPECT_EQ(result.size(), static_cast<size_t>(PRODUCERS * JOBS_PER_PRODUCER));
    EXPECT_TRUE(JQueue.Empty());
}

TEST(JobQueueConcurrencyTest, PopWakesWhenJobIsPushed)
{
    JobQueue queue;
    std::vector<JobId> result;
    {
        std::jthread consumer([&queue, &result]()
        {
            auto job = queue.Pop();
            ASSERT_TRUE(job.has_value());
            result.push_back(job->GetId());
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));

        JobId id(42);
        Job job(id, "PrintName", EPriority::Normal, []() {return Success{};});
        queue.Push(std::move(job));
    }

    ASSERT_EQ(result.size(), 1u);
    EXPECT_EQ(result[0], JobId(42));
}

TEST(JobQueueConcurrencyTest, StopWinsOverPendingJob)
{
    JobQueue queue;
    JobId id(1);
    std::function<Result<Success>()> callable = []() { return Success{}; };
    Job job(id, "PrintName", EPriority::Normal, callable);

    queue.Push(std::move(job));

    std::stop_source source;
    source.request_stop();
    auto result = queue.Pop(source.get_token());
    EXPECT_FALSE(result.has_value());
    EXPECT_EQ(queue.Size(), 1u);
}

TEST(JobQueueConcurrencyTest, StopWakesSleepingPop)
{
    JobQueue queue;
    std::stop_source source;
    std::atomic<bool> returnedEmpty{false};

    {
        std::jthread consumer([&queue, &returnedEmpty, token = source.get_token()]()
        {
            returnedEmpty = !queue.Pop(token).has_value();
        });

        std::this_thread::sleep_for(std::chrono::milliseconds(50));
        source.request_stop();
    }

    EXPECT_TRUE(returnedEmpty);
}

TEST(JobQueueTest, TryPopDoesNotReturnWaitingJobBeforeItIsDue)
{
    JobQueue queue;
    queue.Push(MakeWaitingJob(1, 200ms));

    EXPECT_FALSE(queue.TryPop().has_value());

    std::this_thread::sleep_for(300ms);

    auto job = queue.TryPop();
    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->GetId(), JobId{1});
}

TEST(JobQueueTest, WaitingJobsComeOutEarliestFirst)
{
    JobQueue queue;
    queue.Push(MakeWaitingJob(1, 300ms));
    queue.Push(MakeWaitingJob(2, 100ms));
    queue.Push(MakeWaitingJob(3, 200ms));

    auto first  = queue.Pop();
    auto second = queue.Pop();
    auto third  = queue.Pop();

    ASSERT_TRUE(first && second && third);
    EXPECT_EQ(first->GetId(),  JobId{2});
    EXPECT_EQ(second->GetId(), JobId{3});
    EXPECT_EQ(third->GetId(),  JobId{1});
}

TEST(JobQueueTest, ReadyJobComesOutBeforeWaitingHigherPriorityJob)
{
    JobQueue queue;
    queue.Push(MakeWaitingJob(1, 200ms, EPriority::High));
    queue.Push(MakeReadyJob(2, EPriority::Normal));

    auto first = queue.TryPop();
    ASSERT_TRUE(first.has_value());
    EXPECT_EQ(first->GetId(), JobId{2});

    EXPECT_FALSE(queue.TryPop().has_value());  // the High job is not due yet

    auto second = queue.Pop();                 // waits for it
    ASSERT_TRUE(second.has_value());
    EXPECT_EQ(second->GetId(), JobId{1});
}

TEST(JobQueueTest, SizeCountsReadyAndWaitingJobs)
{
    JobQueue queue;
    EXPECT_TRUE(queue.Empty());

    queue.Push(MakeReadyJob(1));
    queue.Push(MakeWaitingJob(2, 5000ms));

    EXPECT_EQ(queue.Size(), 2u);
    EXPECT_FALSE(queue.Empty());
}

TEST(JobQueueTest, BlockingPopReturnsWaitingJobAfterItsDelay)
{
    JobQueue queue;

    const auto start = std::chrono::steady_clock::now();
    queue.Push(MakeWaitingJob(1, 100ms));

    auto job = queue.Pop();

    ASSERT_TRUE(job.has_value());
    EXPECT_EQ(job->GetId(), JobId{1});
    EXPECT_GE(std::chrono::steady_clock::now() - start, 100ms);
}

TEST(JobQueueTest, PushWithEarlierReadyAtWakesSleepingPop)
{
    JobQueue queue;
    queue.Push(MakeWaitingJob(1, 1000ms));  // the consumer will sleep toward this

    std::promise<std::optional<JobId>> got;
    auto result = got.get_future();

    std::jthread consumer([&](std::stop_token token) {
        auto job = queue.Pop(token);
        got.set_value(job ? std::optional<JobId>(job->GetId()) : std::nullopt);
    });

    std::this_thread::sleep_for(100ms);     // let the consumer start sleeping
    queue.Push(MakeWaitingJob(2, 100ms));   // due much earlier

    ASSERT_EQ(result.wait_for(600ms), std::future_status::ready);
    auto id = result.get();
    ASSERT_TRUE(id.has_value());
    EXPECT_EQ(*id, JobId{2});
}

TEST(JobQueueTest, StopRequestWakesPopWaitingForRetry)
{
    JobQueue queue;
    queue.Push(MakeWaitingJob(1, 5000ms));

    std::promise<bool> returnedEmpty;
    auto result = returnedEmpty.get_future();

    std::jthread consumer([&](std::stop_token token) {
        returnedEmpty.set_value(!queue.Pop(token).has_value());
    });

    std::this_thread::sleep_for(100ms);     // let the consumer start sleeping
    consumer.request_stop();

    ASSERT_EQ(result.wait_for(600ms), std::future_status::ready);
    EXPECT_TRUE(result.get());
}