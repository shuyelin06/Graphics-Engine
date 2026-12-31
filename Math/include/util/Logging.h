#pragma once

#include <format>
#include <string>

#define ENABLE_LOGGING

namespace Logging
{
// Must be called on the main thread, before the application starts
void InitializeLogging(const std::string& logFilePath);

// Must be called on the main thread, during application shutdown
void ShutdownLogging();

// Thread Safe.
void LogString(const std::string& str);
template <typename... Args>
void LogFormattedString(std::format_string<Args...> fmt, Args&&... args)
{
    // Use std::format to format into std::string and pass to Logger
    const std::string logMessage =
        std::format(fmt, std::forward<Args>(args)...);
    LogString(logMessage);
}

} // namespace Logging

#if defined(ENABLE_LOGGING)
#define PRINTLOG(...)                                                          \
    do                                                                         \
    {                                                                          \
        Logging::LogFormattedString(__VA_ARGS__);                              \
    } while (false)
#else
#define PRINTLOG(...) ((void) 0)
#endif