#pragma once

#include <string>
#include <vector>

#include "scene/Scene.h"

namespace Engine
{
// ImGui inspector and editor window for mutating a Scene via its public API.
class SceneInspectorImGui
{
  public:
    explicit SceneInspectorImGui(Scene& scene);
    ~SceneInspectorImGui() = default;

    void draw();
    void refreshAssetLists();

  private:
    enum class SelectionType
    {
        None,
        Mesh,
        Camera
    };

    void validateSelection();
    void drawEntityList();
    void drawMeshProperties(MeshEntityHandle handle);
    void drawCameraProperties(CameraEntityHandle handle);
    bool drawAssetCombo(const char* label,
                        const std::string& currentValue,
                        const std::vector<std::string>& options,
                        std::string& outSelected) const;

    Scene* scene = nullptr;

    SelectionType selectionType = SelectionType::None;
    MeshEntityHandle selectedMesh;
    CameraEntityHandle selectedCamera;

    std::vector<std::string> meshAssets;
    std::vector<std::string> textureAssets;

    uint32_t nextMeshIndex = 1;
    uint32_t nextCameraIndex = 1;
};

} // namespace Engine
