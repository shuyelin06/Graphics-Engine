#pragma once

#include <cstddef>
#include <string>

#include "core/SlotMap.h"
#include "scene/CameraEntity.h"
#include "scene/MeshEntity.h"

namespace Engine
{
// Lightweight scene frontend ("lightweight datamodel"). 
// - Callers look up entities by handle and invoke entity mutators (which flip dirty flags).
// - The renderer reads const Scene& during VisualSystem::renderPrepare() which traverses the dirty set, after which
//   the frame loop calls clearDirtyState() immediately afterward.
class Scene
{
  public:
    Scene() = default;
    ~Scene() = default;

    // Mesh entities
    MeshEntityHandle
    createMesh(std::string name,
               MeshDesc mesh,
               MaterialDesc material,
               const Math::Transform& transform = Math::Transform());
    void removeMesh(MeshEntityHandle handle);

    bool containsMesh(MeshEntityHandle handle) const;
    MeshEntity& getMesh(MeshEntityHandle handle);
    const MeshEntity& getMesh(MeshEntityHandle handle) const;
    size_t getMeshCount() const { return activeMeshCount; }

    template <typename Func> void visitMeshes(Func&& fn)
    {
        for (auto it = meshes.begin(); it != meshes.end(); ++it)
        {
            if (it->isRemoved())
            {
                continue;
            }
            fn(MeshEntityHandle{it.handle()}, *it);
        }
    }

    template <typename Func> void visitMeshes(Func&& fn) const
    {
        for (auto it = meshes.begin(); it != meshes.end(); ++it)
        {
            if (it->isRemoved())
            {
                continue;
            }
            fn(MeshEntityHandle{it.handle()}, *it);
        }
    }

    // Camera entities
    CameraEntityHandle
    createCamera(std::string name,
                 const Math::CFrame& cframe = Math::CFrame(),
                 float fov = 1.2f,
                 float zNear = 5.f,
                 float zFar = 1500.f);
    void removeCamera(CameraEntityHandle handle);

    bool containsCamera(CameraEntityHandle handle) const;
    CameraEntity& getCamera(CameraEntityHandle handle);
    const CameraEntity& getCamera(CameraEntityHandle handle) const;
    size_t getCameraCount() const { return cameras.getSize(); }

    void setActiveCamera(CameraEntityHandle handle);
    CameraEntityHandle getActiveCamera() const { return activeCamera; }
    CameraEntity* getActiveCameraEntity();
    const CameraEntity* getActiveCameraEntity() const;

    template <typename Func> void visitCameras(Func&& fn)
    {
        for (auto it = cameras.begin(); it != cameras.end(); ++it)
        {
            fn(CameraEntityHandle{it.handle()}, *it);
        }
    }

    template <typename Func> void visitCameras(Func&& fn) const
    {
        for (auto it = cameras.begin(); it != cameras.end(); ++it)
        {
            fn(CameraEntityHandle{it.handle()}, *it);
        }
    }

    // Renderer synchronization & frame lifecycle
    // Visits every mesh with pending dirty flags (including Removed tombstones)
    // so the renderer can sync its mirror before clearDirtyState() erases them.
    template <typename Func> void visitDirtyMeshes(Func&& fn) const
    {
        for (auto it = meshes.begin(); it != meshes.end(); ++it)
        {
            if (!it->isDirty())
            {
                continue;
            }
            fn(MeshEntityHandle{it.handle()}, *it);
        }
    }

    bool isCameraDirty() const;
    void clearDirtyState();

  private:
    SlotMap<MeshEntity> meshes;
    size_t activeMeshCount = 0;

    SlotMap<CameraEntity> cameras;
    CameraEntityHandle activeCamera;
    bool activeCameraChanged = false;
};

} // namespace Engine
