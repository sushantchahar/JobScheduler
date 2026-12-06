#include <gtest/gtest.h>
#include <atomic>
#include <chrono>
#include <functional>
#include <stdexcept>
#include <string>
#include <thread>
#include <algorithm>
#include <vector>
#include <JobScheduler/Scheduler.h>
#include <JobScheduler/RetryPolicy.h>
#include <JobScheduler/JobHandle.h>
#include <JobScheduler/Result.h>
#include <JobScheduler/Success.h>

namespace
{
using namespace std::chrono_literals;
using Clock = std::chrono::steady_clock;

RetryPolicy FastPolicy(std::size_t maxRetries, std::chrono::milliseconds base = 10ms)
{
    RetryPolicy policy;
    policy.Max_Retries = maxRetries;
    policy.Base_Delay  = base;
    policy.Delay_Cap   = 10000ms;
    return policy;
}

SubmitSpecs MakeSpecs(std::function<Result<Success>()> work, bool retry,
                      RetryPolicy policy = FastPolicy(3))
{
    SubmitSpecs specs;
    specs.Name        = "retry-test";
    specs.Callable    = std::move(work);
    specs.ShouldRetry = retry;
    if (retry) specs.retryPolicy = policy;
    return specs;
}

// ---------- ADAPT 1: your error code name ----------
Result<Success> Fail(const std::string& message)
{
    return Error{EErrorCode::JobFailed, message};
}

// ---------- ADAPT 2: how to read a Result<JobHandle> ----------
JobHandle SubmitJob(Scheduler& scheduler, std::function<Result<Success>()> work,
                    bool retry, RetryPolicy policy = FastPolicy(3))
{
    auto submitted = scheduler.Submit(MakeSpecs(std::move(work), retry, policy));
    if (!submitted.IsOk()) throw std::runtime_error("Submit failed");  // your check
    return submitted.GetValue();                                              // your getter
}

// ---------- ADAPT 3: how to read the error message ----------
std::string ErrorMessageOf(const JobHandle& handle)
{
    return handle.Outcome()->GetError().Message;
}
// ---------------------------------------------------

bool WaitUntil(const std::function<bool()>& condition,
               std::chrono::milliseconds timeout = 3000ms)
{
    const auto deadline = Clock::now() + timeout;
    while (Clock::now() < deadline)
    {
        if (condition()) return true;
        std::this_thread::sleep_for(5ms);
    }
    return condition();
}

    SubmitSpecs MakeDelaySpecs(
    std::chrono::milliseconds delay,
    std::function<Result<Success>()> work = []() -> Result<Success> { return Success{}; })
{
    SubmitSpecs specs;
    specs.Name     = "delay-test";
    specs.Callable = std::move(work);
    specs.Delay    = delay;
    return specs;
}

    // ---------- ADAPT: how to read the error code from a Result ----------
    EErrorCode ErrorCodeOf(const Result<JobHandle>& result)
{
    return result.GetError().Code;
}
    JobHandle SubmitDelayedJob(Scheduler& scheduler, std::function<Result<Success>()> work,
                           std::chrono::milliseconds delay, bool retry = false,
                           RetryPolicy policy = FastPolicy(3))
{
    SubmitSpecs specs = MakeDelaySpecs(delay, std::move(work));
    specs.ShouldRetry = retry;
    if (retry) specs.retryPolicy = policy;

    auto submitted = scheduler.Submit(std::move(specs));
    if (!submitted.IsOk()) throw std::runtime_error("Submit failed");   // your check
    return submitted.GetValue();                                               // your getter
}
}  // namespace

TEST(SchedulerRetryTest, JobFailsTwiceThenSucceeds)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(2);

    JobHandle handle = SubmitJob(scheduler, [&]() -> Result<Success> {
        if (++runs < 3) return Fail("temporary");
        return Success{};
    }, true, FastPolicy(3));

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_EQ(runs.load(), 3);
    EXPECT_EQ(handle.State(), EJobState::Succeeded);
}

TEST(SchedulerRetryTest, ExhaustedRetriesEndFailedWithLastError)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(2);

    JobHandle handle = SubmitJob(scheduler, [&]() -> Result<Success> {
        return Fail("attempt " + std::to_string(++runs));
    }, true, FastPolicy(2));

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_EQ(runs.load(), 3);                       // first run + 2 retries
    EXPECT_EQ(handle.State(), EJobState::Failed);
    EXPECT_EQ(ErrorMessageOf(handle), "attempt 3");  // the LAST error is kept
}

TEST(SchedulerRetryTest, JobWithoutRetryFlagFailsAfterOneRun)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(2);

    JobHandle handle = SubmitJob(scheduler, [&]() -> Result<Success> {
        ++runs;
        return Fail("failed");
    }, false);

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    std::this_thread::sleep_for(100ms);              // a retry would show up by now
    EXPECT_EQ(runs.load(), 1);
    EXPECT_EQ(handle.State(), EJobState::Failed);
}

TEST(SchedulerRetryTest, SuccessfulJobRunsOnlyOnce)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(2);

    JobHandle handle = SubmitJob(scheduler, [&]() -> Result<Success> {
        ++runs;
        return Success{};
    }, true, FastPolicy(3));

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    std::this_thread::sleep_for(100ms);
    EXPECT_EQ(runs.load(), 1);
    EXPECT_EQ(handle.State(), EJobState::Succeeded);
}

TEST(SchedulerRetryTest, CancelWhileWaitingForRetryStopsFurtherAttempts)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(1);

    JobHandle handle = SubmitJob(scheduler, [&]() -> Result<Success> {
        ++runs;
        return Fail("failed");
    }, true, FastPolicy(3, 400ms));

    // the first attempt failed and the job is Pending again, waiting for its retry
    ASSERT_TRUE(WaitUntil([&] {
        return runs.load() == 1 && handle.State() == EJobState::Pending;
    }));

    EXPECT_TRUE(handle.Cancel());

    std::this_thread::sleep_for(700ms);              // longer than the retry delay
    EXPECT_EQ(runs.load(), 1);
    EXPECT_EQ(handle.State(), EJobState::Cancelled);
}

TEST(SchedulerRetryTest, OtherJobsRunWhileAJobWaitsForItsRetry)
{
    std::atomic<int> failingRuns{0};
    Scheduler scheduler(1);                          // ONE worker on purpose

    JobHandle failing = SubmitJob(scheduler, [&]() -> Result<Success> {
        ++failingRuns;
        return Fail("failed");
    }, true, FastPolicy(3, 800ms));

    ASSERT_TRUE(WaitUntil([&] {
        return failingRuns.load() == 1 && failing.State() == EJobState::Pending;
    }));

    JobHandle quick = SubmitJob(scheduler, []() -> Result<Success> {
        return Success{};
    }, false);

    ASSERT_TRUE(WaitUntil([&] { return quick.IsFinished(); }, 500ms));
    EXPECT_EQ(quick.State(), EJobState::Succeeded);
    EXPECT_EQ(failingRuns.load(), 1);                // still waiting for its retry
}




// Thread Sanitizer single test
TEST(SchedulerRetryStressTest, ManyRetryingJobsAllFinish)
{
    constexpr int kJobs    = 200;
    constexpr int kWorkers = 8;

    // One run counter per job. Declared BEFORE the scheduler so it outlives the workers.
    std::vector<std::atomic<int>> runs(kJobs);

    Scheduler scheduler(kWorkers);
    std::vector<JobHandle> handles;
    handles.reserve(kJobs);

    for (int i = 0; i < kJobs; ++i)
    {
        const int failures = i % 3;   // job i fails 0, 1 or 2 times, then succeeds

        handles.push_back(SubmitJob(scheduler,
            [&runs, i, failures]() -> Result<Success> {
                if (++runs[i] <= failures) return Fail("temporary");
                return Success{};
            },
            true, FastPolicy(2)));    // 2 retries are enough for every job
    }

    ASSERT_TRUE(WaitUntil([&] {
        return std::all_of(handles.begin(), handles.end(),
                           [](const JobHandle& h) { return h.IsFinished(); });
    }, 20000ms));                     // generous: ThreadSanitizer makes everything slower

    for (int i = 0; i < kJobs; ++i)
    {
        EXPECT_EQ(handles[i].State(), EJobState::Succeeded) << "job " << i;
        EXPECT_EQ(runs[i].load(), (i % 3) + 1) << "job " << i;   // exact run count
    }
}

TEST(SchedulerDelayTest, SubmitRejectsNegativeDelay)
{
    Scheduler scheduler(1);

    auto submitted = scheduler.Submit(MakeDelaySpecs(-1ms));

    ASSERT_FALSE(submitted.IsOk());                                  // your check
    EXPECT_EQ(ErrorCodeOf(submitted), EErrorCode::InvalidArgument);         // your code name
}

TEST(SchedulerDelayTest, SubmitRejectsDelayAboveMaximum)
{
    Scheduler scheduler(1);

    auto submitted = scheduler.Submit(MakeDelaySpecs(MaxDelay + 1ms));

    ASSERT_FALSE(submitted.IsOk());
    EXPECT_EQ(ErrorCodeOf(submitted), EErrorCode::InvalidArgument);
}

TEST(SchedulerDelayTest, SubmitAcceptsMaximumDelay)
{
    Scheduler scheduler(1);

    auto submitted = scheduler.Submit(MakeDelaySpecs(MaxDelay));

    ASSERT_TRUE(submitted.IsOk());
    EXPECT_EQ(submitted.GetValue().State(), EJobState::Pending);   // waiting, not run
}

TEST(SchedulerDelayTest, SubmitAcceptsZeroDelay)
{
    Scheduler scheduler(1);

    auto submitted = scheduler.Submit(MakeDelaySpecs(0ms));

    ASSERT_TRUE(submitted.IsOk());
    JobHandle handle = submitted.GetValue();
    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_EQ(handle.State(), EJobState::Succeeded);
}

TEST(SchedulerDelayTest, RejectedSubmitCreatesNoJob)
{
    std::atomic<int> runs{0};
    Scheduler scheduler(1);

    auto rejected = scheduler.Submit(MakeDelaySpecs(-1ms, [&]() -> Result<Success> {
        ++runs;
        return Success{};
    }));
    ASSERT_FALSE(rejected.IsOk());

    std::this_thread::sleep_for(100ms);
    EXPECT_EQ(runs.load(), 0);                       // the callable never ran

    // the scheduler still works normally after a rejected submit
    auto accepted = scheduler.Submit(MakeDelaySpecs(0ms, [&]() -> Result<Success> {
        ++runs;
        return Success{};
    }));
    ASSERT_TRUE(accepted.IsOk());
    JobHandle handle = accepted.GetValue();
    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_EQ(runs.load(), 1);
}

TEST(SchedulerDelayTest, DelayedJobDoesNotRunBeforeItsDelay)
{
    std::atomic<bool> ran{false};
    Scheduler scheduler(1);

    const auto start = Clock::now();
    JobHandle handle = SubmitDelayedJob(scheduler, [&]() -> Result<Success> {
        ran = true;
        return Success{};
    }, 500ms);

    std::this_thread::sleep_for(100ms);
    EXPECT_FALSE(ran.load());                        // still waiting
    EXPECT_EQ(handle.State(), EJobState::Pending);

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_GE(Clock::now() - start, 500ms);          // it did not finish early
    EXPECT_EQ(handle.State(), EJobState::Succeeded);
}

TEST(SchedulerDelayTest, DelayedJobsRunInOrderOfTheirDelays)
{
    std::mutex orderMutex;
    std::vector<int> order;
    Scheduler scheduler(1);

    auto record = [&](int id) {
        return [&, id]() -> Result<Success> {
            std::lock_guard<std::mutex> lock(orderMutex);
            order.push_back(id);
            return Success{};
        };
    };

    JobHandle slow = SubmitDelayedJob(scheduler, record(1), 300ms);   // submitted first
    JobHandle fast = SubmitDelayedJob(scheduler, record(2), 100ms);   // due earlier

    ASSERT_TRUE(WaitUntil([&] { return slow.IsFinished() && fast.IsFinished(); }));

    std::lock_guard<std::mutex> lock(orderMutex);
    ASSERT_EQ(order.size(), 2u);
    EXPECT_EQ(order[0], 2);
    EXPECT_EQ(order[1], 1);
}

TEST(SchedulerDelayTest, OtherJobsRunWhileADelayedJobWaits)
{
    std::atomic<bool> delayedRan{false};
    Scheduler scheduler(1);                           // ONE worker on purpose

    [[maybe_unused]] auto delayed = SubmitDelayedJob(scheduler, [&]() -> Result<Success> {
        delayedRan = true;
        return Success{};
    }, 800ms);

    JobHandle quick = SubmitDelayedJob(scheduler, []() -> Result<Success> {
        return Success{};
    }, 0ms);

    ASSERT_TRUE(WaitUntil([&] { return quick.IsFinished(); }, 500ms));
    EXPECT_EQ(quick.State(), EJobState::Succeeded);
    EXPECT_FALSE(delayedRan.load());                  // still waiting for its delay
}

TEST(SchedulerDelayTest, CancelWhileDelayedStopsTheJob)
{
    std::atomic<bool> ran{false};
    Scheduler scheduler(1);

    JobHandle handle = SubmitDelayedJob(scheduler, [&]() -> Result<Success> {
        ran = true;
        return Success{};
    }, 400ms);

    EXPECT_EQ(handle.State(), EJobState::Pending);
    EXPECT_TRUE(handle.Cancel());

    std::this_thread::sleep_for(600ms);               // longer than the delay
    EXPECT_FALSE(ran.load());
    EXPECT_EQ(handle.State(), EJobState::Cancelled);
}

TEST(SchedulerDelayTest, DelayAppliesOnlyToFirstAttempt)
{
    std::mutex timesMutex;
    std::vector<Clock::time_point> runTimes;
    Scheduler scheduler(1);

    const auto start = Clock::now();
    JobHandle handle = SubmitDelayedJob(scheduler, [&]() -> Result<Success> {
        std::lock_guard<std::mutex> lock(timesMutex);
        runTimes.push_back(Clock::now());
        if (runTimes.size() == 1) return Fail("first attempt fails");
        return Success{};
    }, 400ms, true, FastPolicy(2, 10ms));             // delay 400 ms, retry backoff 10 ms

    ASSERT_TRUE(WaitUntil([&] { return handle.IsFinished(); }));
    EXPECT_EQ(handle.State(), EJobState::Succeeded);

    std::lock_guard<std::mutex> lock(timesMutex);
    ASSERT_EQ(runTimes.size(), 2u);
    EXPECT_GE(runTimes[0] - start, 400ms);            // first run waited for the delay
    EXPECT_LT(runTimes[1] - runTimes[0], 300ms);      // the retry did NOT wait again
}