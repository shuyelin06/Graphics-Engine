#pragma once

#include <cstdint>
#include <string>

#include "VisualDebug.h"
#include "core/Camera.h"
#include "core/Device.h"
#include "lights/LightManager.h"
#include "pipeline/RenderManager.h"
#include "postfx/PostFXManager.h"
#include "resources/MaterialManager.h"
#include "resources/ResourceManager.h"
#include "terrain2D/Terrain2DManager.h"

struct ID3D11Device;
struct ID3D11DeviceContext;

namespace Engine
{
class Scene;

namespace Graphics
{
class Texture;

class ResourceManager;
class MaterialManager;
class PostFXManager;
class RenderScene;
class VisualDebug;

struct MainRenderTargets
{
    std::shared_ptr<Texture> colorMain = nullptr;
    std::shared_ptr<Texture> colorAlt = nullptr;
    std::shared_ptr<Texture> depthMain = nullptr;

    std::shared_ptr<RenderTarget> colorMainTarget = nullptr;
    std::shared_ptr<RenderTarget> colorAltTarget = nullptr;
    std::shared_ptr<RenderTarget> depthTarget = nullptr;

    inline void swapActiveRenderTarget()
    {
        std::swap(colorMain, colorAlt);
        std::swap(colorMainTarget, colorAltTarget);
    }
};

// VisualSystem Class:
// Provides an interface for the application's graphics.
// VisualSystem is in charge of the different rendering passes;
// pipeline provides a convenient interface for some functionality.
class VisualSystem
{
  private:
    // Frame
    uint64_t frame = 0;

    // Managers
    std::unique_ptr<Device> device;
    std::unique_ptr<DeviceContext> context;

    std::unique_ptr<MainRenderTargets> render_targets;

    std::unique_ptr<VisualDebug> visual_debug;
    std::unique_ptr<ResourceManager> resource_manager;
    std::unique_ptr<MaterialManager> material_manager;
    std::unique_ptr<RenderManager> render_manager;
    std::unique_ptr<PostFXManager> postfx_manager;
    std::unique_ptr<RenderScene> render_scene;

    std::unique_ptr<Terrain2DManager> terrain2D;
    LightManager* light_manager;

    bool wireframeToggle = false;
    uint8_t anisotropicSamples = 4;

  public:
    VisualSystem(HWND window);
    ~VisualSystem();

    // Call these functions to render the scene. Renders an entire scene
    void renderPrepare(const Scene& scene);
    void renderPerform();

    const Camera& getMainCamera() const;

    bool captureMainTargetToPNG(const std::string& filePath);

    // clang-format off
    Device* getDevice() const { return device.get(); }
    ResourceManager* getResourceManager() const { return resource_manager.get(); }
    MaterialManager* getMaterialManager() const { return material_manager.get(); }
    PostFXManager* getPostFXManager() const { return postfx_manager.get(); }
    RenderManager* getRenderManager() const { return render_manager.get(); }
    LightManager* getLightManager() const { return light_manager; }
    VisualDebug* getVisualDebug() const { return visual_debug.get(); };
    MainRenderTargets* getMainRenderTargets() const { return render_targets.get(); }
    // clang-format on

  private:
    void initializeMainRenderTargets(Device* device,
                                     unsigned int width,
                                     unsigned int height);

    void beginRenderFrame();
    void endRenderFrame();

    void doCoreUI();
    void doRenderDocUI();
};
} // namespace Graphics
} // namespace Engine