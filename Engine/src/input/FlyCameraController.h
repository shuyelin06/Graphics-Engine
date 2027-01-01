#pragma once

#include "math/Quaternion.h"
#include "math/Transform.h"
#include "math/Vector3.h"

namespace Engine
{
namespace Input
{

class FlyCameraController
{
  private:
    Math::Vector3 velocity = Math::Vector3(0, 0, 0);
    Math::Quaternion xRotation;
    Math::Quaternion yRotation;
    float prev_x = 0.f;
    float prev_y = 0.f;

  public:
    void update(Math::Transform& transform, float delta_time);
};

} // namespace Input
} // namespace Engine
