#pragma once

#include <optional>
#include <string>
#include <vector>

namespace Engine
{

struct CommandLineArgs
{
    bool check_shaders = false;
    bool no_shader_cache = false;
    std::vector<std::string> unknown_args;
};

namespace CommandLine
{

// Parse a Win32 command-line string (pCmdLine) into structured options.
CommandLineArgs Parse(const wchar_t* cmdLine);

// Handle standalone/headless CLI commands that exit early without launching
// the engine window. Returns an exit code if handled, or std::nullopt to
// continue normal startup.
std::optional<int> ProcessEarlyCommands(const CommandLineArgs& args);

} // namespace CommandLine

} // namespace Engine
