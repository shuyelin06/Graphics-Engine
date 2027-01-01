#include "FlyCameraController.h"

#include "InputState.h"

namespace Engine
{
using namespace Math;

namespace Input
{

void FlyCameraController::update(Transform& transform, float delta_time)
{
    Vector3 movementVector = Vector3(0, 0, 0);

    if (InputState::IsSymbolActive(KEY_W))
        movementVector += transform.forward();
    if (InputState::IsSymbolActive(KEY_S))
        movementVector += transform.backward();
    if (InputState::IsSymbolActive(KEY_A))
        movementVector += transform.left();
    if (InputState::IsSymbolActive(KEY_D))
        movementVector += transform.right();
    if (InputState::IsSymbolActive(KEY_Q))
        movementVector += transform.down();
    if (InputState::IsSymbolActive(KEY_E))
        movementVector += transform.up();

    constexpr float ACCELERATION = 20.0f;
    constexpr float DECAY = 10.0f;
    constexpr float TERMINAL_VELOCITY = 40.0f;

    Vector3 acceleration = Vector3(0, 0, 0);
    if (movementVector.magnitude() != 0.f)
    {
        acceleration = movementVector.unit() * ACCELERATION;
    }
    else if (velocity.magnitude() > 0.f)
    {
        acceleration = -velocity.unit() * DECAY;
    }

    const float new_pos_x = InputState::DeviceXCoordinate();
    const float new_pos_y = InputState::DeviceYCoordinate();

    if (InputState::IsSymbolActive(DEVICE_ALT_INTERACT))
    {
        const float x_delta = new_pos_x - prev_x;
        const float y_delta = prev_y - new_pos_y;

        xRotation *=
            Quaternion::RotationAroundAxis(Vector3::PositiveY(), x_delta * 5.0f);
        yRotation *=
            Quaternion::RotationAroundAxis(Vector3::PositiveX(), y_delta * 5.0f);

        transform.setRotation(xRotation * yRotation);
    }

    prev_x = new_pos_x;
    prev_y = new_pos_y;

    velocity += acceleration * delta_time;
    const float speed = velocity.magnitude();
    if (speed > TERMINAL_VELOCITY)
    {
        velocity *= TERMINAL_VELOCITY / speed;
    }
    transform.offsetPosition(velocity * delta_time);
}

} // namespace Input
} // namespace Engine
