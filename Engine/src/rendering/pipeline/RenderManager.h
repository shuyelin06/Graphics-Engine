#pragma once

#include <cstdint>
#include <memory>

#include "math/AABB.h"
#include "math/Matrix4.h"

#include "DrawCall.h"
#include "rendering/core/Material.h"
#include "rendering/core/Mesh.h"
#include "rendering/core/Texture.h"

namespace Engine
{
using namespace Math;

namespace Graphics
{
class VisualSystem;
class RenderManagerImpl;

// Rendering Architecture:
// The render manager supports a variety of render passes.
// Render passes are ran in a pre-determined order.
// To render, a system can add a draw call to a particular render pass.
// Any single draw call is configured as follows:
// - Mesh: Vertex / Index Buffer (ResourceManager)
// - Material: All Shaders + Bindings (MaterialManager)
// - RenderPass: Other configurable pipeline fseatures (alpha blending,
//   rasterization, etc.)
// External systems can also set RenderView settings.

// A RenderView is an entity that the scene can be rendered from.
// Think of it like a "camera". RenderManager provides a few entrypoints for
// systems to provide it views
struct RenderView
{
    Vector3 position;
    float zNear;
    Vector3 direction;
    float zFar;

    Matrix4 mWorldToLocal;
    Matrix4 mLocalToFrustum;
    Vector4 viewport; // x, y, width, height

    std::shared_ptr<RenderTarget> renderTarget = nullptr;
    std::shared_ptr<RenderTarget> depthStencil = nullptr;
};

// A DrawBlock is an abstract spatial entity that contains "renderable" things.
// Draw blocks can be instanced. If a draw block has the same mesh and material,
// but different instance data, then the render manager will automatically batch
// into one draw call.
// We cull and filter passes on draw blocks. Draw blocks then can be used
// to generate draw calls that the pipeline can read.
// Callers into RenderManager interact with it using this strongly-typed external handle to a DrawBlock.
struct DrawBlockHandle
{
    static constexpr uint32_t kInvalid = UINT32_MAX;
    uint32_t id = kInvalid;

    bool isValid() const { return id != kInvalid; }
    bool operator==(const DrawBlockHandle&) const = default;
};

struct DrawBlock
{
    std::shared_ptr<Geometry> mesh = nullptr;
    std::shared_ptr<Material> material = nullptr;

    DrawBlock();

    void initialize(std::shared_ptr<Geometry>& mesh,
                    std::shared_ptr<Material>& material);
};

// TODO:
// - Add batching to draw calls for instancing.
// - Shadows. Skinned Meshes. Normal Meshes
// - RenderManager should own pipeline.
// - Instancing support
class RenderManager
{
  public:
    static std::unique_ptr<RenderManager> create(VisualSystem* engine);
    ~RenderManager();

    DrawBlockHandle addDrawBlock(const DrawBlock& block);
    void updateInstanceData(DrawBlockHandle handle, InstanceData instanceData);
    void removeDrawBlock(DrawBlockHandle handle);

    void prepare();

    void setMainView(const RenderView& view);
    void setShadowViews(const RenderView* viewArr, uint32_t count);

    void perform(DeviceContext* context);

  private:
    RenderManager();
    std::unique_ptr<RenderManagerImpl> mImpl;
};

} // namespace Graphics
} // namespace Engine