#include "pch.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <memory>
#include <vector>

#include "math/AABB.h"
#include "math/ConvexHull.h"
#include "math/OBB.h"
#include "math/Plane.h"
#include "math/QuickHull.h"
#include "math/Triangle.h"

#include "math/MathTestHelpers.h"

namespace
{

using namespace Engine::Math;
using namespace MathTestHelpers;

// --- AABB ---

TEST(AABBTest, ExpandVolumeAreaUnionAndCorners)
{
    AABB box;
    EXPECT_TRUE(box == AABB());

    box.expandToContain(Vector3(-1.0f, 2.0f, 0.0f));
    ExpectVec3Near(box.getMin(), Vector3(-1.0f, 2.0f, 0.0f));
    ExpectVec3Near(box.getMax(), Vector3(-1.0f, 2.0f, 0.0f));
    EXPECT_NEAR(box.volume(), 0.0f, kEps);
    EXPECT_NEAR(box.area(), 0.0f, kEps);

    box.expandToContain(Vector3(3.0f, 5.0f, 2.0f));
    // Dimensions: 4 x 3 x 2 -> volume = 24, surface area = 2*(12 + 8 + 6) = 52
    EXPECT_NEAR(box.volume(), 24.0f, kEps);
    EXPECT_NEAR(box.area(), 52.0f, kEps);

    AABB other;
    other.expandToContain(Vector3(1.0f, -2.0f, -3.0f));
    other.expandToContain(Vector3(5.0f, 4.0f, 1.0f));

    const AABB merged = box.unionWith(other);
    const AABB mergedReverse = other.unionWith(box);
    EXPECT_TRUE(merged == mergedReverse);
    ExpectVec3Near(merged.getMin(), Vector3(-1.0f, -2.0f, -3.0f));
    ExpectVec3Near(merged.getMax(), Vector3(5.0f, 5.0f, 2.0f));

    std::array<Vector3, 8> corners{};
    box.fillArrWithPoints(corners.data());
    AABB rebuilt;
    for (const Vector3& pt : corners)
    {
        EXPECT_TRUE(pt.x == box.getMin().x || pt.x == box.getMax().x);
        EXPECT_TRUE(pt.y == box.getMin().y || pt.y == box.getMax().y);
        EXPECT_TRUE(pt.z == box.getMin().z || pt.z == box.getMax().z);
        rebuilt.expandToContain(pt);
    }
    EXPECT_TRUE(rebuilt == box);
}

// --- OBB ---

TEST(OBBTest, AxesCenterExpandAndCorners)
{
    const Vector3 center(10.0f, -4.0f, 2.0f);
    const Quaternion rot =
        Quaternion::RotationAroundAxis(Vector3::PositiveY(), kHalfPi);
    OBB obb(center, rot);

    ExpectVec3Near(obb.getCenter(), center);
    ExpectVec3Near(obb.axis1(), Vector3::NegativeZ());
    ExpectVec3Near(obb.axis2(), Vector3::PositiveY());
    ExpectVec3Near(obb.axis3(), Vector3::PositiveX());

    std::array<Vector3, 3> axes{};
    obb.fillArrWithAxes(axes.data());
    ExpectVec3Near(axes[0], obb.axis1());
    ExpectVec3Near(axes[1], obb.axis2());
    ExpectVec3Near(axes[2], obb.axis3());

    // Expand with world-space points offset along the rotated OBB axes
    const std::vector<Vector3> worldPts = {
        center + obb.axis1() * 2.0f + obb.axis2() * 1.0f + obb.axis3() * 3.0f,
        center - obb.axis1() * 2.0f - obb.axis2() * 1.0f - obb.axis3() * 3.0f,
    };
    obb.expandToContain(worldPts.data(), static_cast<int>(worldPts.size()));

    ExpectVec3Near(obb.getAABB().getMin(), Vector3(-2.0f, -1.0f, -3.0f));
    ExpectVec3Near(obb.getAABB().getMax(), Vector3(2.0f, 1.0f, 3.0f));

    // Verify all 8 world corners sit at the expected local offsets
    std::array<Vector3, 8> corners{};
    obb.fillArrWithPoints(corners.data());
    for (const Vector3& c : corners)
    {
        const Vector3 delta = c - center;
        EXPECT_NEAR(std::abs(delta.dot(obb.axis1())), 2.0f, kEps);
        EXPECT_NEAR(std::abs(delta.dot(obb.axis2())), 1.0f, kEps);
        EXPECT_NEAR(std::abs(delta.dot(obb.axis3())), 3.0f, kEps);
    }

    // Also test OBB(AABB, Matrix4) constructor
    const OBB fromLocal(obb.getAABB(),
                        Matrix4::T_Translate(center) * rot.rotationMatrix4());
    ExpectVec3Near(fromLocal.getCenter(), center);
    EXPECT_TRUE(fromLocal.getAABB() == obb.getAABB());
}

// --- Plane ---

TEST(PlaneTest, ConstructorsAndSignedUnsignedDistance)
{
    // Origin plane with non-unit normal
    Plane pOrigin(Vector3(0.0f, 5.0f, 0.0f));
    EXPECT_NEAR(pOrigin.distanceToSigned(Vector3(3.0f, 4.0f, -2.0f)), 4.0f,
                kEps);
    EXPECT_NEAR(pOrigin.distanceToSigned(Vector3(3.0f, -4.0f, -2.0f)), -4.0f,
                kEps);
    EXPECT_NEAR(pOrigin.distanceTo(Vector3(3.0f, -4.0f, -2.0f)), 4.0f, kEps);

    // Plane defined by normal + point on plane
    Plane pPoint(Vector3(0.0f, 2.0f, 0.0f), Vector3(10.0f, 3.0f, -7.0f));
    EXPECT_NEAR(pPoint.distanceToSigned(Vector3(0.0f, 3.0f, 0.0f)), 0.0f, kEps);
    EXPECT_NEAR(pPoint.distanceToSigned(Vector3(0.0f, 8.0f, 0.0f)), 5.0f, kEps);
    EXPECT_NEAR(pPoint.distanceToSigned(Vector3(0.0f, 1.0f, 0.0f)), -2.0f,
                kEps);
    EXPECT_NEAR(pPoint.distanceTo(Vector3(0.0f, 1.0f, 0.0f)), 2.0f, kEps);

    // Plane defined by normal + scalar distance
    Plane pDist(Vector3(3.0f, 4.0f, 0.0f), 10.0f);
    // Unit normal is (0.6, 0.8, 0), so (6, 8, 0) lies on the plane
    EXPECT_NEAR(pDist.distanceToSigned(Vector3(6.0f, 8.0f, 0.0f)), 0.0f, kEps);
    EXPECT_NEAR(pDist.distanceToSigned(Vector3(0.0f, 0.0f, 0.0f)), -10.0f,
                kEps);
    EXPECT_NEAR(pDist.distanceTo(Vector3(0.0f, 0.0f, 0.0f)), 10.0f, kEps);
}

// --- Triangle ---

TEST(TriangleTest, VerticesCenterAndNormal)
{
    Triangle tri(Vector3(0.0f, 0.0f, 0.0f), Vector3(3.0f, 0.0f, 0.0f),
                 Vector3(0.0f, 6.0f, 0.0f));

    ExpectVec3Near(tri.vertex(0), Vector3(0.0f, 0.0f, 0.0f));
    ExpectVec3Near(tri.vertex(1), Vector3(3.0f, 0.0f, 0.0f));
    ExpectVec3Near(tri.vertex(2), Vector3(0.0f, 6.0f, 0.0f));
    ExpectVec3Near(tri.center(), Vector3(1.0f, 2.0f, 0.0f));

    // Engine convention: normal = normalize((v2 - v0) x (v1 - v0))
    const Vector3 n = tri.normal();
    EXPECT_NEAR(n.magnitude(), 1.0f, kEps);
    ExpectVec3Near(n, Vector3::NegativeZ());
    EXPECT_NEAR(n.dot(tri.vertex(1) - tri.vertex(0)), 0.0f, kEps);
    EXPECT_NEAR(n.dot(tri.vertex(2) - tri.vertex(0)), 0.0f, kEps);

    // Mutable vertex accessor
    tri.vertex(2) = Vector3(0.0f, 0.0f, 9.0f);
    ExpectVec3Near(tri.center(), Vector3(1.0f, 0.0f, 3.0f));
}

// --- QuickHull & ConvexHull ---

TEST(QuickHullTest, ComputesValidConvexHullForBoxWithInteriorPoints)
{
    // QuickHull uses EPSILON = 3.5f internally, so use coordinates well above
    // that scale.
    const std::vector<Vector3> cloud = {
        // 8 corners of [-100, 100]^3
        Vector3(-100.0f, -100.0f, -100.0f),
        Vector3(100.0f, -100.0f, -100.0f),
        Vector3(100.0f, 100.0f, -100.0f),
        Vector3(-100.0f, 100.0f, -100.0f),
        Vector3(-100.0f, -100.0f, 100.0f),
        Vector3(100.0f, -100.0f, 100.0f),
        Vector3(100.0f, 100.0f, 100.0f),
        Vector3(-100.0f, 100.0f, 100.0f),
        // Interior points that should not protrude outside the hull
        Vector3(0.0f, 0.0f, 0.0f),
        Vector3(25.0f, -30.0f, 15.0f),
        Vector3(-40.0f, 50.0f, -20.0f),
    };

    QuickHullSolver solver;
    solver.computeConvexHull(cloud);

    std::unique_ptr<ConvexHull> hull(solver.getHull());
    ASSERT_NE(hull, nullptr);

    const auto& verts = hull->getVertexBuffer();
    const auto& indices = hull->getIndexBuffer();
    EXPECT_EQ(verts.size(), 8u);
    ASSERT_FALSE(indices.empty());
    EXPECT_EQ(indices.size() % 3u, 0u);

    // Every triangle index is valid and every input point lies on/inside every
    // face plane.
    for (size_t i = 0; i < indices.size(); i += 3)
    {
        ASSERT_LT(indices[i], verts.size());
        ASSERT_LT(indices[i + 1], verts.size());
        ASSERT_LT(indices[i + 2], verts.size());

        const Triangle face(verts[indices[i]], verts[indices[i + 1]],
                            verts[indices[i + 2]]);
        const Vector3 n = face.normal();
        for (const Vector3& pt : cloud)
        {
            const float signedDist = (pt - face.vertex(0)).dot(n);
            EXPECT_LE(signedDist, 4.0f);
        }
    }

    // Closest face to origin for [-100, 100]^3 should be at distance 100
    float closestDist = 0.0f;
    const Triangle closest = solver.closestFaceToOrigin(&closestDist);
    EXPECT_NEAR(closestDist, 100.0f, 1.0f);
    EXPECT_NEAR(closest.normal().magnitude(), 1.0f, kEps);

    // Adding an exterior point expands the hull
    const Vector3 spike(0.0f, 250.0f, 0.0f);
    solver.addPointToHull(spike);
    std::unique_ptr<ConvexHull> expandedHull(solver.getHull());
    const auto& expandedVerts = expandedHull->getVertexBuffer();
    const bool containsSpike = std::any_of(
        expandedVerts.begin(), expandedVerts.end(),
        [&spike](const Vector3& v) { return (v - spike).magnitude() < kEps; });
    EXPECT_TRUE(containsSpike);

    // Transform vertices on the ConvexHull
    Transform xform;
    xform.setPosition(10.0f, 20.0f, 30.0f);
    const Vector3 beforeFirst = hull->getVertexBuffer()[0];
    hull->transformPoints(&xform);
    ExpectVec3Near(hull->getVertexBuffer()[0],
                   beforeFirst + Vector3(10.0f, 20.0f, 30.0f));
}

} // namespace
