#include "CommandLine.h"

#include <sstream>

#include "rendering/core/d3d11/D3D11ShaderCompiler.h"
#include "util/Logging.h"

namespace Engine
{
namespace CommandLine
{
namespace
{
std::string NarrowAscii(const std::wstring& wide)
{
    std::string out;
    out.reserve(wide.size());
    for (wchar_t ch : wide)
    {
        out.push_back(ch >= 0 && ch <= 127 ? static_cast<char>(ch) : '?');
    }
    return out;
}
} // namespace

CommandLineArgs Parse(const wchar_t* cmdLine)
{
    CommandLineArgs args;
    if (!cmdLine || cmdLine[0] == L'\0')
        return args;

    std::wistringstream stream(cmdLine);
    std::wstring token;
    while (stream >> token)
    {
        if (token == L"--check-shaders")
            args.check_shaders = true;
        else if (token == L"--no-cache")
            args.no_shader_cache = true;
        else
            args.unknown_args.push_back(NarrowAscii(token));
    }

    return args;
}

std::optional<int> ProcessEarlyCommands(const CommandLineArgs& args)
{
    for (const std::string& unknown : args.unknown_args)
    {
        PRINTLOG("Unknown command-line argument: {}", unknown);
    }

    if (args.check_shaders)
    {
        const bool ok =
            Graphics::D3D11ShaderCompiler::CheckAllShaders(!args.no_shader_cache);
        return ok ? 0 : 1;
    }

    return std::nullopt;
}

} // namespace CommandLine
} // namespace Engine
