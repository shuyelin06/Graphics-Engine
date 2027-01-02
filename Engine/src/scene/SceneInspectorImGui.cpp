#include "SceneInspectorImGui.h"

#include <algorithm>
#include <cstdio>
#include <filesystem>
#include <system_error>

#include "core/DataFilePath.h"
#include "rendering/ImGui.h"

namespace Engine
{
namespace
{
constexpr float kPi = 3.14159265358979323846f;
constexpr float kRadToDeg = 180.0f / kPi;
constexpr float kDegToRad = kPi / 180.0f;
} // namespace

SceneInspectorImGui::SceneInspectorImGui(Scene& targetScene)
    : scene(&targetScene)
{
    refreshAssetLists();
    ImGuiHelper::RegisterImGuiCallback("Scene/Scene Inspector",
                                       [this]() { draw(); });
}

void SceneInspectorImGui::refreshAssetLists()
{
    meshAssets.clear();
    textureAssets.clear();

    const std::filesystem::path dataRoot("data");
    std::error_code ec;
    if (!std::filesystem::exists(dataRoot, ec) ||
        !std::filesystem::is_directory(dataRoot, ec))
    {
        return;
    }

    std::filesystem::recursive_directory_iterator it(
        dataRoot,
        std::filesystem::directory_options::skip_permission_denied,
        ec);
    const std::filesystem::recursive_directory_iterator end;

    for (; it != end && !ec; it.increment(ec))
    {
        std::error_code entryEc;
        if (!it->is_regular_file(entryEc))
        {
            continue;
        }

        const std::filesystem::path relPath =
            std::filesystem::relative(it->path(), dataRoot, entryEc);
        if (entryEc)
        {
            continue;
        }

        const std::string normalizedPath = relPath.generic_string();
        const DataFilePath dataFile(normalizedPath);
        switch (dataFile.getExtension())
        {
        case FileExtension::GLTF:
        case FileExtension::GLB:
            meshAssets.push_back(normalizedPath);
            break;
        case FileExtension::PNG:
            textureAssets.push_back(normalizedPath);
            break;
        default:
            break;
        }
    }

    std::sort(meshAssets.begin(), meshAssets.end());
    std::sort(textureAssets.begin(), textureAssets.end());
}

void SceneInspectorImGui::draw()
{
#if defined(IMGUI_ENABLED)
    if (scene == nullptr)
    {
        return;
    }

    validateSelection();

    ImGui::SetWindowSize(ImVec2(680.f, 440.f), ImGuiCond_FirstUseEver);

    if (ImGui::BeginChild("SceneEntitiesPane", ImVec2(230.f, 0.f),
                          ImGuiChildFlags_Borders | ImGuiChildFlags_ResizeX))
    {
        drawEntityList();
    }
    ImGui::EndChild();

    ImGui::SameLine();

    if (ImGui::BeginChild("ScenePropertiesPane", ImVec2(0.f, 0.f),
                          ImGuiChildFlags_Borders))
    {
        switch (selectionType)
        {
        case SelectionType::Mesh:
            drawMeshProperties(selectedMesh);
            break;
        case SelectionType::Camera:
            drawCameraProperties(selectedCamera);
            break;
        case SelectionType::None:
        default:
            ImGui::TextDisabled("Select a mesh or camera to inspect.");
            break;
        }
    }
    ImGui::EndChild();
#endif
}

void SceneInspectorImGui::validateSelection()
{
    if (selectionType == SelectionType::Mesh &&
        !scene->containsMesh(selectedMesh))
    {
        selectionType = SelectionType::None;
        selectedMesh = MeshEntityHandle{};
    }
    else if (selectionType == SelectionType::Camera &&
             !scene->containsCamera(selectedCamera))
    {
        selectionType = SelectionType::None;
        selectedCamera = CameraEntityHandle{};
    }
}

void SceneInspectorImGui::drawEntityList()
{
#if defined(IMGUI_ENABLED)
    if (ImGui::Button("+ Mesh"))
    {
        const std::string name = "Mesh " + std::to_string(nextMeshIndex++);
        selectedMesh =
            scene->createMesh(name, MeshDesc{}, MaterialDesc{}, Math::Transform());
        selectionType = SelectionType::Mesh;
    }

    ImGui::SameLine();

    if (ImGui::Button("+ Camera"))
    {
        const std::string name = "Camera " + std::to_string(nextCameraIndex++);
        Math::CFrame initialCFrame;
        if (const CameraEntity* activeCamera = scene->getActiveCameraEntity())
        {
            initialCFrame = activeCamera->getCFrame();
        }
        selectedCamera = scene->createCamera(name, initialCFrame);
        selectionType = SelectionType::Camera;
    }

    ImGui::Separator();

    char headerBuf[64] = {};
    std::snprintf(headerBuf, sizeof(headerBuf), "Cameras (%zu)###Cameras",
                  scene->getCameraCount());
    if (ImGui::CollapsingHeader(headerBuf, ImGuiTreeNodeFlags_DefaultOpen))
    {
        const CameraEntityHandle activeHandle = scene->getActiveCamera();
        scene->visitCameras([&](CameraEntityHandle handle,
                                const CameraEntity& entity) {
            ImGui::PushID(static_cast<int>(handle.id));
            const bool isSelected = selectionType == SelectionType::Camera &&
                                    selectedCamera == handle;
            const bool isActive = activeHandle == handle;

            const std::string displayName =
                entity.getName().empty() ? "(unnamed)" : entity.getName();
            const std::string label =
                isActive ? "[Active] " + displayName : displayName;

            if (ImGui::Selectable(label.c_str(), isSelected))
            {
                selectionType = SelectionType::Camera;
                selectedCamera = handle;
            }
            ImGui::PopID();
        });
    }

    std::snprintf(headerBuf, sizeof(headerBuf), "Meshes (%zu)###Meshes",
                  scene->getMeshCount());
    if (ImGui::CollapsingHeader(headerBuf, ImGuiTreeNodeFlags_DefaultOpen))
    {
        scene->visitMeshes(
            [&](MeshEntityHandle handle, const MeshEntity& entity) {
                ImGui::PushID(static_cast<int>(handle.id));
                const bool isSelected = selectionType == SelectionType::Mesh &&
                                        selectedMesh == handle;

                const std::string displayName =
                    entity.getName().empty() ? "(unnamed)" : entity.getName();
                if (ImGui::Selectable(displayName.c_str(), isSelected))
                {
                    selectionType = SelectionType::Mesh;
                    selectedMesh = handle;
                }
                ImGui::PopID();
            });
    }
#endif
}

void SceneInspectorImGui::drawMeshProperties(MeshEntityHandle handle)
{
#if defined(IMGUI_ENABLED)
    MeshEntity& entity = scene->getMesh(handle);

    ImGui::PushID("MeshProps");
    ImGui::PushID(static_cast<int>(handle.id));

    ImGui::Text("Mesh #%u", handle.id);
    ImGui::SameLine();
    if (ImGui::Button("Delete"))
    {
        scene->removeMesh(handle);
        selectionType = SelectionType::None;
        selectedMesh = MeshEntityHandle{};
        ImGui::PopID();
        ImGui::PopID();
        return;
    }

    ImGui::Separator();

    char nameBuf[128] = {};
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", entity.getName().c_str());
    if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf)))
    {
        entity.setName(nameBuf);
    }

    ImGui::SeparatorText("Transform");
    Math::Transform transform = entity.getTransform();

    Math::Vector3 position = transform.getPosition();
    if (ImGui::DragFloat3("Position", &position.x, 1.0f))
    {
        transform.setPosition(position);
        entity.setTransform(transform);
    }

    Math::Vector3 scale = transform.getScale();
    if (ImGui::DragFloat3("Scale", &scale.x, 0.5f))
    {
        transform.setScale(scale);
        entity.setTransform(transform);
    }

    ImGui::SeparatorText("Resources");
    std::string selectedPath;
    if (drawAssetCombo("Mesh", entity.getMeshDesc().path, meshAssets,
                       selectedPath))
    {
        entity.setMeshDesc(MeshDesc{selectedPath});
    }

    if (drawAssetCombo("Colormap", entity.getMaterialDesc().colormap,
                       textureAssets, selectedPath))
    {
        entity.setMaterialDesc(MaterialDesc{selectedPath});
    }

    if (ImGui::Button("Refresh Assets"))
    {
        refreshAssetLists();
    }

    if (entity.getMeshDesc().path.empty() ||
        entity.getMaterialDesc().colormap.empty())
    {
        ImGui::TextDisabled(
            "Assign both a mesh and a colormap to render this entity.");
    }

    ImGui::PopID();
    ImGui::PopID();
#endif
}

void SceneInspectorImGui::drawCameraProperties(CameraEntityHandle handle)
{
#if defined(IMGUI_ENABLED)
    CameraEntity& entity = scene->getCamera(handle);
    const bool isActive = scene->getActiveCamera() == handle;

    ImGui::PushID("CameraProps");
    ImGui::PushID(static_cast<int>(handle.id));

    ImGui::Text("Camera #%u", handle.id);
    ImGui::SameLine();
    if (isActive)
    {
        if (ImGui::Button("Clear Active"))
        {
            scene->setActiveCamera(CameraEntityHandle{});
        }
    }
    else
    {
        if (ImGui::Button("Set Active"))
        {
            scene->setActiveCamera(handle);
        }
    }

    ImGui::SameLine();
    if (ImGui::Button("Delete"))
    {
        scene->removeCamera(handle);
        selectionType = SelectionType::None;
        selectedCamera = CameraEntityHandle{};
        ImGui::PopID();
        ImGui::PopID();
        return;
    }

    ImGui::Separator();

    char nameBuf[128] = {};
    std::snprintf(nameBuf, sizeof(nameBuf), "%s", entity.getName().c_str());
    if (ImGui::InputText("Name", nameBuf, sizeof(nameBuf)))
    {
        entity.setName(nameBuf);
    }

    ImGui::SeparatorText("Transform");
    Math::CFrame cframe = entity.getCFrame();
    Math::Vector3 position = cframe.getPosition();
    if (ImGui::DragFloat3("Position", &position.x, 1.0f))
    {
        cframe.setPosition(position);
        entity.setCFrame(cframe);
    }

    ImGui::SeparatorText("Projection");
    float fovDeg = entity.getFov() * kRadToDeg;
    if (ImGui::SliderFloat("FOV (deg)", &fovDeg, 10.0f, 150.0f, "%.1f",
                           ImGuiSliderFlags_AlwaysClamp))
    {
        entity.setFov(fovDeg * kDegToRad);
    }

    float zNear = entity.getZNear();
    float zFar = entity.getZFar();
    const float maxNear = std::max(0.01f, zFar - 0.1f);
    if (ImGui::DragFloat("Near", &zNear, 0.1f, 0.01f, maxNear, "%.2f",
                         ImGuiSliderFlags_AlwaysClamp))
    {
        entity.setZNear(zNear);
    }

    const float minFar = zNear + 0.1f;
    if (ImGui::DragFloat("Far", &zFar, 10.0f, minFar, 100000.0f, "%.1f",
                         ImGuiSliderFlags_AlwaysClamp))
    {
        entity.setZFar(zFar);
    }

    ImGui::PopID();
    ImGui::PopID();
#endif
}

bool SceneInspectorImGui::drawAssetCombo(
    const char* label,
    const std::string& currentValue,
    const std::vector<std::string>& options,
    std::string& outSelected) const
{
#if defined(IMGUI_ENABLED)
    bool changed = false;
    const char* preview =
        currentValue.empty() ? "(none)" : currentValue.c_str();

    if (ImGui::BeginCombo(label, preview))
    {
        const bool noneSelected = currentValue.empty();
        if (ImGui::Selectable("(none)", noneSelected))
        {
            if (!currentValue.empty())
            {
                outSelected.clear();
                changed = true;
            }
        }
        if (noneSelected)
        {
            ImGui::SetItemDefaultFocus();
        }

        for (const std::string& option : options)
        {
            const bool isSelected = currentValue == option;
            if (ImGui::Selectable(option.c_str(), isSelected))
            {
                if (!isSelected)
                {
                    outSelected = option;
                    changed = true;
                }
            }
            if (isSelected)
            {
                ImGui::SetItemDefaultFocus();
            }
        }

        ImGui::EndCombo();
    }

    return changed;
#else
    (void)label;
    (void)currentValue;
    (void)options;
    (void)outSelected;
    return false;
#endif
}

} // namespace Engine
