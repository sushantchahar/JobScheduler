cmake_minimum_required(VERSION 3.20)
project(JobScheduler)
set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

option(ENABLE_TSAN "Build with ThreadSanitizer" OFF)
if (ENABLE_TSAN)
    if (NOT CMAKE_CXX_COMPILER_ID MATCHES "GNU|Clang")
        message(FATAL_ERROR "ThreadSanitizer needs GCC OR Clang (use WSL or CI, not MSVC/MinGW)")
    endif ()
    add_compile_options(-fsanitize=thread -g -O1 -fno-omit-frame-pointer)
    add_link_options(-fsanitize=thread)
endif ()

# Enable compiler warnings for targets. Exclude googletests as warnings are for only the code which ownership is ours
add_library(JobSchedulerWarnings INTERFACE)
if (MSVC)
    target_compile_options(JobSchedulerWarnings INTERFACE /W4 /permissive-)
else ()
    target_compile_options(JobSchedulerWarnings INTERFACE -Wall -Wextra -Wpedantic)
endif ()

option(JOBSCHEDULER_WARNINGS_AS_ERRORS "Treat warnings as errors" OFF)
if(JOBSCHEDULER_WARNINGS_AS_ERRORS)
    if(MSVC)
        target_compile_options(JobSchedulerWarnings INTERFACE /WX)
    else()
        target_compile_options(JobSchedulerWarnings INTERFACE -Werror)
    endif()
endif()

add_library(JobScheduler STATIC
        src/Job.cpp
        src/JobState.cpp
        src/Error.cpp
        src/JobQueue.cpp
        src/Scheduler.cpp
        src/JobHandle.cpp
        src/WorkerPool.cpp
        src/JobExecution.cpp
        src/RetryPolicy.cpp
) # command, make the project as a static library and need at least one source file to compile

target_include_directories(JobScheduler PUBLIC ${CMAKE_CURRENT_SOURCE_DIR}/include/) # command, makes the JobScheduler as a public directory to include headers using same name

# creating a executable for demo app
add_executable(Demo app/Demo.cpp)
target_link_libraries(Demo PRIVATE JobScheduler)

# Fetch GoogleTest
include(FetchContent)
FetchContent_Declare(
        googletest
        GIT_REPOSITORY https://github.com/google/googletest.git
        GIT_TAG v1.14.0
)

#Windows only:- settings applied to MSVC based compilers
set(gtest_force_shared_crt ON CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(googletest)

# Add test executables
add_executable(Tests
    tests/JobIdTest.cpp
    tests/JobStateTest.cpp
    tests/JobTest.cpp
    tests/PriorityTest.cpp
    tests/ErrorTest.cpp
    tests/ResultTest.cpp
    tests/JobQueueTest.cpp
    tests/SchedulerTest.cpp
    tests/WorkerPoolTest.cpp
    tests/SchedulerConcurrencyTest.cpp
    tests/SchedulerStressTest.cpp
    tests/RetryPolicyTest.cpp
    tests/JobRetryTest.cpp
)

# Link test executable with library and GTest
target_link_libraries(Tests PRIVATE JobScheduler GTest::gtest_main)

# Linking all targets with JobSchedulerWarnings
target_link_libraries(JobScheduler PRIVATE JobSchedulerWarnings)
target_link_libraries(Demo PRIVATE JobSchedulerWarnings)
target_link_libraries(Tests PRIVATE JobSchedulerWarnings)

# Enable ctest
enable_testing()
include(GoogleTest)
gtest_discover_tests(Tests)