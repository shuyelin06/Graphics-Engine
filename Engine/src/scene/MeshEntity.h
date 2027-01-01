#pragma once

#include <cstdint>
#include <string>

#include "core/BitFlags.h"
#include "math/Transform.h"

namespace Engine
{
struct MeshEntityHandle
{
    static constexpr uint32_t kInvalid = UINT32_MAX;
    uint32_t id = kInvalid;

    bool isValid() const { return id != kInvalid; }
    bool operator==(const MeshEntityHandle&) const = default;
};

struct MeshDesc
{
    std::string path;

    bool operator==(const MeshDesc&) const = default;
};

struct MaterialDesc
{
    std::string colormap;

    bool operator==(const MaterialDesc&) const = default;
};

enum class MeshEntityDirtyFlags : uint8_t
{
    None = 0,
    Added = 1 << 0,
    Removed = 1 << 1,
    MeshDirty = 1 << 2,
    MaterialDirty = 1 << 3,
    TransformDirty = 1 << 4,
};

class Scene;

class MeshEntity
{
  public:
    MeshEntity() = default;
    MeshEntity(std::string newName,
               MeshDesc newMesh,
               MaterialDesc newMaterial,
               const Math::Transform& newTransform = Math::Transform());
    ~MeshEntity() = default;

    const std::string& getName() const { return name; }
    const MeshDesc& getMeshDesc() const { return mesh; }
    const MaterialDesc& getMaterialDesc() const { return material; }
    const Math::Transform& getTransform() const { return transform; }
    MeshEntityDirtyFlags getDirtyFlags() const { return dirtyFlags; }
    bool isDirty() const { return dirtyFlags != MeshEntityDirtyFlags::None; }

    void setName(std::string newName);
    void setMeshDesc(MeshDesc newMesh);
    void setMaterialDesc(MaterialDesc newMaterial);
    void setTransform(const Math::Transform& newTransform);

  private:
    friend class Scene;

    void markRemoved();
    bool isRemoved() const;
    void clearDirtyFlags();

    std::string name;
    MeshDesc mesh;
    MaterialDesc material;
    Math::Transform transform;
    MeshEntityDirtyFlags dirtyFlags = MeshEntityDirtyFlags::None;
};

} // namespace Engine
