#include "FlyCameraController.h"

#include "InputState.h"

namespace Engine
{
using namespace Math;

namespace Input
{

bool FlyCameraController::update(CFrame& cframe,
                                 float delta_time,
                                 bool allowKeyboard,
                                 bool allowMouse)
{
    bool changed = false;

    if (allowKeyboard)
    {
        Vector3 movementVector = Vector3(0, 0, 0);

        if (InputState::IsSymbolActive(KEY_W))
            movementVector += cframe.forward();
        if (InputState::IsSymbolActive(KEY_S))
            movementVector += cframe.backward();
        if (InputState::IsSymbolActive(KEY_A))
            movementVector += cframe.left();
        if (InputState::IsSymbolActive(KEY_D))
            movementVector += cframe.right();
        if (InputState::IsSymbolActive(KEY_Q))
            movementVector += cframe.down();
        if (InputState::IsSymbolActive(KEY_E))
            movementVector += cframe.up();

        constexpr float ACCELERATION = 20.0f;
        constexpr float DECAY = 10.0f;
        constexpr float TERMINAL_VELOCITY = 40.0f;

        if (movementVector.magnitude() != 0.f)
        {
            velocity += movementVector.unit() * ACCELERATION * delta_time;
        }
        else
        {
            const float currentSpeed = velocity.magnitude();
            const float decayDelta = DECAY * delta_time;
            if (currentSpeed <= decayDelta)
            {
                velocity = Vector3(0, 0, 0);
            }
            else
            {
                velocity -= velocity.unit() * decayDelta;
            }
        }

        const float speed = velocity.magnitude();
        if (speed > TERMINAL_VELOCITY)
        {
            velocity *= TERMINAL_VELOCITY / speed;
        }

        if (velocity.magnitude() > 0.f)
        {
            cframe.offsetPosition(velocity * delta_time);
            changed = true;
        }
    }
    else
    {
        velocity = Vector3(0, 0, 0);
    }

    const float new_pos_x = InputState::DeviceXCoordinate();
    const float new_pos_y = InputState::DeviceYCoordinate();

    if (allowMouse && InputState::IsSymbolActive(DEVICE_ALT_INTERACT))
    {
        const float x_delta = new_pos_x - prev_x;
        const float y_delta = prev_y - new_pos_y;

        if (x_delta != 0.f || y_delta != 0.f)
        {
            xRotation *= Quaternion::RotationAroundAxis(Vector3::PositiveY(),
                                                        x_delta * 5.0f);
            yRotation *= Quaternion::RotationAroundAxis(Vector3::PositiveX(),
                                                        y_delta * 5.0f);

            cframe.setRotation(xRotation * yRotation);
            changed = true;
        }
    }

    prev_x = new_pos_x;
    prev_y = new_pos_y;

    return changed;
}

} // namespace Input
} // namespace Engine
