#include "pch.h"

#include "math/Matrix3.h"
#include "math/Matrix4.h"

#include "math/MathTestHelpers.h"

namespace
{

using namespace Engine::Math;
using namespace MathTestHelpers;

// --- Matrix3 ---

TEST(Matrix3Test, StorageLayoutTransposeTraceAndDeterminant)
{
    const Matrix3 zero;
    ExpectVec3Near(zero.column(0), Vector3(0.0f, 0.0f, 0.0f));
    ExpectVec3Near(zero.column(1), Vector3(0.0f, 0.0f, 0.0f));
    ExpectVec3Near(zero.column(2), Vector3(0.0f, 0.0f, 0.0f));

    // Constructor takes entries in row-major order, stored column-major.
    Matrix3 m(1.0f, 2.0f, 3.0f,
              4.0f, 5.0f, 6.0f,
              7.0f, 8.0f, 10.0f);

    ExpectVec3Near(m.column(0), Vector3(1.0f, 4.0f, 7.0f));
    ExpectVec3Near(m.column(1), Vector3(2.0f, 5.0f, 8.0f));
    ExpectVec3Near(m.column(2), Vector3(3.0f, 6.0f, 10.0f));
    EXPECT_FLOAT_EQ(m[2][1], 6.0f);

    EXPECT_NEAR(m.trace(), 16.0f, kEps);
    // det = 1*(50-48) - 2*(40-42) + 3*(32-35) = 2 + 4 - 9 = -3
    EXPECT_NEAR(m.determinant(), -3.0f, kEps);

    const Matrix3 mt = m.transpose();
    ExpectVec3Near(mt.column(0), Vector3(1.0f, 2.0f, 3.0f));
    ExpectVec3Near(mt.column(1), Vector3(4.0f, 5.0f, 6.0f));
    ExpectVec3Near(mt.column(2), Vector3(7.0f, 8.0f, 10.0f));
    ExpectMat3Near(mt.transpose(), m);
}

TEST(Matrix3Test, MultiplicationScalarOpsAndInverse)
{
    Matrix3 m(2.0f, 1.0f, 0.0f,
              0.0f, 3.0f, 4.0f,
              1.0f, 0.0f, 2.0f);
    Matrix3 inv = m.inverse();

    const Matrix3 id(1.0f, 0.0f, 0.0f,
                     0.0f, 1.0f, 0.0f,
                     0.0f, 0.0f, 1.0f);

    ExpectMat3Near(m * inv, id);
    ExpectMat3Near(inv * m, id);

    const Vector3 v(1.0f, 2.0f, 3.0f);
    const Vector3 mv = m * v;
    ExpectVec3Near(mv, Vector3(4.0f, 18.0f, 7.0f));
    ExpectVec3Near(inv * mv, v);

    ExpectMat3Near((m * 2.0f) / 2.0f, m);
}

// --- Matrix4 ---

TEST(Matrix4Test, ColumnMajorLayoutAndAccessors)
{
    const Matrix4 zero;
    for (int r = 0; r < 4; ++r)
        for (int c = 0; c < 4; ++c)
            EXPECT_FLOAT_EQ(zero.entry(r, c), 0.0f);

    // Row-order 16-float constructor
    Matrix4 m(1.0f,  2.0f,  3.0f,  4.0f,
              5.0f,  6.0f,  7.0f,  8.0f,
              9.0f,  10.0f, 11.0f, 12.0f,
              13.0f, 14.0f, 15.0f, 16.0f);

    // Column-vector constructor must produce identical storage
    const Matrix4 mCols(Vector4(1.0f, 5.0f, 9.0f, 13.0f),
                        Vector4(2.0f, 6.0f, 10.0f, 14.0f),
                        Vector4(3.0f, 7.0f, 11.0f, 15.0f),
                        Vector4(4.0f, 8.0f, 12.0f, 16.0f));
    EXPECT_TRUE(m == mCols);

    EXPECT_FLOAT_EQ(m.entry(1, 2), 7.0f);
    EXPECT_FLOAT_EQ(m[2][1], 7.0f);
    EXPECT_FLOAT_EQ(m.getRawData()[2][1], 7.0f);
    ExpectVec4Near(m.column(3), Vector4(4.0f, 8.0f, 12.0f, 16.0f));

    m.setEntry(1, 2, 77.0f);
    EXPECT_FLOAT_EQ(m.entry(1, 2), 77.0f);

    m.setColumn(0, Vector4(10.0f, 20.0f, 30.0f, 40.0f));
    ExpectVec4Near(m.column(0), Vector4(10.0f, 20.0f, 30.0f, 40.0f));

    EXPECT_NEAR(m.trace(), 10.0f + 6.0f + 11.0f + 16.0f, kEps);
}

TEST(Matrix4Test, TransposeDeterminantAndInverse)
{
    const Matrix4 id = Matrix4::Identity();
    EXPECT_NEAR(id.determinant(), 1.0f, kEps);
    EXPECT_NEAR(id.trace(), 4.0f, kEps);
    ExpectMat4Near(id.transpose(), id);
    ExpectMat4Near(id.inverse(), id);

    // Singular matrix has determinant 0
    const Matrix4 singular(1.0f, 2.0f, 3.0f, 4.0f,
                           2.0f, 4.0f, 6.0f, 8.0f,
                           0.0f, 1.0f, 0.0f, 1.0f,
                           1.0f, 0.0f, 1.0f, 0.0f);
    EXPECT_NEAR(singular.determinant(), 0.0f, kEps);

    // General invertible 4x4 matrix
    const Matrix4 m(2.0f, 1.0f, 0.0f, 3.0f,
                    0.0f, 3.0f, 1.0f, -2.0f,
                    1.0f, 0.0f, 2.0f, 4.0f,
                    0.0f, 1.0f, 0.0f, 5.0f);
    const Matrix4 inv = m.inverse();

    ExpectMat4Near(m * inv, id);
    ExpectMat4Near(inv * m, id);
    ExpectMat4Near(m.transpose().transpose(), m);
    ExpectMat4Near((m * 4.0f) / 4.0f, m);
}

TEST(Matrix4Test, TransformFactoriesAndCompositionOrder)
{
    const Matrix4 scale = Matrix4::T_Scale(2.0f, 3.0f, 4.0f);
    const Matrix4 rot = Matrix4::T_Rotate(Vector3::PositiveZ(), kHalfPi);
    const Matrix4 trans = Matrix4::T_Translate(Vector3(10.0f, 20.0f, 30.0f));
    EXPECT_TRUE(trans == Matrix4::T_Translate(10.0f, 20.0f, 30.0f));

    // Scale: (1, 2, 3, 1) -> (2, 6, 12, 1)
    const Vector4 p(1.0f, 2.0f, 3.0f, 1.0f);
    ExpectVec4Near(scale * p, Vector4(2.0f, 6.0f, 12.0f, 1.0f));

    // Rotate +90 deg around +Z: (1, 0, 0) -> (0, 1, 0)
    ExpectVec4Near(rot * Vector4(1.0f, 0.0f, 0.0f, 1.0f),
                   Vector4(0.0f, 1.0f, 0.0f, 1.0f));

    // Translation affects points (w=1) and leaves directions (w=0) unchanged
    ExpectVec4Near(trans * Vector4(1.0f, 2.0f, 3.0f, 1.0f),
                   Vector4(11.0f, 22.0f, 33.0f, 1.0f));
    ExpectVec4Near(trans * Vector4(1.0f, 2.0f, 3.0f, 0.0f),
                   Vector4(1.0f, 2.0f, 3.0f, 0.0f));

    // TRS composition: T * R * S applies Scale, then Rotate, then Translate
    const Matrix4 trs = trans * rot * scale;
    const Vector4 result = trs * p;
    // Scale -> (2, 6, 12), Rotate +90 deg around Z -> (-6, 2, 12), Translate -> (4, 22, 42)
    ExpectVec4Near(result, Vector4(4.0f, 22.0f, 42.0f, 1.0f));

    // Inverse undoes TRS
    const Matrix4 trsInv = trs.inverse();
    ExpectMat4Near(trs * trsInv, Matrix4::Identity());
    ExpectVec4Near(trsInv * result, p);
}

} // namespace
