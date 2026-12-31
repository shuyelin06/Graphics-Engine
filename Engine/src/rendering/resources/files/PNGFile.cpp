#include "PNGFile.h"

#include <assert.h>
#include <filesystem>
#include <vector>

// The PNGFile uses the lodepng library to read PNG files.
// See https://github.com/lvandeve/lodepng
#include "lodepng/lodepng.h"
#include "util/Logging.h"

#define SUCCESS 1
#define FAILURE 0

namespace Engine
{
namespace Graphics
{
bool PNGFile::ReadPNGData(DataType type,
                          const std::vector<uint8_t>& data,
                          TextureBuilder& builder)
{
    // Run lodepng to decode my png file
    std::vector<uint8_t> image;
    unsigned int width, height;
    unsigned int error = lodepng::decode(image, width, height, data);
    if (error)
        return false;

    // Parse content of image into a format the engine can use. lodepng
    // automatically converts the PNG into RGBA values.
    switch (type)
    {
    case DataType::kAlbedo:
        builder.reset(width, height, TextureLayout::R8G8B8A8_UNORM);
        break;
    case DataType::kDisplacement:
        builder.reset(width, height, TextureLayout::R32_FLOAT);
        break;
    default:
        assert(false && "Unsupported data type");
        return false;
        break;
    }

    TextureColor texelOut;
    uint8_t pixelData[4] = {};

    for (int y = 0; y < height; y++)
    {
        for (int x = 0; x < width; x++)
        {
            const unsigned int index = (y * width + x) * 4;
            memcpy(&pixelData, &image[index], 4 * sizeof(uint8_t));

            if (type == DataType::kAlbedo)
            {
                TextureColor::UNormR8G8B8A8& rgba =
                    texelOut.asType<TextureColor::UNormR8G8B8A8>();
                memcpy(&rgba.r, pixelData, 4 * sizeof(uint8_t));
            } // TODO: This does not preserve the original data well as we are forcing decoding into 8 bits.
            else if (type == DataType::kDisplacement)
            {
                TextureColor::FloatR32& f =
                    texelOut.asType<TextureColor::FloatR32>();
                f.r = pixelData[0] / 255.f;
                assert(f.r > 0.f);
            }

            builder.setColor(x, y, texelOut);
        }
    }

    return true;
}

bool PNGFile::WritePNG(const std::string& filePath,
                       uint32_t width,
                       uint32_t height,
                       const std::vector<uint8_t>& rgbaData)
{
    const size_t expectedSize =
        static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
    if (width == 0 || height == 0 || rgbaData.size() != expectedSize)
    {
        PRINTLOG("PNGFile::WritePNG failed for '{}': invalid buffer size {} "
                 "(expected {} for {}x{})",
                 filePath, rgbaData.size(), expectedSize, width, height);
        return false;
    }

    const std::filesystem::path outputPath(filePath);
    if (outputPath.has_parent_path())
    {
        std::error_code ec;
        std::filesystem::create_directories(outputPath.parent_path(), ec);
        if (ec)
        {
            PRINTLOG("PNGFile::WritePNG failed to create directory '{}': {}",
                     outputPath.parent_path().string(), ec.message());
            return false;
        }
    }

    const unsigned int error =
        lodepng::encode(filePath, rgbaData, width, height);
    if (error != 0)
    {
        PRINTLOG("PNGFile::WritePNG failed for '{}': {}", filePath,
                 lodepng_error_text(error));
        return false;
    }

    return true;
}

} // namespace Graphics
} // namespace Engine