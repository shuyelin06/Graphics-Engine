#include "Scene.h"

#include <cassert>
#include <utility>

namespace Engine
{
MeshEntityHandle Scene::createMesh(std::string name,
                                   MeshDesc mesh,
                                   MaterialDesc material,
                                   const Math::Transform& transform)
{
    const SlotMapHandle id = meshes.emplace(std::move(name), std::move(mesh),
                                            std::move(material), transform);
    ++activeMeshCount;
    return MeshEntityHandle{id};
}

void Scene::removeMesh(MeshEntityHandle handle)
{
    assert(containsMesh(handle));
    if (!containsMesh(handle))
    {
        return;
    }

    meshes.get(handle.id).markRemoved();
    --activeMeshCount;
}

bool Scene::containsMesh(MeshEntityHandle handle) const
{
    return meshes.contains(handle.id) && !meshes.get(handle.id).isRemoved();
}

MeshEntity& Scene::getMesh(MeshEntityHandle handle)
{
    assert(containsMesh(handle));
    return meshes.get(handle.id);
}

const MeshEntity& Scene::getMesh(MeshEntityHandle handle) const
{
    assert(containsMesh(handle));
    return meshes.get(handle.id);
}

CameraEntityHandle Scene::createCamera(std::string name,
                                       const Math::CFrame& cframe,
                                       float fov,
                                       float zNear,
                                       float zFar)
{
    const SlotMapHandle id =
        cameras.emplace(std::move(name), cframe, fov, zNear, zFar);
    return CameraEntityHandle{id};
}

void Scene::removeCamera(CameraEntityHandle handle)
{
    assert(containsCamera(handle));
    if (!containsCamera(handle))
    {
        return;
    }

    cameras.destroy(handle.id);
    if (activeCamera == handle)
    {
        activeCamera = CameraEntityHandle{};
        activeCameraChanged = true;
    }
}

bool Scene::containsCamera(CameraEntityHandle handle) const
{
    return cameras.contains(handle.id);
}

CameraEntity& Scene::getCamera(CameraEntityHandle handle)
{
    assert(containsCamera(handle));
    return cameras.get(handle.id);
}

const CameraEntity& Scene::getCamera(CameraEntityHandle handle) const
{
    assert(containsCamera(handle));
    return cameras.get(handle.id);
}

void Scene::setActiveCamera(CameraEntityHandle handle)
{
    if (handle.isValid())
    {
        assert(containsCamera(handle));
        if (!containsCamera(handle))
        {
            return;
        }
    }

    if (activeCamera == handle)
    {
        return;
    }

    activeCamera = handle;
    activeCameraChanged = true;
}

CameraEntity* Scene::getActiveCameraEntity()
{
    if (!containsCamera(activeCamera))
    {
        return nullptr;
    }

    return &cameras.get(activeCamera.id);
}

const CameraEntity* Scene::getActiveCameraEntity() const
{
    if (!containsCamera(activeCamera))
    {
        return nullptr;
    }

    return &cameras.get(activeCamera.id);
}

bool Scene::isCameraDirty() const
{
    if (activeCameraChanged)
    {
        return true;
    }

    const CameraEntity* active = getActiveCameraEntity();
    return active != nullptr && active->isDirty();
}

void Scene::clearDirtyState()
{
    activeCameraChanged = false;
    for (auto it = cameras.begin(); it != cameras.end(); ++it)
    {
        it->clearDirtyFlag();
    }

    for (auto it = meshes.begin(); it != meshes.end();)
    {
        if (it->isRemoved())
        {
            it = meshes.erase(it);
        }
        else
        {
            it->clearDirtyFlags();
            ++it;
        }
    }
}

} // namespace Engine
