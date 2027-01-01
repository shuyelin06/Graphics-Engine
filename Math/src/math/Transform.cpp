#include "Transform.h"

#include <math.h>

#include "Compute.h"

using namespace std;

namespace Engine
{
namespace Math
{
// Default Constructor:
// Initializes transform with identity CFrame and unit scale
Transform::Transform()
    : cframe()
    , scale(1, 1, 1)
{
}

Transform::Transform(const CFrame& cframe, const Vector3& scale)
    : cframe(cframe)
    , scale(scale)
{
}

const CFrame& Transform::getCFrame() const
{
    return cframe;
}

void Transform::setCFrame(const CFrame& newCFrame)
{
    cframe = newCFrame;
}

// GetPosition:
// Gets an object's position
const Vector3& Transform::getPosition() const
{
    return cframe.getPosition();
}

// SetPosition:
// Changes the transform's position by setting it to given values
void Transform::setPosition(float x, float y, float z)
{
    cframe.setPosition(Vector3(x, y, z));
}

void Transform::setPosition(const Vector3& pos)
{
    cframe.setPosition(pos);
}

// OffsetPosition:
// Changes the transform's position by adding given values to it
void Transform::offsetPosition(float x, float y, float z)
{
    cframe.offsetPosition(Vector3(x, y, z));
}

void Transform::offsetPosition(const Vector3& offset)
{
    cframe.offsetPosition(offset);
}

// GetRotation:
// Returns an object's rotation
const Quaternion& Transform::getRotation() const
{
    return cframe.getRotation();
}

// Set Viewng Direction:
// Updates the object's rotation so that the object is facing the direction.
// Assumes that the object's "view" is on the +Z axis, and target is in the
// object's local space.
// TODO: Small bug causes rapid swapping of the rotation at specific directions
void Transform::setViewDirection(const Vector3& direc)
{
    const Vector3 direction = direc.unit();

    // Now, convert to spherical coordinates
    const Vector3 spherical_coords = EulerToSpherical(direction);
    const float theta = spherical_coords.y;
    const float phi = spherical_coords.z;

    // We can now determine our rotation quaternion from this. To convert
    // spherical to euler, we rotate about y by theta, then z by phi.
    const Quaternion y_rotate =
        Quaternion::RotationAroundAxis(Vector3::PositiveY(), theta);
    const Quaternion z_rotate =
        Quaternion::RotationAroundAxis(Vector3::PositiveZ(), phi);

    cframe.setRotation(z_rotate * y_rotate);
}

// LookAt:
// Sets the viewing direction so that the +Z axis is facing the target point
void Transform::lookAt(const Vector3& target)
{
    setViewDirection(target - cframe.getPosition());
}

// SetRotation:
void Transform::setRotation(const Quaternion& quaternion)
{
    cframe.setRotation(quaternion);
}

// Changes the transform's rotation to theta degrees around some axis in space
void Transform::setRotation(const Vector3& axis, float theta)
{
    cframe.setRotation(Quaternion::RotationAroundAxis(axis, theta));
}

// OffsetRotation
// Changes the transform's rotation by adding given values to it
void Transform::offsetRotation(const Vector3& axis, float theta)
{
    const Quaternion newRotation = Quaternion::RotationAroundAxis(axis, theta);
    cframe.setRotation(cframe.getRotation() * newRotation);
}

// GetScale:
// Get an object's scale
const Vector3& Transform::getScale() const
{
    return scale;
}

// SetScale:
// Changes the transform's scale by setting it to given values
void Transform::setScale(float x, float y, float z)
{
    scale.x = x;
    scale.y = y;
    scale.z = z;
}

void Transform::setScale(const Vector3& scale)
{
    setScale(scale.x, scale.y, scale.z);
}

// OffsetScale:
// Changes the transform's scale by adding given values to it
void Transform::offsetScale(float x, float y, float z)
{
    setScale(scale.x + x, scale.y + y, scale.z + z);
}

// ForwardVector:
// Returns the (local) forward vector for the transform. This is
// equivalent to the rotated Z-axis.
Vector3 Transform::forward(void) const
{
    return cframe.forward();
}

// BackwardVector:
// Returns the (local) backward vector for the transform.
// This is equivalent to the rotated negative Z-axis
Vector3 Transform::backward(void) const
{
    return cframe.backward();
}

// RightVector:
// Returns the (local) right vector for the transform.
// This is equivalent to the rotated X-axis
Vector3 Transform::right(void) const
{
    return cframe.right();
}

// LeftVector
// Returns the (local) left vector for the transform.
// This is equivalent to the rotated negative X-axis.
Vector3 Transform::left(void) const
{
    return cframe.left();
}

// UpVector:
// Returns the (local) up vector for the transform.
// This is equivalent to the rotated Y-axis.
Vector3 Transform::up(void) const
{
    return cframe.up();
}

// DownVector:
// Returns the (local) up vector for the transform.
// This is equivalent to the rotated negative Y-axis.
Vector3 Transform::down(void) const
{
    return cframe.down();
}

// TransformMatrix:
// Returns the 4x4 matrix representing the scale, rotation,
// and translations for a given transform
Matrix4 Transform::transformMatrix(void) const
{
    // CFrame::generateLocalMatrix() computes T * R, so (T * R) * S = T * R * S
    return cframe.generateLocalMatrix() * scaleMatrix();
}

// ScaleMatrix:
// Returns the scale matrix for the transform
Matrix4 Transform::scaleMatrix(void) const
{
    return Matrix4::T_Scale(scale.x, scale.y, scale.z);
}

// RotationMatrix:
// Returns the rotation matrix for the transform
Matrix4 Transform::rotationMatrix(void) const
{
    return cframe.getRotation().rotationMatrix4();
}

// TranslationMatrix:
// Returns the translation matrix for the transform
Matrix4 Transform::translationMatrix(void) const
{
    return Matrix4::T_Translate(cframe.getPosition());
}

} // namespace Math
} // namespace Engine