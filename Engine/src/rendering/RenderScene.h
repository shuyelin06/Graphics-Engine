#pragma once

#include <cstdint>
#include <memory>
#include <vector>

#include "core/Camera.h"
#include "pipeline/RenderManager.h"
#include "scene/MeshEntity.h"

namespace Engine
{
class Scene;

namespace Graphics
{
struct Geometry;
class Material;
class MaterialManager;
class ResourceManager;

// Renderer-side mirror of Scene's renderable meshes and main camera.
// Consumes dirty flags from const Scene& during VisualSystem::renderPrepare()
// and translates them into ResourceManager, MaterialManager, and RenderManager
// calls.
class RenderScene
{
  public:
    RenderScene(ResourceManager* resourceManager,
                MaterialManager* materialManager,
                RenderManager* renderManager);
    ~RenderScene();

    void sync(const Scene& scene);

    const Camera& getMainCamera() const { return mainCamera; }

  private:
    struct RenderMeshEntry
    {
        DrawBlockHandle drawBlock;
        std::shared_ptr<Geometry> mesh = nullptr;
        std::shared_ptr<Material> material = nullptr;
    };

    void syncCamera(const Scene& scene);
    void syncMeshes(const Scene& scene);
    void processDirtyMeshEntity(MeshEntityHandle handle, const MeshEntity& entity);

    ResourceManager* resourceManager = nullptr;
    MaterialManager* materialManager = nullptr;
    RenderManager* renderManager = nullptr;

    Camera mainCamera;
    std::vector<RenderMeshEntry> meshEntries;
};

} // namespace Graphics
} // namespace Engine
