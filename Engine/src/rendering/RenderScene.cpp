#include "RenderScene.h"

#include <assert.h>

#include "core/BitFlags.h"
#include "rendering/resources/MaterialManager.h"
#include "rendering/resources/ResourceManager.h"
#include "scene/Scene.h"

namespace Engine
{
namespace Graphics
{
RenderScene::RenderScene(ResourceManager* resourceManager,
                         MaterialManager* materialManager,
                         RenderManager* renderManager)
    : resourceManager(resourceManager)
    , materialManager(materialManager)
    , renderManager(renderManager)
{
    assert(resourceManager != nullptr);
    assert(materialManager != nullptr);
    assert(renderManager != nullptr);
}

RenderScene::~RenderScene()
{
    for (RenderMeshEntry& entry : meshEntries)
    {
        if (entry.drawBlock.isValid())
        {
            renderManager->removeDrawBlock(entry.drawBlock);
        }
    }
    meshEntries.clear();
}

void RenderScene::sync(const Scene& scene)
{
    syncCamera(scene);
    syncMeshes(scene);
}

void RenderScene::syncCamera(const Scene& scene)
{
    if (!scene.isCameraDirty())
    {
        return;
    }

    CameraDesc desc;
    if (const CameraEntity* activeCamera = scene.getActiveCameraEntity())
    {
        desc.cframe = activeCamera->getCFrame();
        desc.fov = activeCamera->getFov();
        desc.zNear = activeCamera->getZNear();
        desc.zFar = activeCamera->getZFar();
    }
    mainCamera.update(desc);
}

void RenderScene::syncMeshes(const Scene& scene)
{
    scene.visitDirtyMeshes(
        [this](MeshEntityHandle handle, const MeshEntity& entity) {
            processDirtyMeshEntity(handle, entity);
        });
}

void RenderScene::processDirtyMeshEntity(MeshEntityHandle handle,
                                         const MeshEntity& entity)
{
    assert(handle.isValid());
    MeshEntityDirtyFlags flags = entity.getDirtyFlags();

    if (hasFlag(flags, MeshEntityDirtyFlags::Removed))
    {
        // Removed and added before we ever saw it.
        if (hasFlag(flags, MeshEntityDirtyFlags::Added))
        {
            return;
        }

        assert(handle.id < meshEntries.size());
        RenderMeshEntry& entry = meshEntries[handle.id];
        if (entry.drawBlock.isValid())
        {
            renderManager->removeDrawBlock(entry.drawBlock);
        }
        entry = RenderMeshEntry{};
        return;
    }

    if (hasFlag(flags, MeshEntityDirtyFlags::Added))
    {
        if (handle.id >= meshEntries.size())
        {
            meshEntries.resize(static_cast<size_t>(handle.id) + 1);
        }

        flags |= MeshEntityDirtyFlags::MeshDirty |
                 MeshEntityDirtyFlags::MaterialDirty |
                 MeshEntityDirtyFlags::TransformDirty;
    }

    assert(handle.id < meshEntries.size());
    RenderMeshEntry& entry = meshEntries[handle.id];

    // Pass 1: Resolve dirty descriptors into GPU resources
    if (hasFlag(flags, MeshEntityDirtyFlags::MeshDirty))
    {
        const std::string& meshPath = entity.getMeshDesc().path;
        entry.mesh = meshPath.empty()
                         ? nullptr
                         : resourceManager->LoadMeshFromFile(meshPath);
    }

    if (hasFlag(flags, MeshEntityDirtyFlags::MaterialDirty))
    {
        const std::string& colormap = entity.getMaterialDesc().colormap;
        if (colormap.empty())
        {
            entry.material = nullptr;
        }
        else
        {
            MaterialManager::DefaultMaterialParams params;
            params.colormap = colormap;
            entry.material = materialManager->createMaterial(params);
        }
    }

    // Pass 2: Sync DrawBlock registration and instance data with RenderManager
    const bool rebuildDrawBlock =
        hasFlag(flags, MeshEntityDirtyFlags::MeshDirty) ||
        hasFlag(flags, MeshEntityDirtyFlags::MaterialDirty);

    if (rebuildDrawBlock)
    {
        if (entry.drawBlock.isValid())
        {
            renderManager->removeDrawBlock(entry.drawBlock);
            entry.drawBlock = {};
        }

        if (entry.mesh && entry.material)
        {
            DrawBlock drawBlock;
            drawBlock.initialize(entry.mesh, entry.material);
            entry.drawBlock = renderManager->addDrawBlock(drawBlock);
        }
    }

    if (entry.drawBlock.isValid())
    {
        if (rebuildDrawBlock ||
            hasFlag(flags, MeshEntityDirtyFlags::TransformDirty))
        {
            InstanceData instanceData{};
            instanceData.mLocalToWorld =
                entity.getTransform().transformMatrix();
            instanceData.mNormalTransform =
                instanceData.mLocalToWorld.inverse().transpose();
            renderManager->updateInstanceData(entry.drawBlock, instanceData);
        }
    }
}

} // namespace Graphics
} // namespace Engine
