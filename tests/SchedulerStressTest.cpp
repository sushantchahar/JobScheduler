#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <stop_token>
#include <thread>
#include <vector>
#include <JobScheduler/JobHandle.h>
#include <JobScheduler/EPriority.h>
#include <JobScheduler/Scheduler.h>

static bool WaitUntilFinished(const JobHandle& handle, std::chrono::seconds limit = std::chrono::seconds(10))
{
    const auto deadline = std::chrono::steady_clock::now() + limit;
    while (!handle.IsFinished() && std::chrono::steady_clock::now() < deadline)
    {
        std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }
    return handle.IsFinished();
}

TEST(SchedulerStressTest, SubmitCancelAndReadTogether)
{
    constexpr std::size_t THREADS = 25;
    constexpr std::size_t PER_THREAD = 500;
    constexpr std::size_t READER_JOBS = 50;

    std::atomic<int> ran{0};
    Scheduler scheduler(4);

    auto makeSpecs = [&ran]()
    {
        return SubmitSpecs("Job", EPriority::Normal, [&ran]() -> Result<Success>
        {
            ran++;
            return Success{};
        });
    };

    std::vector<JobHandle> readerHandles;
    for (std::size_t i = 0; i < READER_JOBS; ++i)
    {
        auto result = scheduler.Submit(makeSpecs());
        ASSERT_TRUE(result.IsOk());
        readerHandles.push_back(result.GetValue());
    }

    std::vector<std::vector<JobHandle>> perThread(THREADS);
    std::vector<std::size_t> cancelledByThread(THREADS, 0);

    std::jthread reader([&readerHandles](std::stop_token token)
    {
        while (!token.stop_requested())
        {
            for (const auto& handle : readerHandles)
            {
                (void)handle.State();
                (void)handle.IsFinished();
            }
        }
    });

    {
        std::vector<std::jthread> submitters;
        for (std::size_t t = 0; t < THREADS; ++t)
        {
            submitters.emplace_back([&scheduler, &makeSpecs, &mine = perThread[t], &cancelled = cancelledByThread[t]]()
            {
                for (std::size_t i = 0; i < PER_THREAD; ++i)
                {
                    auto result = scheduler.Submit(makeSpecs());
                    ASSERT_TRUE(result.IsOk());
                    mine.push_back(result.GetValue());

                    if (i % 3 == 0 && mine.back().Cancel())
                    {
                        ++cancelled;
                    }
                }
            });
        }
    }

    reader.request_stop();
    reader.join();

    std::vector<JobHandle> all = readerHandles;
    for (const auto& handles : perThread)
    {
        all.insert(all.end(), handles.begin(), handles.end());
    }
    ASSERT_EQ(all.size(), THREADS * PER_THREAD + READER_JOBS);

    std::size_t succeeded = 0;
    std::size_t cancelledStates = 0;
    for (const auto& handle : all)
    {
        ASSERT_TRUE(WaitUntilFinished(handle));
        const EJobState state = handle.State();
        EXPECT_TRUE(state == EJobState::Succeeded || state == EJobState::Cancelled);
        if (state == EJobState::Succeeded) ++succeeded;
        if (state == EJobState::Cancelled) ++cancelledStates;
    }

    std::size_t cancelCalls = 0;
    for (std::size_t c : cancelledByThread) cancelCalls += c;

    EXPECT_EQ(cancelledStates, cancelCalls);
    EXPECT_EQ(static_cast<std::size_t>(ran.load()), succeeded);
}

TEST(SchedulerStressTest, ShutdownWhileSubmitting)
{
    constexpr std::size_t THREADS = 25;
    constexpr std::size_t MAX_PER_THREAD = 20000;

    std::atomic<int> ran{0};
    Scheduler scheduler(4);
    std::vector<std::vector<JobHandle>> perThread(THREADS);

    std::vector<std::jthread> submitters;
    for (std::size_t t = 0; t < THREADS; ++t)
    {
        submitters.emplace_back([&scheduler, &ran, &mine = perThread[t]]()
        {
            for (std::size_t i = 0; i < MAX_PER_THREAD; ++i)
            {
                SubmitSpecs specs("Job", EPriority::Normal, [&ran]() -> Result<Success>
                {
                    ran++;
                    return Success{};
                });
                auto result = scheduler.Submit(specs);
                if (!result.IsOk())
                {
                    return;
                }
                mine.push_back(result.GetValue());
            }
        });
    }

    std::this_thread::sleep_for(std::chrono::milliseconds(20));
    scheduler.ShutDown();
    submitters.clear();

    std::size_t accepted = 0;
    std::size_t succeeded = 0;
    for (const auto& handles : perThread)
    {
        for (const auto& handle : handles)
        {
            ++accepted;
            ASSERT_TRUE(WaitUntilFinished(handle, std::chrono::seconds(2)))
                << "an accepted job is still not finished, state = " << static_cast<int>(handle.State());
            const EJobState state = handle.State();
            EXPECT_TRUE(state == EJobState::Succeeded || state == EJobState::Cancelled);
            if (state == EJobState::Succeeded) ++succeeded;
        }
    }

    EXPECT_GT(accepted, 0u);
    EXPECT_EQ(static_cast<std::size_t>(ran.load()), succeeded);
}
