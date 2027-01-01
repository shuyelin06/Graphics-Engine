#pragma once

#include "Matrix4.h"
#include "Quaternion.h"
#include "Vector3.h"

namespace Engine
{
namespace Math
{
// Coordinate Frame:
// Position (Vector3) + Rotation (Quaternion)
class CFrame
{
  private:
    Vector3 position;
    Quaternion rotation;

  public:
    CFrame();
    CFrame(const Vector3& pos, const Quaternion& rot);
    ~CFrame();

    const Vector3& getPosition() const;
    const Quaternion& getRotation() const;

    void setPosition(const Vector3& newPosition);
    void offsetPosition(const Vector3& offset);
    void setRotation(const Quaternion& newRotation);

    Vector3 forward() const;
    Vector3 backward() const;
    Vector3 right() const;
    Vector3 left() const;
    Vector3 up() const;
    Vector3 down() const;

    Matrix4 generateLocalMatrix() const;
};

} // namespace Math
} // namespace Engine