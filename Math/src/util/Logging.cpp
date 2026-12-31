#include "include/util/Logging.h"

#include <assert.h>
#include <chrono>
#include <ctime>
#include <format>
#include <fstream>
#include <mutex>

namespace Logging
{
namespace
{
std::tm GetLocalTime(std::chrono::system_clock::time_point now)
{
    const std::time_t tt = std::chrono::system_clock::to_time_t(now);
    std::tm localTm{};
    localtime_s(&localTm, &tt);
    return localTm;
}

std::string FormatShortTimestamp(std::chrono::system_clock::time_point now)
{
    const std::tm localTm = GetLocalTime(now);
    const auto ms = std::chrono::duration_cast<std::chrono::milliseconds>(
                        now.time_since_epoch()) %
                    1000;
    return std::format("{:02d}:{:02d}:{:02d}.{:03d}", localTm.tm_hour,
                       localTm.tm_min, localTm.tm_sec,
                       static_cast<int>(ms.count()));
}

std::string FormatDate(std::chrono::system_clock::time_point now)
{
    const std::tm localTm = GetLocalTime(now);
    return std::format("{:04d}-{:02d}-{:02d}", localTm.tm_year + 1900,
                       localTm.tm_mon + 1, localTm.tm_mday);
}
} // namespace

class LoggingHandler
{
  public:
    LoggingHandler(const std::string& filePath);
    ~LoggingHandler() = default;

    void logToFile(const std::string& message);

  private:
    std::ofstream outFile;
    std::mutex fileLock;
};

// Open file in truncate mode so each session starts with a fresh log
LoggingHandler::LoggingHandler(const std::string& filePath)
    : outFile(filePath, std::ios::out | std::ios::trunc)
    , fileLock()
{
}

void LoggingHandler::logToFile(const std::string& message)
{
    std::scoped_lock<std::mutex> lock(fileLock);

    if (!outFile)
        return;

    const auto now = std::chrono::system_clock::now();
    // Prepend short local timestamp + new line + output buffer flush
    outFile << '[' << FormatShortTimestamp(now) << "] " << message << std::endl;
}

static LoggingHandler* gLogHandler = nullptr;

void InitializeLogging(const std::string& logFilePath)
{
    if (gLogHandler)
    {
        assert(false && "Logging Already Initialized but Initialized Again");
        return;
    }

    gLogHandler = new LoggingHandler(logFilePath);
    const auto now = std::chrono::system_clock::now();
    gLogHandler->logToFile(
        std::format("=== Session Started ({}) ===", FormatDate(now)));
}

void ShutdownLogging()
{
    if (!gLogHandler)
    {
        assert(false && "Logging Not Initialized but Shutdown Called");
        return;
    }

    gLogHandler->logToFile("=== Session Ended ===");
    delete gLogHandler;
    gLogHandler = nullptr;
}

void LogString(const std::string& str)
{
    if (!gLogHandler)
        return;

    gLogHandler->logToFile(str);
}

} // namespace Logging