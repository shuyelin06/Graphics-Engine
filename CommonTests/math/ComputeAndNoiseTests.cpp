#include "pch.h"

#include <array>
#include <cmath>
#include <cstring>
#include <set>
#include <string>

#include "math/Compute.h"
#include "math/PerlinNoise.h"

#include "math/MathTestHelpers.h"

namespace
{

using namespace Engine::Math;
using namespace MathTestHelpers;

std::string MD5ToHex(const MD5Hash& hash)
{
    static constexpr char kHex[] = "0123456789abcdef";
    const auto* bytes = reinterpret_cast<const uint8_t*>(hash.data());
    std::string out;
    out.reserve(32);
    for (int i = 0; i < 16; ++i)
    {
        out.push_back(kHex[(bytes[i] >> 4) & 0xF]);
        out.push_back(kHex[bytes[i] & 0xF]);
    }
    return out;
}

// --- Compute ---

TEST(ComputeTest, MipCalculations)
{
    EXPECT_EQ(computeSizeOfMip(0, 1024), 1024u);
    EXPECT_EQ(computeSizeOfMip(1, 1024), 512u);
    EXPECT_EQ(computeSizeOfMip(3, 1024), 128u);
    EXPECT_EQ(computeSizeOfMip(10, 1024), 1u);

    EXPECT_EQ(computeMipCount(1, 1), 1u);
    EXPECT_EQ(computeMipCount(256, 256), 9u);
    EXPECT_EQ(computeMipCount(1024, 512), 11u);
    EXPECT_EQ(computeMipCount(128, 1024), 11u);
}

TEST(ComputeTest, ModulusClampAndLerp)
{
    EXPECT_EQ(Modulus(7, 5), 2);
    EXPECT_EQ(Modulus(0, 5), 0);
    EXPECT_EQ(Modulus(10, 5), 0);
    EXPECT_EQ(Modulus(-2, 5), 3);
    EXPECT_EQ(Modulus(-5, 5), 0);
    EXPECT_EQ(Modulus(-12, 5), 3);

    EXPECT_FLOAT_EQ(Clamp(-5.0f, 0.0f, 10.0f), 0.0f);
    EXPECT_FLOAT_EQ(Clamp(4.5f, 0.0f, 10.0f), 4.5f);
    EXPECT_FLOAT_EQ(Clamp(15.0f, 0.0f, 10.0f), 10.0f);

    EXPECT_FLOAT_EQ(Lerp(10.0f, 20.0f, 0.0f), 10.0f);
    EXPECT_FLOAT_EQ(Lerp(10.0f, 20.0f, 0.25f), 12.5f);
    EXPECT_FLOAT_EQ(Lerp(10.0f, 20.0f, 1.0f), 20.0f);
}

TEST(ComputeTest, SphericalEulerRoundTrip)
{
    // Cardinal axes
    ExpectVec3Near(SphericalToEuler(1.0f, 0.0f, 0.0f), Vector3::PositiveZ());
    ExpectVec3Near(SphericalToEuler(1.0f, kHalfPi, 0.0f), Vector3::PositiveX());
    ExpectVec3Near(SphericalToEuler(1.0f, kHalfPi, kHalfPi),
                   Vector3::PositiveY());

    // Arbitrary 3D vectors round-trip cleanly
    const Vector3 samples[] = {
        Vector3(1.0f, 2.0f, 3.0f),
        Vector3(-4.0f, 1.5f, 2.5f),
        Vector3(3.0f, -2.0f, -5.0f),
        Vector3(-1.0f, -3.0f, -2.0f),
    };
    for (const Vector3& v : samples)
    {
        const Vector3 sph = EulerToSpherical(v);
        EXPECT_NEAR(sph.x, v.magnitude(), kEps);
        const Vector3 roundTrip = SphericalToEuler(sph);
        ExpectVec3Near(roundTrip, v, 1e-3f);
    }
}

TEST(ComputeTest, MD5MatchesRFC1321AndMultiChunk)
{
    // Known RFC 1321 MD5 test vectors
    EXPECT_EQ(MD5ToHex(hashMD5("", 0)), "d41d8cd98f00b204e9800998ecf8427e");

    const char* abc = "abc";
    EXPECT_EQ(MD5ToHex(hashMD5(abc, std::strlen(abc))),
              "900150983cd24fb0d6963f7d28e17f72");

    const char* msg = "message digest";
    EXPECT_EQ(MD5ToHex(hashMD5(msg, std::strlen(msg))),
              "f96b697d7cb7938d525a2f31aaf161d0");

    // Multi-chunk hash must match single-buffer hash of concatenated bytes
    const char* part1 = "message ";
    const char* part2 = "digest";
    const void* chunks[2] = {part1, part2};
    const size_t sizes[2] = {std::strlen(part1), std::strlen(part2)};
    EXPECT_EQ(hashMD5(chunks, sizes, 2), hashMD5(msg, std::strlen(msg)));
}

// --- PerlinNoise ---

TEST(PerlinNoiseTest, SeedDeterminismAndValidPermutationTable)
{
    PerlinNoise a(1337u);
    PerlinNoise b(1337u);

    const unsigned char* tableA = a.getPermutationTable();
    const unsigned char* tableB = b.getPermutationTable();
    std::set<unsigned char> uniqueValues;
    for (int i = 0; i < 256; ++i)
    {
        EXPECT_EQ(tableA[i], tableB[i]);
        uniqueValues.insert(tableA[i]);
    }
    EXPECT_EQ(uniqueValues.size(), 256u);

    EXPECT_FLOAT_EQ(a.noise2D(1.37f, 4.92f), b.noise2D(1.37f, 4.92f));
    EXPECT_FLOAT_EQ(a.noise3D(1.37f, 4.92f, -2.15f),
                    b.noise3D(1.37f, 4.92f, -2.15f));

    // Re-seeding with a different seed changes the permutation table
    b.seed(9001u);
    bool anyDifferent = false;
    for (int i = 0; i < 256; ++i)
    {
        if (tableA[i] != tableB[i])
        {
            anyDifferent = true;
            break;
        }
    }
    EXPECT_TRUE(anyDifferent);
}

TEST(PerlinNoiseTest, BoundednessContinuityAndOctaves)
{
    const PerlinNoise noise(42u);

    // Sample across positive and negative coordinates
    const float coords[] = {-12.3f, -0.75f, 0.25f, 3.6f, 17.85f};
    for (float x : coords)
    {
        for (float y : coords)
        {
            const float n2 = noise.noise2D(x, y);
            EXPECT_TRUE(std::isfinite(n2));
            EXPECT_GE(n2, -0.25f);
            EXPECT_LE(n2, 1.25f);

            // Single octave equals base noise
            EXPECT_NEAR(noise.octaveNoise2D(x, y, 1, 0.5f), n2, kEps);

            const float o2 = noise.octaveNoise2D(x, y, 4, 0.5f);
            EXPECT_TRUE(std::isfinite(o2));
            EXPECT_GE(o2, -0.25f);
            EXPECT_LE(o2, 1.25f);

            const float n3 = noise.noise3D(x, y, x * 0.5f - y);
            EXPECT_TRUE(std::isfinite(n3));
            EXPECT_NEAR(noise.octaveNoise3D(x, y, x * 0.5f - y, 1, 0.5f), n3,
                        kEps);
        }
    }

    // Continuity: tiny step produces small change
    const float base2D = noise.noise2D(2.35f, 5.65f);
    const float near2D = noise.noise2D(2.351f, 5.651f);
    EXPECT_LT(std::abs(base2D - near2D), 0.05f);

    const float base3D = noise.noise3D(2.35f, 5.65f, 1.25f);
    const float near3D = noise.noise3D(2.351f, 5.651f, 1.251f);
    EXPECT_LT(std::abs(base3D - near3D), 0.05f);
}

} // namespace
