#include "CFrame.h"

namespace Engine
{
namespace Math
{
CFrame::CFrame()
    : position(0, 0, 0)
    , rotation()
{
}
CFrame::CFrame(const Vector3& pos, const Quaternion& rot)
{
    position = pos;
    rotation = rot;
}
CFrame::~CFrame() = default;

const Vector3& CFrame::getPosition() const
{
    return position;
}
const Quaternion& CFrame::getRotation() const
{
    return rotation;
}

void CFrame::setPosition(const Vector3& newPosition)
{
    position = newPosition;
}
void CFrame::offsetPosition(const Vector3& offset)
{
    position += offset;
}
void CFrame::setRotation(const Quaternion& newRotation)
{
    rotation = newRotation;
}

Vector3 CFrame::forward() const
{
    return rotation.rotationMatrix3() * Vector3::PositiveZ();
}
Vector3 CFrame::backward() const
{
    return -forward();
}
Vector3 CFrame::right() const
{
    return rotation.rotationMatrix3() * Vector3::PositiveX();
}
Vector3 CFrame::left() const
{
    return -right();
}
Vector3 CFrame::up() const
{
    return rotation.rotationMatrix3() * Vector3::PositiveY();
}
Vector3 CFrame::down() const
{
    return -up();
}

Matrix4 CFrame::generateLocalMatrix() const
{
    return Matrix4(1, 0, 0, position.x, // Row 1
                   0, 1, 0, position.y, // Row 2
                   0, 0, 1, position.z, // Row 3
                   0, 0, 0, 1) *
           rotation.rotationMatrix4(); // Row 4
}

} // namespace Math
} // namespace Engine