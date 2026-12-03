#include <gtest/gtest.h>
#include <JobScheduler/RetryPolicy.h>
#include <chrono>

TEST(RetryPolicyTest, FirstRetryUsesBaseDelay)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(1);
    EXPECT_EQ(delay, basedelay);
}

TEST(RetryPolicyTest, DelayDoublesWithEachRetry)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(1);
    EXPECT_EQ(delay, basedelay);
    delay = policy.GetDelay(2);
    EXPECT_EQ(delay, std::chrono::milliseconds(20));
    delay = policy.GetDelay(3);
    EXPECT_EQ(delay, std::chrono::milliseconds(40));
    delay = policy.GetDelay(4);
}

TEST(RetryPolicyTest, DelayIsCappedAtMaximum)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(1);
    EXPECT_EQ(delay, basedelay);
    delay = policy.GetDelay(2);
    EXPECT_EQ(delay, std::chrono::milliseconds(20));
    delay = policy.GetDelay(3);
    EXPECT_EQ(delay, std::chrono::milliseconds(40));
    delay = policy.GetDelay(4);
    EXPECT_EQ(delay, std::chrono::milliseconds(60)); // should be 80
    delay = policy.GetDelay(5);
    EXPECT_EQ(delay, std::chrono::milliseconds(60)); // should be 120
    delay = policy.GetDelay(6);
}

TEST(RetryPolicyTest, DelayBelowCapIsNotChanged)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(1);
    EXPECT_EQ(delay, basedelay);
    delay = policy.GetDelay(2);
    EXPECT_EQ(delay, std::chrono::milliseconds(20));
    delay = policy.GetDelay(3);
    EXPECT_EQ(delay, std::chrono::milliseconds(40));
}

TEST(RetryPolicyTest, VeryLargeRetryCountReturnsCap)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(10000);
    EXPECT_EQ(delay, policy.Delay_Cap);
}

TEST(RetryPolicyTest, ZeroRetryCountReturnsBaseDelay)
{
    RetryPolicy policy;
    policy.Base_Delay = std::chrono::milliseconds(10);
    auto basedelay = policy.Base_Delay;
    auto delay = policy.GetDelay(0);
    EXPECT_EQ(delay, basedelay);
}