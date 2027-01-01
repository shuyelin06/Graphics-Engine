#pragma once

#include <cstdint>
#include <string>

#include "math/CFrame.h"

namespace Engine
{
struct CameraEntityHandle
{
    static constexpr uint32_t kInvalid = UINT32_MAX;
    uint32_t id = kInvalid;

    bool isValid() const { return id != kInvalid; }
    bool operator==(const CameraEntityHandle&) const = default;
};

class Scene;

class CameraEntity
{
  public:
    CameraEntity() = default;
    CameraEntity(std::string newName,
                 const Math::CFrame& newCFrame = Math::CFrame(),
                 float newFov = 1.2f,
                 float newZNear = 5.f,
                 float newZFar = 1500.f);
    ~CameraEntity() = default;

    const std::string& getName() const { return name; }
    const Math::CFrame& getCFrame() const { return cframe; }
    float getFov() const { return fov; }
    float getZNear() const { return zNear; }
    float getZFar() const { return zFar; }
    bool isDirty() const { return dirty; }

    void setName(std::string newName);
    void setCFrame(const Math::CFrame& newCFrame);
    void setFov(float newFov);
    void setZNear(float newZNear);
    void setZFar(float newZFar);
    void setParams(float newFov, float newZNear, float newZFar);

  private:
    friend class Scene;

    void clearDirtyFlag();

    std::string name;
    Math::CFrame cframe;
    float fov = 1.2f;
    float zNear = 5.f;
    float zFar = 1500.f;
    bool dirty = false;
};

} // namespace Engine
