#include "MeshEntity.h"

#include <utility>

namespace Engine
{
MeshEntity::MeshEntity(std::string newName,
                       MeshDesc newMesh,
                       MaterialDesc newMaterial,
                       const Math::Transform& newTransform)
    : name(std::move(newName))
    , mesh(std::move(newMesh))
    , material(std::move(newMaterial))
    , transform(newTransform)
    , dirtyFlags(MeshEntityDirtyFlags::Added |
                 MeshEntityDirtyFlags::MeshDirty |
                 MeshEntityDirtyFlags::MaterialDirty |
                 MeshEntityDirtyFlags::TransformDirty)
{
}

void MeshEntity::setName(std::string newName) { name = std::move(newName); }

void MeshEntity::setMeshDesc(MeshDesc newMesh)
{
    if (mesh == newMesh)
    {
        return;
    }

    mesh = std::move(newMesh);
    dirtyFlags |= MeshEntityDirtyFlags::MeshDirty;
}

void MeshEntity::setMaterialDesc(MaterialDesc newMaterial)
{
    if (material == newMaterial)
    {
        return;
    }

    material = std::move(newMaterial);
    dirtyFlags |= MeshEntityDirtyFlags::MaterialDirty;
}

void MeshEntity::setTransform(const Math::Transform& newTransform)
{
    transform = newTransform;
    dirtyFlags |= MeshEntityDirtyFlags::TransformDirty;
}

void MeshEntity::markRemoved()
{
    dirtyFlags |= MeshEntityDirtyFlags::Removed;
}

bool MeshEntity::isRemoved() const
{
    return hasFlag(dirtyFlags, MeshEntityDirtyFlags::Removed);
}

void MeshEntity::clearDirtyFlags() { dirtyFlags = MeshEntityDirtyFlags::None; }

} // namespace Engine
