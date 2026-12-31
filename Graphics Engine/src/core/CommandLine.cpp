#include "CommandLine.h"

#include <cwctype>
#include <limits>
#include <string_view>

#include "rendering/core/d3d11/D3D11ShaderCompiler.h"
#include "util/Logging.h"

namespace Engine
{
namespace CommandLine
{
namespace
{
std::string NarrowAscii(std::wstring_view wide)
{
    std::string out;
    out.reserve(wide.size());
    for (wchar_t ch : wide)
    {
        out.push_back(ch >= 0 && ch <= 127 ? static_cast<char>(ch) : '?');
    }
    return out;
}

std::vector<std::wstring> Tokenize(const wchar_t* cmdLine)
{
    std::vector<std::wstring> tokens;
    if (!cmdLine)
        return tokens;

    const wchar_t* p = cmdLine;
    while (*p != L'\0')
    {
        while (*p != L'\0' && std::iswspace(*p))
            ++p;
        if (*p == L'\0')
            break;

        std::wstring token;
        bool in_quotes = false;
        while (*p != L'\0')
        {
            if (*p == L'"')
            {
                in_quotes = !in_quotes;
                ++p;
            }
            else if (!in_quotes && std::iswspace(*p))
            {
                break;
            }
            else
            {
                token.push_back(*p);
                ++p;
            }
        }
        tokens.push_back(std::move(token));
    }

    return tokens;
}

bool ParsePositiveUInt64(std::wstring_view text, uint64_t& outValue)
{
    if (text.empty())
        return false;

    uint64_t value = 0;
    for (wchar_t ch : text)
    {
        if (ch < L'0' || ch > L'9')
            return false;

        const uint64_t digit = static_cast<uint64_t>(ch - L'0');
        if (value > ((std::numeric_limits<uint64_t>::max)() - digit) / 10)
            return false;
        value = value * 10 + digit;
    }

    if (value == 0)
        return false;

    outValue = value;
    return true;
}
} // namespace

CommandLineArgs Parse(const wchar_t* cmdLine)
{
    CommandLineArgs args;
    const std::vector<std::wstring> tokens = Tokenize(cmdLine);

    for (size_t i = 0; i < tokens.size(); ++i)
    {
        const std::wstring& token = tokens[i];
        if (token == L"--check-shaders")
        {
            args.check_shaders = true;
        }
        else if (token == L"--no-cache")
        {
            args.no_shader_cache = true;
        }
        else if (token == L"--frames" || token.rfind(L"--frames=", 0) == 0)
        {
            std::wstring_view value_text;
            if (token == L"--frames")
            {
                if (i + 1 >= tokens.size())
                {
                    args.parse_errors.push_back(
                        "--frames requires a positive integer value");
                    continue;
                }
                value_text = tokens[++i];
            }
            else
            {
                value_text = std::wstring_view(token).substr(9);
            }

            uint64_t frame_count = 0;
            if (ParsePositiveUInt64(value_text, frame_count))
            {
                args.max_frames = frame_count;
            }
            else
            {
                args.parse_errors.push_back(
                    "Invalid --frames value (expected positive integer): " +
                    NarrowAscii(value_text));
            }
        }
        else if (token == L"--capture" || token.rfind(L"--capture=", 0) == 0)
        {
            std::wstring_view path_text;
            if (token == L"--capture")
            {
                if (i + 1 >= tokens.size())
                {
                    args.parse_errors.push_back(
                        "--capture requires an output file path");
                    continue;
                }
                path_text = tokens[++i];
            }
            else
            {
                path_text = std::wstring_view(token).substr(10);
            }

            if (path_text.empty())
            {
                args.parse_errors.push_back(
                    "--capture requires a non-empty output file path");
            }
            else
            {
                args.capture_path = NarrowAscii(path_text);
            }
        }
        else
        {
            args.unknown_args.push_back(NarrowAscii(token));
        }
    }

    return args;
}

std::optional<int> ProcessEarlyCommands(const CommandLineArgs& args)
{
    for (const std::string& unknown : args.unknown_args)
    {
        PRINTLOG("Unknown command-line argument: {}", unknown);
    }

    if (!args.parse_errors.empty())
    {
        for (const std::string& err : args.parse_errors)
        {
            PRINTLOG("Command-line error: {}", err);
        }
        return 1;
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
