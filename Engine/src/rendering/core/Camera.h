#pragma once

#include <variant>

#include "math/CFrame.h"
#include "math/Matrix4.h"

#include "Frustum.h"

namespace Engine
{
using namespace Math;

namespace Graphics
{
struct CameraDesc
{
    CFrame cframe;
    float fov = 1.2f;
    float zNear = 5.f;
    float zFar = 1500.f;
};

// Camera Class:
// Represents the scene's camera, where everything
// on the screen is rendered from the camera's point of view.
// Unless otherwise rotated, the camera's default view
// is in the +Z axis.
class Camera
{
  protected:
    float fov = 1.2f;
    float z_near = 5.f;
    float z_far = 1500.f;

    // Frustum Matrix
    // Projects camera space coordiantes into the normalized
    // unit cube from [-1,1] x [-1,1] x [0,1]
    Matrix4 frustum_matrix;

    // Local -> World Matrix
    // Mirrors the camera object's transform,
    // and is used to compute the local to world matrix
    Matrix4 local_to_world_matrix;

  public:
    Camera();
    ~Camera();

    // Updating
    void update(const CameraDesc& desc);

    struct UpdatePacket
    {
        enum class Property
        {
            LocalMatrix,
            FOV,
            ZNear,
            ZFar,
        };
        Property type;

        std::variant<Matrix4, float> data;
    };
    void update(const UpdatePacket& packet);

    // Get the camera's attributes
    const Vector3 forward() const;
    const Vector3& getPosition() const;

    float getZNear() const;
    float getZFar() const;

    Frustum frustum() const;

    // World -> Camera Matrix
    const Matrix4 getWorldToCameraMatrix(void) const;
    // Camera -> Projected Space Matrix
    const Matrix4 getFrustumMatrix(void) const;

  private:
    void computeFrustumMatrix();
};
} // namespace Graphics
} // namespace Engine