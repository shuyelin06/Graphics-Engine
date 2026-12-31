#pragma once

#include <cmath>

#include "gtest/gtest.h"

#include "math/Matrix3.h"
#include "math/Matrix4.h"
#include "math/Quaternion.h"
#include "math/Vector2.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

namespace MathTestHelpers
{

inline constexpr float kEps = 1e-4f;
inline constexpr float kPi = 3.14159265358979323846f;
inline constexpr float kHalfPi = kPi * 0.5f;

inline void ExpectVec2Near(const Engine::Math::Vector2& actual,
                           const Engine::Math::Vector2& expected,
                           float eps = kEps)
{
    EXPECT_NEAR(actual.x, expected.x, eps);
    EXPECT_NEAR(actual.y, expected.y, eps);
}

inline void ExpectVec3Near(const Engine::Math::Vector3& actual,
                           const Engine::Math::Vector3& expected,
                           float eps = kEps)
{
    EXPECT_NEAR(actual.x, expected.x, eps);
    EXPECT_NEAR(actual.y, expected.y, eps);
    EXPECT_NEAR(actual.z, expected.z, eps);
}

inline void ExpectVec4Near(const Engine::Math::Vector4& actual,
                           const Engine::Math::Vector4& expected,
                           float eps = kEps)
{
    EXPECT_NEAR(actual.x, expected.x, eps);
    EXPECT_NEAR(actual.y, expected.y, eps);
    EXPECT_NEAR(actual.z, expected.z, eps);
    EXPECT_NEAR(actual.w, expected.w, eps);
}

inline void ExpectMat3Near(const Engine::Math::Matrix3& actual,
                           const Engine::Math::Matrix3& expected,
                           float eps = kEps)
{
    for (int col = 0; col < 3; ++col)
    {
        const Engine::Math::Vector3 a = actual.column(col);
        const Engine::Math::Vector3 e = expected.column(col);
        EXPECT_NEAR(a.x, e.x, eps) << "col=" << col << " row=0";
        EXPECT_NEAR(a.y, e.y, eps) << "col=" << col << " row=1";
        EXPECT_NEAR(a.z, e.z, eps) << "col=" << col << " row=2";
    }
}

inline void ExpectMat4Near(const Engine::Math::Matrix4& actual,
                           const Engine::Math::Matrix4& expected,
                           float eps = kEps)
{
    for (int row = 0; row < 4; ++row)
    {
        for (int col = 0; col < 4; ++col)
        {
            EXPECT_NEAR(actual.entry(row, col), expected.entry(row, col), eps)
                << "row=" << row << " col=" << col;
        }
    }
}

inline void ExpectQuatNear(const Engine::Math::Quaternion& actual,
                           const Engine::Math::Quaternion& expected,
                           float eps = kEps)
{
    ExpectVec3Near(actual.getIm(), expected.getIm(), eps);
    EXPECT_NEAR(actual.getR(), expected.getR(), eps);
}

// Quaternions q and -q represent the same 3D rotation.
inline void ExpectQuatRotationEquivalent(const Engine::Math::Quaternion& actual,
                                         const Engine::Math::Quaternion& expected,
                                         float eps = kEps)
{
    const float dot = actual.getIm().dot(expected.getIm()) +
                      actual.getR() * expected.getR();
    const float sign = dot < 0.0f ? -1.0f : 1.0f;
    EXPECT_NEAR(actual.getIm().x * sign, expected.getIm().x, eps);
    EXPECT_NEAR(actual.getIm().y * sign, expected.getIm().y, eps);
    EXPECT_NEAR(actual.getIm().z * sign, expected.getIm().z, eps);
    EXPECT_NEAR(actual.getR() * sign, expected.getR(), eps);
}

} // namespace MathTestHelpers
