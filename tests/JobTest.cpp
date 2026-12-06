/*
 Test for checking the implementation and features of Job model
*/

#include <gtest/gtest.h>
#include <JobScheduler/EPriority.h>
#include <JobScheduler/JobId.h>
#include <JobScheduler/Job.h>
#include <JobScheduler/Result.h>
#include <JobScheduler/Success.h>
#include <string>
#include <functional>
#include <stdexcept>
#include <type_traits>

namespace
{
 using namespace std::chrono_literals;
 using Clock = std::chrono::steady_clock;

 RetryPolicy MakePolicy(std::size_t maxRetries)
 {
  RetryPolicy policy;
  policy.Max_Retries = maxRetries;
  policy.Base_Delay  = 50ms;
  policy.Delay_Cap   = 1000ms;
  return policy;
 }

 // ADAPT THIS to your real Job constructor, JobId, EPriority and Result.
 Job MakeJob(std::optional<RetryPolicy> policy)
 {
  return Job(JobId{1}, "retry-test", EPriority::Normal,
             [] { return Success{}; }, policy);
 }

 Job MakeDelayedJob(std::chrono::milliseconds delay)
 {
  return Job(JobId{1}, "delay-test", EPriority::Normal,
             []() -> Result<Success> { return Success{}; },
             std::nullopt, delay);
 }

 // Same job, but leaving the delay out so the default is used.
 Job MakeJobWithDefaultDelay()
 {
  return Job(JobId{1}, "delay-test", EPriority::Normal,
             []() -> Result<Success> { return Success{}; },
             std::nullopt);
 }
}

TEST(JobTest, StoresIdNameAndPriority)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 EXPECT_EQ(job.GetId(), jobid);
 EXPECT_EQ(job.GetName(), JobName);
 EXPECT_EQ(job.GetPriority(), Priority);
}

TEST(JobTest, StartsInCreatedState)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 EXPECT_EQ(job.GetState(), EJobState::Created);
}

TEST(JobTest, EmptyCallableThrowsInvalidArgument)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable; // empty callable
 EXPECT_THROW(Job(jobid, JobName, Priority, callable), std::invalid_argument);
}

TEST(JobTest, ValidTransitionChangesState)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 bool result = job.TryTransition(EJobState::Pending);
 EXPECT_TRUE(result);
 EXPECT_EQ(job.GetState(), EJobState::Pending);
}

TEST(JobTest, InvalidTransitionRejected)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 EXPECT_FALSE(job.TryTransition(EJobState::Running));
}

TEST(JobTest, ValidTransitionChainWorks)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 EXPECT_TRUE(job.TryTransition(EJobState::Succeeded));
}

TEST(JobTest, EndStateCannotMove)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = []()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);

 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 EXPECT_TRUE(job.TryTransition(EJobState::Succeeded));
 EXPECT_FALSE(job.TryTransition(EJobState::Running));
}

TEST(JobTest, InvokeReturnsSuccessResult)
{
 bool flag = false;
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [&flag] ()
 {
  Success succ;
  Result<Success> result(succ);
  flag = true;
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 // before calling invoke flag == false?
 EXPECT_FALSE(flag);
 auto result = job.Invoke();
 EXPECT_TRUE(flag);
 EXPECT_TRUE(result.IsOk());
}

TEST(JobTest, InvokePassesThroughErrorUnchanged)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 auto result = job.Invoke();
 EXPECT_FALSE(result.IsOk());
 EXPECT_EQ(result.GetError().Code, EErrorCode::JobFailed);
 EXPECT_EQ(result.GetError().Message, "File not found");
}

#ifndef NDEBUG
TEST(JobTest, InvokeOnNonRunningJobAsserts)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_DEBUG_DEATH((void)job.Invoke(), "");
}
#endif

TEST(JobTest, CompleteWithSuccessMovedToSucceeded)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 auto result = job.Invoke();
 job.Complete(result);
 EXPECT_EQ(job.GetState(), EJobState::Succeeded);
}

TEST(JobTest, CompleteWithErrorMovesToFailed)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 auto result = job.Invoke();
 job.Complete(result);
 EXPECT_EQ(job.GetState(), EJobState::Failed);
}

#ifndef NDEBUG
TEST(JobTest, CompleteOnNonRunningJobAsserts)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_DEBUG_DEATH(job.Complete(Result<Success>(Success{})), "");
}
#endif

TEST(JobTest, GetOutcomeReturnsStoredSuccess)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Success succ;
  Result<Success> result(succ);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 auto result = job.Invoke();
 job.Complete(result);
 const Result<Success>& outcome = job.GetOutcome();
 EXPECT_TRUE(outcome.IsOk());
}

TEST(JobTest, GetOutcomeReturnsStoredError)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_TRUE(job.TryTransition(EJobState::Pending));
 EXPECT_TRUE(job.TryTransition(EJobState::Running));
 job.Complete(job.Invoke());
 const Result<Success>& outcome = job.GetOutcome();
 EXPECT_FALSE(outcome.IsOk());
 EXPECT_TRUE(job.GetState() == EJobState::Failed);
}

#ifndef NDEBUG
TEST(JobTest, GetOutcomeBeforeCompleteAsserts)
{
 std::string JobName = "PrintReport";
 JobId jobid(1);
 EPriority Priority = EPriority::High;
 std::function<Result<Success>()> callable = [] ()
 {
  Error error{EErrorCode::JobFailed, "File not found"};
  Result<Success> result(error);
  return result;
 };
 Job job(jobid, JobName, Priority, callable);
 EXPECT_DEBUG_DEATH((void)job.GetOutcome(), "");
}
#endif

TEST(JobTest, NewJobIsReadyImmediately)
{
 Job job = MakeJob(std::nullopt);

 EXPECT_LE(job.GetReadyAt(), std::chrono::steady_clock::now());
}

TEST(JobTest, JobWithoutPolicyCannotRetry)
{
 Job job = MakeJob(std::nullopt);

 EXPECT_FALSE(job.CanRetry());
}

TEST(JobTest, CanRetryWhileAttemptsRemain)
{
 Job job = MakeJob(MakePolicy(2));

 EXPECT_TRUE(job.CanRetry());
 job.PrepareRetry();
 EXPECT_TRUE(job.CanRetry());
}

TEST(JobTest, CannotRetryAfterMaxRetriesReached)
{
 Job job = MakeJob(MakePolicy(2));

 job.PrepareRetry();
 job.PrepareRetry();

 EXPECT_FALSE(job.CanRetry());
}

// Checks the counter through CanRetry: with max 3, each PrepareRetry
// must use up exactly one retry, no more and no less.
TEST(JobTest, PrepareRetryIncrementsAttempts)
{
 Job job = MakeJob(MakePolicy(3));

 job.PrepareRetry();
 EXPECT_TRUE(job.CanRetry());
 job.PrepareRetry();
 EXPECT_TRUE(job.CanRetry());
 job.PrepareRetry();
 EXPECT_FALSE(job.CanRetry());
}

TEST(JobTest, PrepareRetryPushesReadyAtForward)
{
 Job job = MakeJob(MakePolicy(3));

 const auto before = std::chrono::steady_clock::now();
 job.PrepareRetry();

 EXPECT_GE(job.GetReadyAt(), before + 50ms);
}

TEST(JobTest, SecondRetryWaitsLongerThanFirst)
{
 Job job = MakeJob(MakePolicy(3));

 const auto before1 = std::chrono::steady_clock::now();
 job.PrepareRetry();
 const auto first = job.GetReadyAt() - before1;

 const auto before2 = std::chrono::steady_clock::now();
 job.PrepareRetry();
 const auto second = job.GetReadyAt() - before2;

 EXPECT_GE(first, 50ms);    // base delay
 EXPECT_GE(second, 100ms);  // doubled
}

TEST(JobTest, PrepareRetryWithoutPolicyIsRejected)
{
 Job job = MakeJob(std::nullopt);

 EXPECT_THROW(job.PrepareRetry(), std::runtime_error);
}

TEST(JobTest, JobWithoutDelayIsReadyImmediately)
{
 Job job = MakeJobWithDefaultDelay();

 EXPECT_LE(job.GetReadyAt(), Clock::now());
}

TEST(JobTest, ZeroDelayEqualsNoDelay)
{
 Job job = MakeDelayedJob(0ms);

 EXPECT_LE(job.GetReadyAt(), Clock::now());
}

TEST(JobTest, JobWithDelayIsNotReadyYet)
{
 Job job = MakeDelayedJob(5000ms);   // long, so a slow machine cannot make this flaky

 EXPECT_GT(job.GetReadyAt(), Clock::now());
}

TEST(JobTest, ReadyAtIsAtLeastDelayAfterCreation)
{
 const auto before = Clock::now();
 Job job = MakeDelayedJob(100ms);

 EXPECT_GE(job.GetReadyAt(), before + 100ms);
}