#include "pch.h"

#include "math/CFrame.h"
#include "math/Quaternion.h"
#include "math/Transform.h"

#include "math/MathTestHelpers.h"

namespace
{

using namespace Engine::Math;
using namespace MathTestHelpers;

// --- Quaternion ---

TEST(QuaternionTest, IdentityNormConjugateAndAddition)
{
    const Quaternion qDef;
    const Quaternion qId = Quaternion::Identity();
    ExpectQuatNear(qDef, qId);
    ExpectVec3Near(qId.getIm(), Vector3(0.0f, 0.0f, 0.0f));
    EXPECT_FLOAT_EQ(qId.getR(), 1.0f);
    EXPECT_NEAR(qId.norm(), 1.0f, kEps);

    Quaternion q(Vector3(1.0f, 2.0f, 2.0f), 4.0f);
    EXPECT_NEAR(q.norm(), 5.0f, kEps);

    const Quaternion conj = q.conjugate();
    ExpectVec3Near(conj.getIm(), Vector3(-1.0f, -2.0f, -2.0f));
    EXPECT_FLOAT_EQ(conj.getR(), 4.0f);

    // q * conj(q) = (0, norm^2)
    const Quaternion prod = q * conj;
    ExpectVec3Near(prod.getIm(), Vector3(0.0f, 0.0f, 0.0f));
    EXPECT_NEAR(prod.getR(), 25.0f, kEps);

    const Quaternion sum = q + conj;
    ExpectVec3Near(sum.getIm(), Vector3(0.0f, 0.0f, 0.0f));
    EXPECT_FLOAT_EQ(sum.getR(), 8.0f);

    q += conj;
    ExpectQuatNear(q, sum);
}

TEST(QuaternionTest, HamiltonProductAndRotationMatrices)
{
    const Quaternion qi(Vector3(1.0f, 0.0f, 0.0f), 0.0f);
    const Quaternion qj(Vector3(0.0f, 1.0f, 0.0f), 0.0f);
    const Quaternion qk(Vector3(0.0f, 0.0f, 1.0f), 0.0f);

    ExpectQuatNear(qi * qj, qk);
    ExpectQuatNear(qj * qk, qi);
    ExpectQuatNear(qk * qi, qj);
    ExpectQuatNear(qj * qi, Quaternion(Vector3(0.0f, 0.0f, -1.0f), 0.0f));

    // RotationAroundAxis handles non-unit axis
    const Quaternion rotY =
        Quaternion::RotationAroundAxis(Vector3(0.0f, 5.0f, 0.0f), kHalfPi);
    EXPECT_NEAR(rotY.norm(), 1.0f, kEps);

    const Matrix4 m4 = rotY.rotationMatrix4();
    const Matrix3 m3 = rotY.rotationMatrix3();

    // Orthonormality and det = +1
    ExpectMat4Near(m4 * m4.transpose(), Matrix4::Identity());
    EXPECT_NEAR(m4.determinant(), 1.0f, kEps);
    EXPECT_NEAR(m3.determinant(), 1.0f, kEps);

    // +90 deg around +Y rotates +Z to +X, and +X to -Z
    ExpectVec3Near(m3 * Vector3::PositiveZ(), Vector3::PositiveX());
    ExpectVec3Near(m3 * Vector3::PositiveX(), Vector3::NegativeZ());
    ExpectVec4Near(m4 * Vector4(0.0f, 0.0f, 1.0f, 0.0f),
                   Vector4(1.0f, 0.0f, 0.0f, 0.0f));

    // Composition: (q2 * q1) applies q1 first, then q2
    const Quaternion rotX =
        Quaternion::RotationAroundAxis(Vector3::PositiveX(), kHalfPi);
    Quaternion combined = rotY;
    combined *= rotX;
    ExpectMat4Near(combined.rotationMatrix4(),
                   rotY.rotationMatrix4() * rotX.rotationMatrix4());
}

TEST(QuaternionTest, RotationToVector)
{
    const Vector3 targets[] = {
        Vector3::PositiveX(),
        Vector3::NegativeX(),
        Vector3::PositiveY(),
        Vector3::NegativeY(),
        Vector3::PositiveZ(),
        Vector3(1.0f, 2.0f, 3.0f),
        Vector3(-2.0f, 1.0f, -1.0f),
    };

    for (const Vector3& target : targets)
    {
        const Quaternion q = Quaternion::RotationToVector(target);
        EXPECT_NEAR(q.norm(), 1.0f, kEps);
        const Vector3 rotated = q.rotationMatrix3() * Vector3::PositiveZ();
        ExpectVec3Near(rotated, target.unit(), 1e-3f);
    }
}

TEST(QuaternionTest, SlerpEndpointsMidpointShortestPathAndCloseQuats)
{
    const Quaternion a = Quaternion::Identity();
    const Quaternion b =
        Quaternion::RotationAroundAxis(Vector3::PositiveY(), kHalfPi);

    ExpectQuatRotationEquivalent(Quaternion::Slerp(a, b, 0.0f), a);
    ExpectQuatRotationEquivalent(Quaternion::Slerp(a, b, 1.0f), b);

    const Quaternion mid = Quaternion::Slerp(a, b, 0.5f);
    const Quaternion expectedMid =
        Quaternion::RotationAroundAxis(Vector3::PositiveY(), kHalfPi * 0.5f);
    EXPECT_NEAR(mid.norm(), 1.0f, kEps);
    ExpectQuatRotationEquivalent(mid, expectedMid);

    // Shortest-path test: -b represents the same rotation as b; slerp must
    // still produce the same midpoint rotation.
    const Quaternion negB(-b.getIm(), -b.getR());
    const Quaternion midNeg = Quaternion::Slerp(a, negB, 0.5f);
    ExpectQuatRotationEquivalent(midNeg, expectedMid);

    // Very close quaternions exercise the linear-interpolation fallback branch
    const Quaternion tiny =
        Quaternion::RotationAroundAxis(Vector3::PositiveZ(), 0.002f);
    const Quaternion tinyMid = Quaternion::Slerp(a, tiny, 0.5f);
    EXPECT_NEAR(tinyMid.norm(), 1.0f, kEps);
    ExpectQuatRotationEquivalent(
        tinyMid, Quaternion::RotationAroundAxis(Vector3::PositiveZ(), 0.001f));
}

// --- CFrame ---

TEST(CFrameTest, LocalMatrixAppliesRotationThenTranslation)
{
    CFrame cf;
    ExpectVec3Near(cf.getPosition(), Vector3(0.0f, 0.0f, 0.0f));
    ExpectMat4Near(cf.generateLocalMatrix(), Matrix4::Identity());

    const Vector3 pos(5.0f, -2.0f, 8.0f);
    const Quaternion rot =
        Quaternion::RotationAroundAxis(Vector3::PositiveZ(), kHalfPi);
    cf.setPosition(pos);
    cf.setRotation(rot);

    ExpectVec3Near(cf.getPosition(), pos);
    ExpectQuatNear(cf.getRotation(), rot);

    const CFrame cf2(pos, rot);
    EXPECT_TRUE(cf.generateLocalMatrix() == cf2.generateLocalMatrix());

    // Local (1, 0, 0) -> rotated +90 deg around Z -> (0, 1, 0) -> translated -> (5, -1, 8)
    const Vector4 worldPt =
        cf.generateLocalMatrix() * Vector4(1.0f, 0.0f, 0.0f, 1.0f);
    ExpectVec4Near(worldPt, Vector4(5.0f, -1.0f, 8.0f, 1.0f));

    cf.offsetPosition(Vector3(1.0f, 2.0f, -3.0f));
    ExpectVec3Near(cf.getPosition(), Vector3(6.0f, 0.0f, 5.0f));

    // +90 deg around +Y maps +Z -> +X, +X -> -Z, +Y -> +Y
    cf.setRotation(Quaternion::RotationAroundAxis(Vector3::PositiveY(), kHalfPi));
    ExpectVec3Near(cf.forward(), Vector3::PositiveX());
    ExpectVec3Near(cf.backward(), Vector3::NegativeX());
    ExpectVec3Near(cf.right(), Vector3::NegativeZ());
    ExpectVec3Near(cf.left(), Vector3::PositiveZ());
    ExpectVec3Near(cf.up(), Vector3::PositiveY());
    ExpectVec3Near(cf.down(), Vector3::NegativeY());
}

// --- Transform ---

TEST(TransformTest, DefaultsPropertiesBasisVectorsAndMatrix)
{
    Transform t;
    ExpectVec3Near(t.getPosition(), Vector3(0.0f, 0.0f, 0.0f));
    ExpectVec3Near(t.getScale(), Vector3(1.0f, 1.0f, 1.0f));
    ExpectQuatNear(t.getRotation(), Quaternion::Identity());
    ExpectMat4Near(t.transformMatrix(), Matrix4::Identity());

    // Default basis vectors
    ExpectVec3Near(t.forward(), Vector3::PositiveZ());
    ExpectVec3Near(t.backward(), Vector3::NegativeZ());
    ExpectVec3Near(t.right(), Vector3::PositiveX());
    ExpectVec3Near(t.left(), Vector3::NegativeX());
    ExpectVec3Near(t.up(), Vector3::PositiveY());
    ExpectVec3Near(t.down(), Vector3::NegativeY());

    t.setPosition(1.0f, 2.0f, 3.0f);
    t.offsetPosition(Vector3(4.0f, -1.0f, 2.0f));
    ExpectVec3Near(t.getPosition(), Vector3(5.0f, 1.0f, 5.0f));

    t.setScale(2.0f, 3.0f, 4.0f);
    t.offsetScale(1.0f, -1.0f, 0.0f);
    ExpectVec3Near(t.getScale(), Vector3(3.0f, 2.0f, 4.0f));

    t.setRotation(Vector3::PositiveY(), kHalfPi);
    // Rotating +90 deg around +Y maps +Z -> +X, +X -> -Z, +Y -> +Y
    ExpectVec3Near(t.forward(), Vector3::PositiveX());
    ExpectVec3Near(t.backward(), Vector3::NegativeX());
    ExpectVec3Near(t.right(), Vector3::NegativeZ());
    ExpectVec3Near(t.left(), Vector3::PositiveZ());
    ExpectVec3Near(t.up(), Vector3::PositiveY());
    ExpectVec3Near(t.down(), Vector3::NegativeY());

    // transformMatrix = T * R * S
    ExpectMat4Near(t.translationMatrix(), Matrix4::T_Translate(t.getPosition()));
    const Matrix4 expected =
        t.translationMatrix() * t.rotationMatrix() * t.scaleMatrix();
    ExpectMat4Near(t.transformMatrix(), expected);

    // offsetRotation accumulates on top of current rotation
    t.offsetRotation(Vector3::PositiveY(), kHalfPi);
    ExpectVec3Near(t.forward(), Vector3::NegativeZ());
}

TEST(TransformTest, CFrameComposition)
{
    const Vector3 pos(3.0f, -4.0f, 5.0f);
    const Quaternion rot =
        Quaternion::RotationAroundAxis(Vector3::PositiveZ(), kHalfPi);
    const CFrame cf(pos, rot);
    const Vector3 scale(2.0f, 3.0f, 4.0f);

    const Transform fromCFrame(cf, scale);
    ExpectVec3Near(fromCFrame.getPosition(), pos);
    ExpectQuatNear(fromCFrame.getRotation(), rot);
    ExpectVec3Near(fromCFrame.getScale(), scale);
    ExpectMat4Near(fromCFrame.getCFrame().generateLocalMatrix(),
                   cf.generateLocalMatrix());
    ExpectMat4Near(fromCFrame.transformMatrix(),
                   cf.generateLocalMatrix() * Matrix4::T_Scale(2.0f, 3.0f, 4.0f));

    Transform t;
    t.setCFrame(cf);
    t.setScale(scale);
    ExpectMat4Near(t.transformMatrix(), fromCFrame.transformMatrix());
}

TEST(TransformTest, SetViewDirectionAndLookAt)
{
    Transform t;
    t.setPosition(Vector3(1.0f, 2.0f, 3.0f));

    const Vector3 target(4.0f, 6.0f, 3.0f);
    t.lookAt(target);

    const Vector3 expectedForward = (target - t.getPosition()).unit();
    ExpectVec3Near(t.forward(), expectedForward, 1e-3f);

    // Basis vectors remain orthonormal after lookAt
    EXPECT_NEAR(t.forward().dot(t.right()), 0.0f, 1e-3f);
    EXPECT_NEAR(t.forward().dot(t.up()), 0.0f, 1e-3f);
    EXPECT_NEAR(t.right().dot(t.up()), 0.0f, 1e-3f);
}

} // namespace
