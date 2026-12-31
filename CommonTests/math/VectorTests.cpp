#include "pch.h"

#include <cmath>
#include <unordered_map>

#include "math/Color.h"
#include "math/Matrix4.h"
#include "math/Vector2.h"
#include "math/Vector3.h"
#include "math/Vector4.h"

#include "math/MathTestHelpers.h"

namespace
{

using namespace Engine::Math;
using namespace MathTestHelpers;

// --- Vector2 ---

TEST(Vector2Test, ConstructorsAndUVAliasing)
{
    const Vector2 zero;
    EXPECT_FLOAT_EQ(zero.x, 0.0f);
    EXPECT_FLOAT_EQ(zero.y, 0.0f);
    EXPECT_FLOAT_EQ(zero.u, 0.0f);
    EXPECT_FLOAT_EQ(zero.v, 0.0f);

    Vector2 v(3.0f, -4.0f);
    EXPECT_FLOAT_EQ(v.x, 3.0f);
    EXPECT_FLOAT_EQ(v.y, -4.0f);
    EXPECT_FLOAT_EQ(v.u, 3.0f);
    EXPECT_FLOAT_EQ(v.v, -4.0f);

    v.u = 7.5f;
    v.v = -2.5f;
    EXPECT_FLOAT_EQ(v.x, 7.5f);
    EXPECT_FLOAT_EQ(v.y, -2.5f);

    const Vector2 copy(v);
    ExpectVec2Near(copy, Vector2(7.5f, -2.5f));
}

TEST(Vector2Test, MagnitudeUnitDotAndOrthogonal)
{
    const Vector2 v(3.0f, 4.0f);
    EXPECT_NEAR(v.magnitude(), 5.0f, kEps);

    const Vector2 u = v.unit();
    EXPECT_NEAR(u.magnitude(), 1.0f, kEps);
    ExpectVec2Near(u, Vector2(0.6f, 0.8f));

    const Vector2 other(-2.0f, 5.0f);
    EXPECT_NEAR(v.dot(other), 14.0f, kEps);

    const Vector2 perp = v.orthogonal();
    EXPECT_NEAR(v.dot(perp), 0.0f, kEps);
    EXPECT_NEAR(perp.magnitude(), v.magnitude(), kEps);
}

TEST(Vector2Test, ArithmeticOperators)
{
    Vector2 a(2.0f, 6.0f);
    const Vector2 b(1.0f, -2.0f);

    ExpectVec2Near(a + b, Vector2(3.0f, 4.0f));
    ExpectVec2Near(a - b, Vector2(1.0f, 8.0f));
    ExpectVec2Near(-a, Vector2(-2.0f, -6.0f));
    ExpectVec2Near(a / 2.0f, Vector2(1.0f, 3.0f));

    a += b;
    ExpectVec2Near(a, Vector2(3.0f, 4.0f));
    a -= b;
    ExpectVec2Near(a, Vector2(2.0f, 6.0f));
}

// --- Vector3 ---

TEST(Vector3Test, ConstructorsSwizzlesAndIndexing)
{
    const Vector3 zero;
    ExpectVec3Near(zero, Vector3(0.0f, 0.0f, 0.0f));

    Vector3 v(Vector2(1.0f, 2.0f), 3.0f);
    ExpectVec3Near(v, Vector3(1.0f, 2.0f, 3.0f));

    const Vector3 copy(v);
    ExpectVec3Near(copy, v);

    ExpectVec3Near(v.xzy(), Vector3(1.0f, 3.0f, 2.0f));
    ExpectVec2Near(v.xz(), Vector2(1.0f, 3.0f));

    EXPECT_FLOAT_EQ(v[0], 1.0f);
    EXPECT_FLOAT_EQ(v[1], 2.0f);
    EXPECT_FLOAT_EQ(v[2], 3.0f);

    v[0] = 4.0f;
    v[1] = 5.0f;
    v[2] = 6.0f;
    ExpectVec3Near(v, Vector3(4.0f, 5.0f, 6.0f));

    const Vector3 cv(7.0f, 8.0f, 9.0f);
    EXPECT_FLOAT_EQ(cv[0], 7.0f);
    EXPECT_FLOAT_EQ(cv[1], 8.0f);
    EXPECT_FLOAT_EQ(cv[2], 9.0f);
    EXPECT_FLOAT_EQ(cv[99], 0.0f);

    v.set(cv);
    ExpectVec3Near(v, cv);
}

TEST(Vector3Test, NormalizationDotCrossAndProjection)
{
    Vector3 v(2.0f, 3.0f, 6.0f);
    EXPECT_NEAR(v.magnitude(), 7.0f, kEps);

    const Vector3 u = v.unit();
    EXPECT_NEAR(u.magnitude(), 1.0f, kEps);
    ExpectVec3Near(u, Vector3(2.0f / 7.0f, 3.0f / 7.0f, 6.0f / 7.0f));

    v.inplaceNormalize();
    ExpectVec3Near(v, u);

    // Standard right-handed basis cross products
    ExpectVec3Near(Vector3::PositiveX().cross(Vector3::PositiveY()),
                   Vector3::PositiveZ());
    ExpectVec3Near(Vector3::PositiveY().cross(Vector3::PositiveZ()),
                   Vector3::PositiveX());
    ExpectVec3Near(Vector3::PositiveZ().cross(Vector3::PositiveX()),
                   Vector3::PositiveY());
    ExpectVec3Near(Vector3::PositiveY().cross(Vector3::PositiveX()),
                   Vector3::NegativeZ());

    const Vector3 a(1.0f, 2.0f, 3.0f);
    const Vector3 b(4.0f, -5.0f, 6.0f);
    EXPECT_NEAR(a.dot(b), 12.0f, kEps);

    const Vector3 c = a.cross(b);
    EXPECT_NEAR(c.dot(a), 0.0f, kEps);
    EXPECT_NEAR(c.dot(b), 0.0f, kEps);
    ExpectVec3Near(b.cross(a), -c);

    // Projection
    const Vector3 target(2.0f, 0.0f, 0.0f);
    const Vector3 sample(6.0f, 5.0f, -3.0f);
    EXPECT_NEAR(sample.scalarProjection(target), 3.0f, kEps);
    ExpectVec3Near(sample.projectOnto(target), Vector3(6.0f, 0.0f, 0.0f));
}

TEST(Vector3Test, ComponentMinMaxAndOrthogonal)
{
    const Vector3 a(1.0f, 5.0f, -2.0f);
    const Vector3 b(3.0f, 2.0f, 4.0f);

    ExpectVec3Near(a.componentMin(b), Vector3(1.0f, 2.0f, -2.0f));
    ExpectVec3Near(a.componentMax(b), Vector3(3.0f, 5.0f, 4.0f));

    // Exercise all three branches in Vector3::orthogonal()
    const Vector3 axes[] = {
        Vector3(0.0f, 0.0f, 5.0f),
        Vector3(0.0f, -3.0f, 0.0f),
        Vector3(4.0f, 0.0f, 0.0f),
        Vector3(1.0f, -2.0f, 3.0f),
    };
    for (const Vector3& vec : axes)
    {
        const Vector3 ortho = vec.orthogonal();
        EXPECT_GT(ortho.magnitude(), 0.0f);
        EXPECT_NEAR(vec.dot(ortho), 0.0f, kEps);
    }
}

TEST(Vector3Test, ArithmeticStaticConstantsLerpAndHash)
{
    Vector3 a(2.0f, 4.0f, 6.0f);
    const Vector3 b(1.0f, -2.0f, 3.0f);

    ExpectVec3Near(a + b, Vector3(3.0f, 2.0f, 9.0f));
    ExpectVec3Near(a - b, Vector3(1.0f, 6.0f, 3.0f));
    ExpectVec3Near(-a, Vector3(-2.0f, -4.0f, -6.0f));
    ExpectVec3Near(a * 2.0f, Vector3(4.0f, 8.0f, 12.0f));
    ExpectVec3Near(a / 2.0f, Vector3(1.0f, 2.0f, 3.0f));
    ExpectVec3Near(a * b, Vector3(2.0f, -8.0f, 18.0f));

    a += b;
    ExpectVec3Near(a, Vector3(3.0f, 2.0f, 9.0f));
    a -= b;
    ExpectVec3Near(a, Vector3(2.0f, 4.0f, 6.0f));
    a *= 3.0f;
    ExpectVec3Near(a, Vector3(6.0f, 12.0f, 18.0f));
    a /= 3.0f;
    ExpectVec3Near(a, Vector3(2.0f, 4.0f, 6.0f));
    a *= b;
    ExpectVec3Near(a, Vector3(2.0f, -8.0f, 18.0f));

    ExpectVec3Near(Vector3::PositiveX(), Vector3(1.0f, 0.0f, 0.0f));
    ExpectVec3Near(Vector3::PositiveY(), Vector3(0.0f, 1.0f, 0.0f));
    ExpectVec3Near(Vector3::PositiveZ(), Vector3(0.0f, 0.0f, 1.0f));
    ExpectVec3Near(Vector3::NegativeX(), Vector3(-1.0f, 0.0f, 0.0f));
    ExpectVec3Near(Vector3::NegativeY(), Vector3(0.0f, -1.0f, 0.0f));
    ExpectVec3Near(Vector3::NegativeZ(), Vector3(0.0f, 0.0f, -1.0f));

    EXPECT_GT(Vector3::VectorMax().x, 1e30f);
    EXPECT_LT(Vector3::VectorMin().x, -1e30f);

    ExpectVec3Near(Vector3::Lerp(Vector3(0.0f, 10.0f, -4.0f),
                                 Vector3(4.0f, 20.0f, 4.0f), 0.25f),
                   Vector3(1.0f, 12.5f, -2.0f));

    // Equality and std::hash
    EXPECT_TRUE(Vector3(1.0f, 2.0f, 3.0f) == Vector3(1.0f, 2.0f, 3.0f));
    EXPECT_FALSE(Vector3(1.0f, 2.0f, 3.0f) == Vector3(1.0f, 2.0f, 4.0f));

    std::unordered_map<Vector3, int> lookup;
    lookup[Vector3(1.0f, 2.0f, 3.0f)] = 42;
    lookup[Vector3(-1.0f, 0.0f, 5.0f)] = 99;
    EXPECT_EQ(lookup.at(Vector3(1.0f, 2.0f, 3.0f)), 42);
    EXPECT_EQ(lookup.at(Vector3(-1.0f, 0.0f, 5.0f)), 99);
}

// --- Vector4 ---

TEST(Vector4Test, ConstructorsNormalizeArithmeticAndMatrixMultiply)
{
    const Vector4 zero;
    ExpectVec4Near(zero, Vector4(0.0f, 0.0f, 0.0f, 0.0f));

    Vector4 v(Vector3(1.0f, 2.0f, 2.0f), 4.0f);
    EXPECT_NEAR(v.magnitude(), 5.0f, kEps);
    ExpectVec3Near(v.xyz(), Vector3(1.0f, 2.0f, 2.0f));

    const Vector4 copy(v);
    ExpectVec4Near(copy, v);

    v.normalize();
    EXPECT_NEAR(v.magnitude(), 1.0f, kEps);
    ExpectVec4Near(v, Vector4(0.2f, 0.4f, 0.4f, 0.8f));

    const Vector4 a(4.0f, 6.0f, 8.0f, 2.0f);
    const Vector4 b(2.0f, 3.0f, 4.0f, 1.0f);
    ExpectVec4Near(a + b, Vector4(6.0f, 9.0f, 12.0f, 3.0f));
    ExpectVec4Near(a - b, Vector4(2.0f, 3.0f, 4.0f, 1.0f));
    ExpectVec4Near(a * b, Vector4(8.0f, 18.0f, 32.0f, 2.0f));
    ExpectVec4Near(a / b, Vector4(2.0f, 2.0f, 2.0f, 2.0f));
    ExpectVec4Near(a / 2.0f, Vector4(2.0f, 3.0f, 4.0f, 1.0f));

    ExpectVec4Near(Vector4::PositiveXW(), Vector4(1.0f, 0.0f, 0.0f, 1.0f));
    ExpectVec4Near(Vector4::PositiveYW(), Vector4(0.0f, 1.0f, 0.0f, 1.0f));
    ExpectVec4Near(Vector4::PositiveZW(), Vector4(0.0f, 0.0f, 1.0f, 1.0f));

    Matrix4 translate = Matrix4::T_Translate(10.0f, -5.0f, 3.0f);
    const Vector4 p(1.0f, 2.0f, 3.0f, 1.0f);
    ExpectVec4Near(p * translate, translate * p);
    ExpectVec4Near(p * translate, Vector4(11.0f, -3.0f, 6.0f, 1.0f));
}

// --- Color ---

TEST(ColorTest, ConstructorsAndPresets)
{
    const Color black;
    EXPECT_FLOAT_EQ(black.r, 0.0f);
    EXPECT_FLOAT_EQ(black.g, 0.0f);
    EXPECT_FLOAT_EQ(black.b, 0.0f);

    const Color custom(0.25f, 0.5f, 0.75f);
    EXPECT_FLOAT_EQ(custom.r, 0.25f);
    EXPECT_FLOAT_EQ(custom.g, 0.5f);
    EXPECT_FLOAT_EQ(custom.b, 0.75f);

    const Color w = Color::White();
    EXPECT_FLOAT_EQ(w.r, 1.0f);
    EXPECT_FLOAT_EQ(w.g, 1.0f);
    EXPECT_FLOAT_EQ(w.b, 1.0f);

    const Color r = Color::Red();
    EXPECT_FLOAT_EQ(r.r, 1.0f);
    EXPECT_FLOAT_EQ(r.g, 0.0f);
    EXPECT_FLOAT_EQ(r.b, 0.0f);

    const Color g = Color::Green();
    EXPECT_FLOAT_EQ(g.r, 0.0f);
    EXPECT_FLOAT_EQ(g.g, 1.0f);
    EXPECT_FLOAT_EQ(g.b, 0.0f);

    const Color b = Color::Blue();
    EXPECT_FLOAT_EQ(b.r, 0.0f);
    EXPECT_FLOAT_EQ(b.g, 0.0f);
    EXPECT_FLOAT_EQ(b.b, 1.0f);
}

} // namespace
