
// Ensure that the UNICODE symbol is defined
#ifndef UNICODE
#define UNICODE
#endif

// Assertions
#include <assert.h>

// Win32 Library Include
#include <WindowsX.h> // Input Macros
#include <windows.h>

// Direct 3D 11 Library Includes
#include <d3d11.h>       // Direct 3D Interface
#include <d3dcompiler.h> // Shader Compiler
#include <dxgi.h>        // DirectX Driver Interface

// Indicates Visual C++ to leave a command in the object file, which can be read
// by the linker when it processes object files. Tells the linker to add the
// "library" library to the list of library dependencies
#pragma comment(lib, "user32")          // link against the win32 library
#pragma comment(lib, "d3d11.lib")       // direct3D library
#pragma comment(lib, "dxgi.lib")        // directx graphics interface
#pragma comment(lib, "d3dcompiler.lib") // shader compiler

#include <stdlib.h>
#include <time.h>

#include <mutex>
#include <thread>

#include "GlobalConfig.h"
#include "core/CommandLine.h"
#include "core/ThreadPool.h"
#include "input/FlyCameraController.h"
#include "input/InputSystem.h"
#include "rendering/ImGui.h"
#include "rendering/VisualDebug.h"
#include "rendering/VisualSystem.h"
#include "scene/Scene.h"
#include "scene/SceneInspectorImGui.h"

#include "util/RenderDoc.h"

#include "core/JobGraph.h"

#include "util/Logging.h"
#include "util/Profiling.h"

// --- TEST

// ---

using namespace std::chrono;
using namespace Engine;
using namespace Engine::Input;
using namespace Engine::Graphics;

// Handles windows messages, including input.
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam);

// Static reference to the input system for use in the window message callback
static InputSystem* input_system_handle;

// Main Function
int WINAPI wWinMain(HINSTANCE hInstance,
                    HINSTANCE hPrevInstance,
                    PWSTR pCmdLine,
                    int nCmdShow)
{
    Logging::InitializeLogging("Engine.log");

    const CommandLineArgs cmd_args = CommandLine::Parse(pCmdLine);
    if (const std::optional<int> exit_code =
            CommandLine::ProcessEarlyCommands(cmd_args))
    {
        Logging::ShutdownLogging();
        return *exit_code;
    }

    RenderDoc::InitializeRenderDoc();

    // Create a Window Class with the OS
    const wchar_t CLASS_NAME[] = L"Main";

    WNDCLASS wc = {};

    wc.lpfnWndProc = WindowProc;   // Function pointer to WindowProc
    wc.hInstance = hInstance;      // Handle to this application instance
    wc.lpszClassName = CLASS_NAME; // String identifying the window class

    RegisterClass(&wc);

    // Create a window instance from this class. HWND will contain a handle
    // to the window created.
    HWND hwnd = CreateWindowEx(0,                  // Optional window styles.
                               CLASS_NAME,         // Window class
                               L"Engine",          // Window text
                               WS_BORDER,          // Window style

                               // Size and position
                               CW_USEDEFAULT, CW_USEDEFAULT, 960, 640,

                               NULL,      // Parent window
                               NULL,      // Menu
                               hInstance, // Instance handle
                               NULL       // Additional application data
    );

    assert(hwnd != NULL); // Check Success

    ShowWindow(hwnd, nCmdShow); // Set Window Visible

    // Seed Random Number Generator
    srand(0);

    // --- Create my Systems ---
    // --- Create my ThreadPool ---
    const int num_worker_threads = std::thread::hardware_concurrency() - 1;
    ThreadPool::InitializeThreadPool();

    InputSystem input_system = InputSystem(hwnd);
    input_system_handle = &input_system;
    VisualSystem visual_system = VisualSystem(hwnd);

    // --- Create my Scene ---
    Scene scene;
    SceneInspectorImGui scene_inspector(scene);

    Math::CFrame initialCameraCFrame;
    initialCameraCFrame.setPosition(Vector3(0, 75, 0));
    const CameraEntityHandle mainCamera =
        scene.createCamera("Main Camera", initialCameraCFrame);
    scene.setActiveCamera(mainCamera);

    FlyCameraController fly_camera;

    auto createMacaroni = [&scene](const std::string& name,
                                   const Vector3& position, float scale) {
        Math::Transform transform;
        transform.setPosition(position);
        transform.setScale(scale, scale, scale);
        return scene.createMesh(name, MeshDesc{"Macaroni3.gltf"},
                                MaterialDesc{"MacTex.png"}, transform);
    };

    createMacaroni("Macaroni Center", Vector3(0, 0, 0), 250.f);
    createMacaroni("Macaroni Top", Vector3(0, 200.f, 0), 250.f);
    createMacaroni("Macaroni Bottom", Vector3(0, -200.f, 0), 250.f);

    // --- TESTING ENVIRONMENT

    // ---

    // Begin window messaging loop
    MSG msg = {};
    bool close = false;
    uint64_t frames_rendered = 0;
    bool capture_ok = true;

    // These variables are being used to enforce the application's framerate.
    const auto fps_limit_inv = duration_cast<system_clock::duration>(
        duration<double>{1.f / FRAMES_PER_SECOND});
    auto frame_begin = system_clock::now();
    auto frame_end = frame_begin + fps_limit_inv;
#if defined(_DEBUG)
    // These variables are being used to track the application's framerate
    auto cur_time_in_seconds = time_point_cast<seconds>(frame_begin);
    auto prev_time_in_seconds = cur_time_in_seconds;
    unsigned int cur_fps_count = 0;
    unsigned int prev_fps_count = 0;
#endif

    // Main loop: runs once per frame
    while (!close)
    {
        // Drain and process all queued input messages
        while (PeekMessage(&msg, NULL, 0, 0, PM_REMOVE))
        {
            TranslateMessage(&msg);
            DispatchMessage(&msg);

            if (msg.message == WM_QUIT)
                close = true;
        }

#if defined(_DEBUG) // ImGui Display
        if (ImGui::BeginMenu("Core"))
        {
            if (const CameraEntity* activeCamera =
                    scene.getActiveCameraEntity())
            {
                const Vector3& cam_pos =
                    activeCamera->getCFrame().getPosition();
                ImGui::Text("Position: %f %f %f", cam_pos.x, cam_pos.y,
                            cam_pos.z);
            }
            else
            {
                ImGui::Text("Position: (no active camera)");
            }
            ImGui::Separator();
            ImGui::Text("FPS: %i", prev_fps_count);
            ImGui::Separator();
            ImGui::Text("Pending Jobs: %i", ThreadPool::GetNumberPendingJobs());
            ImGui::Text("Active Workers: %i",
                        ThreadPool::GetNumberActiveWorkers());

            ImGui::EndMenu();
        }
#endif

        //VisualDebug::DrawPoint(Vector3(0, 0, 0), 2.5f);

        // Dispatch Input Data
        input_system.update();

        if (CameraEntity* activeCamera = scene.getActiveCameraEntity())
        {
            Math::CFrame cframe = activeCamera->getCFrame();
            const bool allowKeyboard = !ImGuiHelper::WantsTextInput();
            const bool allowMouse = !ImGuiHelper::WantsCaptureMouse();

            const bool cframeChanged = fly_camera.update(
                cframe, 1.f / FRAMES_PER_SECOND, allowKeyboard, allowMouse); 
            if (cframeChanged)
            {
                activeCamera->setCFrame(cframe);
            }
        }

        visual_system.renderPrepare(scene);
        scene.clearDirtyState();
        visual_system.renderPerform();
        frames_rendered++;

        if (!cmd_args.capture_path.empty() &&
            frames_rendered == cmd_args.max_frames.value_or(1))
        {
            capture_ok =
                visual_system.captureMainTargetToPNG(cmd_args.capture_path);
        }

        if (cmd_args.max_frames && frames_rendered >= *cmd_args.max_frames)
        {
            close = true;
        }

        // We finished our frame. See how many milliseconds we took
        // and stall (if needed) until the next frame
#if defined(_DEBUG)
        cur_time_in_seconds = time_point_cast<seconds>(system_clock::now());
        cur_fps_count++;

        if (cur_time_in_seconds != prev_time_in_seconds)
        {
            prev_fps_count = cur_fps_count;
            prev_time_in_seconds = cur_time_in_seconds;
            cur_fps_count = 0;
        }
#endif

        if (!close)
        {
            std::this_thread::sleep_until(frame_end);
            frame_begin = frame_end;
            frame_end = frame_begin + fps_limit_inv;
        }
    }

    // Shutdown all systems
    ThreadPool::DestroyThreadPool();

    Logging::ShutdownLogging();

    // Finish
    return capture_ok ? 0 : 1;
}

// Defines the behavior of the window (appearance, user interaction, etc)
LRESULT CALLBACK WindowProc(HWND hwnd, UINT uMsg, WPARAM wParam, LPARAM lParam)
{
    // Escape will always quit the application, just in case
    if (uMsg == WM_DESTROY || (uMsg == WM_KEYDOWN && wParam == VK_ESCAPE))
    {
        ClipCursor(NULL);
        PostQuitMessage(0);
        return 0;
    }

#if defined(_DEBUG)
    // ImGui Input
    extern IMGUI_IMPL_API LRESULT ImGui_ImplWin32_WndProcHandler(
        HWND hWnd, UINT msg, WPARAM wParam, LPARAM lParam);
    if (ImGui_ImplWin32_WndProcHandler(hwnd, uMsg, wParam, lParam))
        return true;
#endif

    // Input System Input
    if (input_system_handle->dispatchWin32Input(hwnd, uMsg, wParam, lParam))
        return true;

    // Default Window Behavior
    return DefWindowProc(hwnd, uMsg, wParam, lParam);
}