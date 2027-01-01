#pragma once

#include "CFrame.h"
#include "Matrix4.h"
#include "Quaternion.h"
#include "Vector3.h"

namespace Engine
{
namespace Math
{
// Class Transform:
// Contains the data and methods regarding
// an object's transform (CFrame + non-uniform scale)
class Transform
{
  private:
    CFrame cframe; // Position + Rotation
    Vector3 scale; // ScaleX, ScaleY, ScaleZ

  public:
    // Constructors
    Transform();
    explicit Transform(const CFrame& cframe,
                       const Vector3& scale = Vector3(1, 1, 1));

    // Coordinate frame (position + rotation)
    const CFrame& getCFrame() const;
    void setCFrame(const CFrame& newCFrame);

    // Get and set the transform properties
    const Vector3& getPosition() const;

    void setPosition(float x, float y, float z);
    void setPosition(const Vector3& pos);
    void offsetPosition(float x, float y, float z);
    void offsetPosition(const Vector3& offset);

    const Quaternion& getRotation() const;
    void setViewDirection(const Vector3& direction); // Set +Z in a Direction
    void lookAt(const Vector3& target);              // Sets Rotation to Target
    void setRotation(const Quaternion& quaterion);
    void setRotation(const Vector3& axis, float theta);
    void offsetRotation(const Vector3& axis, float theta);

    const Vector3& getScale() const;
    void setScale(float x, float y, float z);
    void setScale(const Vector3& scale);
    void offsetScale(float x, float y, float z);

    // Get directional vectors based on the rotation
    Vector3 forward(void) const;
    Vector3 backward(void) const;
    Vector3 right(void) const;
    Vector3 left(void) const;
    Vector3 up(void) const;
    Vector3 down(void) const;

    // Generates transformation matrices based off transform
    Matrix4 transformMatrix(void) const;

    Matrix4 scaleMatrix(void) const;
    Matrix4 rotationMatrix(void) const;
    Matrix4 translationMatrix(void) const;
};
} // namespace Math
} // namespace Engine