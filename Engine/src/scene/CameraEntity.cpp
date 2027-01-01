#include "CameraEntity.h"

#include <utility>

namespace Engine
{
CameraEntity::CameraEntity(std::string newName,
                           const Math::CFrame& newCFrame,
                           float newFov,
                           float newZNear,
                           float newZFar)
    : name(std::move(newName))
    , cframe(newCFrame)
    , fov(newFov)
    , zNear(newZNear)
    , zFar(newZFar)
    , dirty(false)
{
}

void CameraEntity::setName(std::string newName) { name = std::move(newName); }

void CameraEntity::setCFrame(const Math::CFrame& newCFrame)
{
    cframe = newCFrame;
    dirty = true;
}

void CameraEntity::setFov(float newFov)
{
    fov = newFov;
    dirty = true;
}

void CameraEntity::setZNear(float newZNear)
{
    zNear = newZNear;
    dirty = true;
}

void CameraEntity::setZFar(float newZFar)
{
    zFar = newZFar;
    dirty = true;
}

void CameraEntity::setParams(float newFov, float newZNear, float newZFar)
{
    fov = newFov;
    zNear = newZNear;
    zFar = newZFar;
    dirty = true;
}

void CameraEntity::clearDirtyFlag() { dirty = false; }

} // namespace Engine
