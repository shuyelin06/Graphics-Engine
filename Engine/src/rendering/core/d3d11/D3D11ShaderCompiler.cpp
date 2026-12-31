#include "D3D11ShaderCompiler.h"

#include <assert.h>
#include <filesystem>
#include <optional>
#include <stdio.h>
#include <string.h>
#include <string_view>

#include "util/Logging.h"

namespace Engine
{
namespace Graphics
{

static const std::string cache_folder = "bin_shaders/";
static const std::string shader_folder = "shaders/";

struct IncludeTimestampInfo
{
    bool valid = false;
    std::optional<std::filesystem::file_time_type> latest_write_time;
};

static const char* ShaderTypeName(ShaderType type)
{
    switch (type)
    {
    case Vertex:
        return "VS";
    case Pixel:
        return "PS";
    }
    return "Unknown";
}

static std::string FormatPins(const std::vector<std::string>& pins)
{
    if (pins.empty())
        return "none";

    std::string result;
    for (size_t i = 0; i < pins.size(); ++i)
    {
        if (i > 0)
            result += ", ";
        result += pins[i];
    }
    return result;
}

static std::string_view TrimBlobMessage(ID3DBlob* blob)
{
    if (!blob || !blob->GetBufferPointer() || blob->GetBufferSize() == 0)
        return {};

    std::string_view text(static_cast<const char*>(blob->GetBufferPointer()),
                          blob->GetBufferSize());
    const size_t null_pos = text.find('\0');
    if (null_pos != std::string_view::npos)
        text = text.substr(0, null_pos);

    while (!text.empty() && (text.back() == '\n' || text.back() == '\r'))
        text.remove_suffix(1);
    return text;
}

static IncludeTimestampInfo GetLatestIncludeWriteTime()
{
    const std::filesystem::path include_dir =
        std::filesystem::path(shader_folder) / "include";

    std::error_code ec;
    if (!std::filesystem::exists(include_dir, ec))
    {
        if (ec)
        {
            PRINTLOG("Shader cache disabled: failed to inspect include "
                     "directory '{}': {}",
                     include_dir.string(), ec.message());
            return {false, std::nullopt};
        }
        return {true, std::nullopt};
    }

    std::optional<std::filesystem::file_time_type> latest_time;
    std::filesystem::recursive_directory_iterator it(include_dir, ec);
    if (ec)
    {
        PRINTLOG("Shader cache disabled: failed to iterate include directory "
                 "'{}': {}",
                 include_dir.string(), ec.message());
        return {false, std::nullopt};
    }

    for (const auto end = std::filesystem::recursive_directory_iterator();
         it != end; it.increment(ec))
    {
        if (ec)
        {
            PRINTLOG("Shader cache disabled: error iterating include "
                     "directory '{}': {}",
                     include_dir.string(), ec.message());
            return {false, std::nullopt};
        }

        const bool is_file = it->is_regular_file(ec);
        if (ec)
        {
            PRINTLOG("Shader cache disabled: failed to inspect include entry "
                     "'{}': {}",
                     it->path().string(), ec.message());
            return {false, std::nullopt};
        }
        if (!is_file)
            continue;

        const auto write_time = it->last_write_time(ec);
        if (ec)
        {
            PRINTLOG("Shader cache disabled: failed to read timestamp of "
                     "'{}': {}",
                     it->path().string(), ec.message());
            return {false, std::nullopt};
        }

        if (!latest_time.has_value() || write_time > *latest_time)
            latest_time = write_time;
    }

    return {true, latest_time};
}

D3D11ShaderCompiler::D3D11ShaderCompiler(ID3D11Device* _device)
{
    device = _device;
}
D3D11ShaderCompiler::~D3D11ShaderCompiler() = default;

// InitializeShaders:
// Creates all of the shaders usable by the engine. To create a shader, populate
// the ShaderConfig struct with data, and pass in an array of "pins" (defines).
// We can use pins to make one shader file usable for multiple different input
// types or configurations. Pass in NULL if there are no pins.
// For vertex shaders, an additional array of input layouts is needed.
struct ShaderConfig
{
    ShaderType shader_type;

    std::string_view shader_name; // Name of Shader in Engine

    std::string source_file; // Source File
    std::string entry_point; // Entrypoint Name

    // Input data semantics; only valid for vertex shaders
    std::vector<VertexDataStream> input_layout;
    // Pins
    std::vector<std::string> pins;
};

static const std::vector<ShaderConfig>& GetShaderConfigs()
{
    static const std::vector<ShaderConfig> shaders = {
        // DebugPoint:
        // Uses instancing to draw colored points in the scene. Only
        // available if the debug flag is flipped.
        {Vertex,
         "DebugPoint",
         "misc/DebugPointRenderer.hlsl",
         "vs_main",
         {PosXYZ_TexU, INSTANCE_ID},
         {}},
        {Pixel,
         "DebugPoint",
         "misc/DebugPointRenderer.hlsl",
         "ps_main",
         {},
         {}},
        // DebugLine:
        // Uses instancing to draw colored lines in the scene. Only
        // available if the debug flag is flipped.
        {Vertex,
         "DebugLine",
         "misc/DebugLineRenderer.hlsl",
         "vs_main",
         {PosXYZ_TexU, ColorRGBA},
         {}},
        {Pixel, "DebugLine", "misc/DebugLineRenderer.hlsl", "ps_main"},
        // ShadowMap Shader:
        // Takes vertex triangle data, as well as
        // matrix transforms and writes them to a light's shadow map (depth
        // buffer).
        {Vertex, "ShadowMap", "ShadowMap.hlsl", "vs_main", {PosXYZ_TexU}, {}},
        {Pixel, "ShadowMap", "ShadowMap.hlsl", "ps_main", {}, {}},
        // Terrain Shader:
        // Handles rendering of the scene's terrain.
        {Vertex,
         "Terrain",
         "V_Terrain.hlsl",
         "vsterrain_main",
         {PosXYZ_TexU, INSTANCE_ID},
         {}},
        {Pixel, "Terrain", "P_Terrain.hlsl", "psterrain_main", {}, {}},
        // Shadow:
        // Draws a mesh with dynamic lights enabled
        {Vertex,
         "ShadowShader",
         "ShadowShaderV.hlsl",
         "vs_main",
         {PosXYZ_TexU, NormXYZ_TexV, ColorRGBA},
         {}},
        {Pixel, "ShadowShader", "ShadowShaderP.hlsl", "ps_main", {}, {}},
        // Shadow (Textured):
        // Draws a mesh with dynamic lights enabled
        {Vertex,
         "TexturedMesh",
         "V_TexturedMesh.hlsl",
         "vs_main",
         {PosXYZ_TexU, NormXYZ_TexV, INSTANCE_ID},
         {}},
        {Vertex,
         "SkinnedMesh",
         "V_TexturedMesh.hlsl",
         "vs_main",
         {PosXYZ_TexU, NormXYZ_TexV, JOINTS, WEIGHTS, INSTANCE_ID},
         {"SKINNED_MESH"}},
        {Pixel, "TexturedMesh", "P_TexturedMesh.hlsl", "ps_main", {}, {}},
        // --- Post Processing Effects ---
        // Generic vertex shader for post process effects
        {Vertex,
         "PassthroughVS",
         "PassthroughVS.hlsl",
         "vs_main",
         {PosXYZ_TexU},
         {}},
        {Pixel, "PassthroughPS", "PassthroughPS.hlsl", "ps_main", {}, {}},
        {Pixel, "Sky", "Post_Abovewater.hlsl", "ps_main", {}, {}},
        {Pixel, "Underwater", "Post_Underwater.hlsl", "ps_main", {}, {}}
        // ...
    };

    return shaders;
}

bool D3D11ShaderCompiler::initializeShaders(bool allow_cache)
{
    assert(device != nullptr);

    VertexShaderStore vertex_shaders_new;
    PixelShaderStore pixel_shaders_new;

    const std::vector<ShaderConfig>& shaders = GetShaderConfigs();
    const IncludeTimestampInfo include_info = GetLatestIncludeWriteTime();

    bool success = true;
    size_t failed_count = 0;

    for (const ShaderConfig& config : shaders)
    {
        const bool compiled =
            (config.shader_type == Vertex)
                ? createVertexShader(config, include_info, allow_cache,
                                     vertex_shaders_new)
                : createPixelShader(config, include_info, allow_cache,
                                    pixel_shaders_new);

        if (!compiled)
        {
            success = false;
            failed_count++;
        }
    }

    if (success)
    {
        vertex_shaders = std::move(vertex_shaders_new);
        pixel_shaders = std::move(pixel_shaders_new);
        PRINTLOG("Shaders initialized ({} vertex, {} pixel)",
                 vertex_shaders.size(), pixel_shaders.size());
    }
    else
    {
        PRINTLOG("Shader initialization failed: {}/{} shaders failed to "
                 "compile",
                 failed_count, shaders.size());
    }

    return success;
}

bool D3D11ShaderCompiler::CheckAllShaders(bool allow_cache)
{
    D3D11ShaderCompiler compiler(nullptr);
    const std::vector<ShaderConfig>& shaders = GetShaderConfigs();
    const IncludeTimestampInfo include_info = GetLatestIncludeWriteTime();

    size_t failed_count = 0;
    for (const ShaderConfig& config : shaders)
    {
        ID3DBlob* blob = compiler.compileShaderBlob(
            config.shader_type, config, include_info, allow_cache);
        if (blob)
            blob->Release();
        else
            failed_count++;
    }

    const char* cache_mode = allow_cache ? "enabled" : "disabled";
    if (failed_count == 0)
    {
        PRINTLOG("Shader check passed: {}/{} shaders compiled (cache: {})",
                 shaders.size(), shaders.size(), cache_mode);
        return true;
    }

    PRINTLOG("Shader check failed: {}/{} shaders failed to compile (cache: {})",
             failed_count, shaders.size(), cache_mode);
    return false;
}

// ShaderIncludeHandler Class:
// Allows shaders to use the #include directive, by searching for the contents
// of the files as given by the directive.
// This class extends the ID3D11Include interface to do this.
class ShaderIncludeHandler : public ID3DInclude
{
  public:
    ShaderIncludeHandler() = default;
    ~ShaderIncludeHandler() = default;

    HRESULT Open(D3D_INCLUDE_TYPE include_type, // User or System Include
                 LPCSTR file_name,              // Included File Name
                 LPCVOID parent_data,           // Data Passed to Compiler
                 LPCVOID* data, // Output Data (Return to compiler)
                 UINT* size) noexcept override // Size of data
    {
        // This includer handler only supports user includes. Others (like
        // system includes) should be handled by the system itself.
        if (include_type == D3D_INCLUDE_LOCAL)
        {
            // Open file
            const std::string path =
                shader_folder + "include/" + std::string(file_name);
            FILE* file = fopen(path.c_str(), "rb");
            if (file == NULL)
            {
                PRINTLOG("Shader include file not found: {}", path);
                return HRESULT_FROM_WIN32(ERROR_FILE_NOT_FOUND);
            }

            // Read file size
            std::error_code ec;
            const auto raw_file_size = std::filesystem::file_size(path, ec);
            if (ec)
            {
                fclose(file);
                PRINTLOG("Failed to query size of shader include '{}': {}",
                         path, ec.message());
                return E_FAIL;
            }

            const UINT file_size = static_cast<UINT>(raw_file_size);
            uint8_t* read_data = new uint8_t[file_size];
            const size_t bytes_read = fread(read_data, 1, file_size, file);
            fclose(file);

            if (bytes_read != file_size)
            {
                delete[] read_data;
                PRINTLOG("Failed to read shader include '{}' ({}/{} bytes)",
                         path, bytes_read, file_size);
                return E_FAIL;
            }

            *size = file_size;
            *data = read_data;

            return S_OK;
        }
        else
            return E_NOTIMPL;
    }

    HRESULT Close(LPCVOID data) noexcept override
    {
        delete[] static_cast<const uint8_t*>(data);
        return S_OK;
    }
};

// GetVertexShader:
// Returns a vertex shader by a given slot, which internally
// indexes an array.
D3D11VertexShader* D3D11ShaderCompiler::getVertexShader(const char* name)
{
    auto iter = vertex_shaders.find(name);
    if (iter != vertex_shaders.end())
        return iter->second.get();
    else
        return nullptr;
}

// GetPixelShader:
// Returns a pixel shader by a given slot, which internally
// indexes an array.
D3D11PixelShader* D3D11ShaderCompiler::getPixelShader(const char* name)
{
    auto iter = pixel_shaders.find(name);
    if (iter != pixel_shaders.end())
        return iter->second.get();
    else
        return nullptr;
}

// CompileShaderBlob:
// Compiles a file into a shader blob. Used in the creation of vertex
// and pixel shaders.
ID3DBlob*
D3D11ShaderCompiler::compileShaderBlob(ShaderType type,
                                       const ShaderConfig& config,
                                       const IncludeTimestampInfo& include_info,
                                       bool allow_cache)
{
    ID3DBlob* compiled_blob = NULL;

    // Generate path to shader file
    const std::string shader_path = shader_folder + config.source_file;
    const std::wstring shader_path_w =
        std::wstring(shader_path.begin(), shader_path.end());

    std::error_code ec;
    if (!std::filesystem::exists(shader_path, ec) || ec)
    {
        PRINTLOG("Shader source file not found [{} '{}']: {} (entry: {}, "
                 "pins: {})",
                 ShaderTypeName(type), config.shader_name, shader_path,
                 config.entry_point, FormatPins(config.pins));
        return nullptr;
    }

    std::string cached_blob_path =
        cache_folder + config.source_file + "--" + config.entry_point;
    if (!config.pins.empty())
    {
        for (const std::string& pin : config.pins)
        {
            cached_blob_path += ", " + pin;
        }
    }
    const std::wstring cached_blob_path_w =
        std::wstring(cached_blob_path.begin(), cached_blob_path.end());

    if (allow_cache && include_info.valid &&
        std::filesystem::exists(cached_blob_path, ec) && !ec)
    {
        // If the blob was last modified after both the shader source and all
        // shader includes, then it is up-to-date and we don't need to
        // recompile.
        const auto blob_last_modified =
            std::filesystem::last_write_time(cached_blob_path, ec);
        std::error_code shader_ec;
        const auto shader_last_modified =
            std::filesystem::last_write_time(shader_path, shader_ec);

        if (!ec && !shader_ec)
        {
            auto latest_source_modified = shader_last_modified;
            if (include_info.latest_write_time.has_value() &&
                *include_info.latest_write_time > latest_source_modified)
            {
                latest_source_modified = *include_info.latest_write_time;
            }

            if (blob_last_modified >= latest_source_modified)
            {
                const HRESULT read_result = D3DReadFileToBlob(
                    cached_blob_path_w.c_str(), &compiled_blob);

                if (SUCCEEDED(read_result) && compiled_blob != NULL)
                    return compiled_blob;

                if (compiled_blob != NULL)
                {
                    compiled_blob->Release();
                    compiled_blob = NULL;
                }
            }
        }
    }

    // Check if the blob has already been compiled before.
    // Initialize compiler settings
    ID3DInclude* include_settings = new ShaderIncludeHandler();
    const char* compiler_target = "";
    const UINT flags = 0 | D3DCOMPILE_DEBUG | D3DCOMPILE_ENABLE_STRICTNESS;

    switch (type)
    {
    case Vertex:
        compiler_target = "vs_5_0";
        break;

    case Pixel:
        compiler_target = "ps_5_0";
        break;
    }

    // Parse the pins. These are defines that can enable / disable portions of
    // the shader code.
    D3D_SHADER_MACRO* macros = NULL;

    if (!config.pins.empty())
    {
        shader_macros.clear();

        const std::vector<std::string>& pins = config.pins;
        for (const std::string& pin : pins)
        {
            D3D_SHADER_MACRO macro;
            macro.Name = pin.c_str();
            macro.Definition = NULL;
            shader_macros.push_back(macro);
        }

        shader_macros.push_back({NULL, NULL});
        macros = shader_macros.data();
    }

    ID3DBlob* error_blob = NULL;

    // Compile blob
    HRESULT result =
        D3DCompileFromFile(shader_path_w.c_str(), macros, include_settings,
                           config.entry_point.c_str(), compiler_target, flags,
                           0, &compiled_blob, &error_blob);

    delete include_settings;

    // Error handling
    if (FAILED(result))
    {
        PRINTLOG("Shader compile failed [{} '{}']: {} (entry: {}, target: {}, "
                 "pins: {}, HRESULT: 0x{:08X})",
                 ShaderTypeName(type), config.shader_name, shader_path,
                 config.entry_point, compiler_target, FormatPins(config.pins),
                 static_cast<uint32_t>(result));

        if (error_blob)
        {
            const std::string_view message = TrimBlobMessage(error_blob);
            if (!message.empty())
                PRINTLOG("{}", message);
            error_blob->Release();
        }
        // Release shader blob if allocated
        if (compiled_blob)
        {
            compiled_blob->Release();
        }

        return nullptr;
    }

    // Log and release compiler warnings if present
    if (error_blob)
    {
        const std::string_view warnings = TrimBlobMessage(error_blob);
        if (!warnings.empty())
        {
            PRINTLOG("Shader compile warnings [{} '{}']: {} (entry: {}, "
                     "pins: {})\n{}",
                     ShaderTypeName(type), config.shader_name, shader_path,
                     config.entry_point, FormatPins(config.pins), warnings);
        }
        error_blob->Release();
    }

    // Cache blob so that we don't have to recompile in the future
    const std::filesystem::path cache_parent =
        std::filesystem::path(cached_blob_path).parent_path();
    if (!cache_parent.empty())
    {
        std::error_code dir_ec;
        std::filesystem::create_directories(cache_parent, dir_ec);
        if (dir_ec)
        {
            PRINTLOG("Failed to create shader cache directory '{}': {}",
                     cache_parent.string(), dir_ec.message());
        }
    }

    const HRESULT write_result =
        D3DWriteBlobToFile(compiled_blob, cached_blob_path_w.c_str(), true);
    if (FAILED(write_result))
    {
        PRINTLOG("Failed to write shader cache blob '{}' (HRESULT: 0x{:08X})",
                 cached_blob_path, static_cast<uint32_t>(write_result));
    }

    return compiled_blob;
}

bool D3D11ShaderCompiler::createVertexShader(
    const ShaderConfig& config,
    const IncludeTimestampInfo& include_info,
    bool allow_cache,
    VertexShaderStore& store)
{
    // Obtain shader blob
    ID3DBlob* shader_blob =
        compileShaderBlob(Vertex, config, include_info, allow_cache);
    if (!shader_blob)
        return false;

    // Create input layout for vertex shader. We do this by parsing the streams
    // that the shader will use into the corresponding input data format.
    ID3D11InputLayout* inputLayout = NULL;

    std::vector<D3D11_INPUT_ELEMENT_DESC> input_desc;

    for (const VertexDataStream& stream : config.input_layout)
    {
        D3D11_INPUT_ELEMENT_DESC desc;

        switch (stream)
        {
        case PosXYZ_TexU:
            desc = {"PosXYZ_TexU",
                    0,
                    DXGI_FORMAT_R32G32B32A32_FLOAT,
                    PosXYZ_TexU,
                    0,
                    D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;
        case NormXYZ_TexV:
            desc = {"NormXYZ_TexV",
                    0,
                    DXGI_FORMAT_R32G32B32A32_FLOAT,
                    NormXYZ_TexV,
                    0,
                    D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;
        case ColorRGBA:
            desc = {"ColorRGBA",
                    0,
                    DXGI_FORMAT_R32G32B32A32_FLOAT,
                    ColorRGBA,
                    0,
                    D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;

        // Joints ID Stream:
        // A buffer of integers, which index a joint array for the asset.
        // This array tells us what joints influence a mesh in an asset.
        case JOINTS:
            desc = {"JOINTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT,
                    JOINTS,   0, D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;
        // Weights ID Stream:
        // A buffer of floats, telling us how much a joint influences a vertex.
        case WEIGHTS:
            desc = {"WEIGHTS", 0, DXGI_FORMAT_R32G32B32A32_FLOAT,
                    WEIGHTS,   0, D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;

        // Instance ID Stream:
        // A buffer of instance IDs, which can be used in instance rendering
        case INSTANCE_ID:
            desc = {"SV_InstanceID",
                    0,
                    DXGI_FORMAT_R32_UINT,
                    INSTANCE_ID,
                    0,
                    D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;

        // Vertex ID Stream:
        // A buffer of vertex IDs, which can be used in vertex pulling
        case VERTEX_ID:
            desc = {"SV_VertexID",
                    0,
                    DXGI_FORMAT_R32_UINT,
                    VERTEX_ID,
                    0,
                    D3D11_INPUT_PER_VERTEX_DATA,
                    0};
            break;
        }

        input_desc.push_back(desc);
    }

    const HRESULT layout_result =
        device->CreateInputLayout(input_desc.data(), (UINT)input_desc.size(),
                                  shader_blob->GetBufferPointer(),
                                  shader_blob->GetBufferSize(), &inputLayout);
    if (FAILED(layout_result) || !inputLayout)
    {
        PRINTLOG("Failed to create input layout for vertex shader '{}' ({}, "
                 "HRESULT: 0x{:08X})",
                 config.shader_name, config.source_file,
                 static_cast<uint32_t>(layout_result));
        shader_blob->Release();
        return false;
    }

    // Create vertex shader
    ID3D11VertexShader* vertexShader = NULL;
    const HRESULT vs_result = device->CreateVertexShader(
        shader_blob->GetBufferPointer(), shader_blob->GetBufferSize(), NULL,
        &vertexShader);
    if (FAILED(vs_result) || !vertexShader)
    {
        PRINTLOG("Failed to create vertex shader '{}' ({}, HRESULT: 0x{:08X})",
                 config.shader_name, config.source_file,
                 static_cast<uint32_t>(vs_result));
        inputLayout->Release();
        shader_blob->Release();
        return false;
    }

    shader_blob->Release(); // Free shader blob memory

    // Create my vertex shader
    store[config.shader_name] =
        std::make_unique<D3D11VertexShader>(vertexShader, inputLayout);

    return true;
}

// CreatePixelShader:
// Creates a pixel shader and adds it to the array of pixel shaders
bool D3D11ShaderCompiler::createPixelShader(
    const ShaderConfig& config,
    const IncludeTimestampInfo& include_info,
    bool allow_cache,
    PixelShaderStore& store)
{
    assert(config.input_layout.empty());

    // Obtain shader blob
    ID3DBlob* shader_blob =
        compileShaderBlob(Pixel, config, include_info, allow_cache);
    if (!shader_blob)
        return false;

    // Create pixel shader
    ID3D11PixelShader* pixelShader = NULL;
    const HRESULT ps_result = device->CreatePixelShader(
        shader_blob->GetBufferPointer(), shader_blob->GetBufferSize(), NULL,
        &pixelShader);
    if (FAILED(ps_result) || !pixelShader)
    {
        PRINTLOG("Failed to create pixel shader '{}' ({}, HRESULT: 0x{:08X})",
                 config.shader_name, config.source_file,
                 static_cast<uint32_t>(ps_result));
        shader_blob->Release();
        return false;
    }

    // Free shader blob memory
    shader_blob->Release();

    store[config.shader_name] = std::make_unique<D3D11PixelShader>(pixelShader);

    return true;
}

} // namespace Graphics
} // namespace Engine