#include "pch.h"

#include <atomic>
#include <filesystem>
#include <fstream>
#include <regex>
#include <set>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

#include "util/Logging.h"

namespace
{

class LoggingTest : public ::testing::Test
{
  protected:
    std::filesystem::path testDir;
    std::filesystem::path logFile;
    bool initialized = false;

    void InitLog(const std::filesystem::path& path)
    {
        Logging::InitializeLogging(path.string());
        initialized = true;
    }

    void ShutdownLog()
    {
        if (initialized)
        {
            Logging::ShutdownLogging();
            initialized = false;
        }
    }

    void SetUp() override
    {
        const auto* info =
            ::testing::UnitTest::GetInstance()->current_test_info();
        const std::string uniqueName =
            std::string("GraphicsEngine_LoggingTest_") + info->test_case_name() +
            "_" + info->name();
        testDir = std::filesystem::temp_directory_path() / uniqueName;
        std::filesystem::remove_all(testDir);
        std::filesystem::create_directories(testDir);
        logFile = testDir / "test.log";
    }

    void TearDown() override
    {
        ShutdownLog();
        std::error_code ec;
        std::filesystem::remove_all(testDir, ec);
    }

    static std::vector<std::string> ReadLines(const std::filesystem::path& path)
    {
        std::ifstream in(path);
        std::vector<std::string> lines;
        std::string line;
        while (std::getline(in, line))
        {
            if (!line.empty() && line.back() == '\r')
                line.pop_back();
            lines.push_back(line);
        }
        return lines;
    }
    static std::string StripAndVerifyTimestamp(const std::string& line)
    {
        static const std::regex kTimestampPrefix(
            R"(^\[\d{2}:\d{2}:\d{2}\.\d{3}\] )");
        std::smatch match;
        EXPECT_TRUE(std::regex_search(line, match, kTimestampPrefix))
            << "Missing/invalid timestamp prefix in line: " << line;
        return match.ready() && !match.empty() ? line.substr(match.length())
                                               : line;
    }

    static void ExpectSessionStartLine(const std::string& line)
    {
        static const std::regex kSessionStart(
            R"(^=== Session Started \(\d{4}-\d{2}-\d{2}\) ===$)");
        const std::string body = StripAndVerifyTimestamp(line);
        EXPECT_TRUE(std::regex_match(body, kSessionStart))
            << "Unexpected session start line: " << line;
    }

    static void ExpectSessionEndLine(const std::string& line)
    {
        EXPECT_EQ(StripAndVerifyTimestamp(line), "=== Session Ended ===");
    }
};

TEST_F(LoggingTest, LoggingBeforeInitializeIsNoOp)
{
    EXPECT_NO_FATAL_FAILURE(Logging::LogString("before init"));
    EXPECT_NO_FATAL_FAILURE(PRINTLOG("formatted before init: {}", 123));
    EXPECT_FALSE(std::filesystem::exists(logFile));
}

TEST_F(LoggingTest, LogsPlainAndFormattedMessagesWithTimestampsAndSessionMarkers)
{
    InitLog(logFile);

    Logging::LogString("plain message");
    PRINTLOG("no args");
    PRINTLOG("int={}, float={:.2f}, str={}", 42, 3.14159f, "hello");
    PRINTLOG("");

    ShutdownLog();

    const auto lines = ReadLines(logFile);
    ASSERT_EQ(lines.size(), 6u);
    ExpectSessionStartLine(lines[0]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[1]), "plain message");
    EXPECT_EQ(StripAndVerifyTimestamp(lines[2]), "no args");
    EXPECT_EQ(StripAndVerifyTimestamp(lines[3]),
              "int=42, float=3.14, str=hello");
    EXPECT_EQ(StripAndVerifyTimestamp(lines[4]), "");
    ExpectSessionEndLine(lines[5]);
}

TEST_F(LoggingTest, MacroWorksInUnbracedIfElse)
{
    InitLog(logFile);

    const bool takeElse = true;
    if (!takeElse)
        PRINTLOG("then branch");
    else
        PRINTLOG("else branch {}", 2);

    ShutdownLog();

    const auto lines = ReadLines(logFile);
    ASSERT_EQ(lines.size(), 3u);
    ExpectSessionStartLine(lines[0]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[1]), "else branch 2");
    ExpectSessionEndLine(lines[2]);
}

TEST_F(LoggingTest, FlushesBeforeShutdown)
{
    InitLog(logFile);

    PRINTLOG("must be visible immediately: {}", 7);

    // Read while logger is still open to verify flush-on-write behavior.
    const auto lines = ReadLines(logFile);
    ASSERT_EQ(lines.size(), 2u);
    ExpectSessionStartLine(lines[0]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[1]),
              "must be visible immediately: 7");
}

TEST_F(LoggingTest, LoggingAfterShutdownIsNoOp)
{
    InitLog(logFile);
    PRINTLOG("before shutdown");
    ShutdownLog();

    EXPECT_NO_FATAL_FAILURE(Logging::LogString("after shutdown"));
    EXPECT_NO_FATAL_FAILURE(PRINTLOG("formatted after shutdown: {}", 99));

    const auto lines = ReadLines(logFile);
    ASSERT_EQ(lines.size(), 3u);
    ExpectSessionStartLine(lines[0]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[1]), "before shutdown");
    ExpectSessionEndLine(lines[2]);
}

TEST_F(LoggingTest, AppendsAcrossSessions)
{
    InitLog(logFile);
    PRINTLOG("session 1");
    ShutdownLog();

    InitLog(logFile);
    PRINTLOG("session 2");
    ShutdownLog();

    const auto lines = ReadLines(logFile);
    ASSERT_EQ(lines.size(), 6u);
    ExpectSessionStartLine(lines[0]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[1]), "session 1");
    ExpectSessionEndLine(lines[2]);
    ExpectSessionStartLine(lines[3]);
    EXPECT_EQ(StripAndVerifyTimestamp(lines[4]), "session 2");
    ExpectSessionEndLine(lines[5]);
}

TEST_F(LoggingTest, InvalidFilePathIsGracefulNoOp)
{
    const auto badPath = testDir / "missing_subdir" / "cannot_open.log";
    InitLog(badPath);

    EXPECT_NO_FATAL_FAILURE(Logging::LogString("should not crash"));
    EXPECT_NO_FATAL_FAILURE(PRINTLOG("also safe: {}", 1));
    EXPECT_NO_FATAL_FAILURE(ShutdownLog());

    EXPECT_FALSE(std::filesystem::exists(badPath));
}

TEST_F(LoggingTest, ConcurrentThreadsDoNotDropOrInterleaveLines)
{
    constexpr int kNumThreads = 8;
    constexpr int kMessagesPerThread = 50;

    InitLog(logFile);

    std::atomic<bool> startFlag{false};
    std::vector<std::thread> workers;
    workers.reserve(kNumThreads);

    for (int t = 0; t < kNumThreads; ++t)
    {
        workers.emplace_back([t, &startFlag]() {
            while (!startFlag.load(std::memory_order_acquire))
            {
                std::this_thread::yield();
            }
            for (int i = 0; i < kMessagesPerThread; ++i)
            {
                PRINTLOG("thread={}:msg={}", t, i);
            }
        });
    }

    startFlag.store(true, std::memory_order_release);
    for (auto& w : workers)
    {
        w.join();
    }

    ShutdownLog();

    const auto lines = ReadLines(logFile);
    const size_t expectedMessages =
        static_cast<size_t>(kNumThreads * kMessagesPerThread);
    ASSERT_EQ(lines.size(), expectedMessages + 2u);
    ExpectSessionStartLine(lines.front());
    ExpectSessionEndLine(lines.back());

    std::set<std::string> seen;
    for (size_t idx = 1; idx + 1 < lines.size(); ++idx)
    {
        seen.insert(StripAndVerifyTimestamp(lines[idx]));
    }
    EXPECT_EQ(seen.size(), expectedMessages);

    for (int t = 0; t < kNumThreads; ++t)
    {
        for (int i = 0; i < kMessagesPerThread; ++i)
        {
            const std::string expected =
                std::format("thread={}:msg={}", t, i);
            EXPECT_TRUE(seen.contains(expected)) << "Missing: " << expected;
        }
    }
}

} // namespace
