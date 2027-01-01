#include "RenderManager.h"

#include <algorithm>
#include <assert.h>
#include <vector>

#include "core/PoolAllocator.h"
#include "core/Slotmap.h"
#include "util/Profiling.h"

#include "rendering/core/Frustum.h"

#include "DrawCall.h"
#include "rendering/VisualSystem.h"

namespace Engine
{
namespace Graphics
{
DrawBlock::DrawBlock() = default;

void DrawBlock::initialize(std::shared_ptr<Geometry>& _mesh,
                           std::shared_ptr<Material>& _material)
{
    mesh = _mesh;
    material = _material;
}

struct DrawBlockImpl
{
    std::shared_ptr<Geometry> mesh = nullptr;
    std::shared_ptr<Material> material = nullptr;

    AABB extents{};

    // If nullptr, draws with the identity instance handle (0)
    InstanceData* instanceData = nullptr;

    DrawBlockImpl() = default;
    DrawBlockImpl(const DrawBlock& drawBlock)
        : mesh(drawBlock.mesh)
        , material(drawBlock.material)
    {
    }
};

// Internal hot-path slot index into the ready-only drawBlocks SlotMap.
// Distinct from the external DrawBlockHandle, which indexes handleTable.
using ActiveDrawBlockSlot = SlotMapHandle;

struct HandleEntry
{
    bool isPending = false;
    SlotMapHandle slot = 0;
};

struct PendingDrawBlock
{
    DrawBlockHandle handle;
    DrawBlockImpl block;
};

static bool isDrawBlockReady(const DrawBlockImpl& block)
{
    return block.mesh && block.mesh->ready && block.material &&
           block.material->ready();
}

struct GlobalPixelShaderData
{
    Vector3 viewPosition = Vector3();
    float viewZNear = 0.f;

    Vector3 viewDirection = Vector3(1, 0, 0);
    float viewZFar = 0.f;

    Matrix4 mWorldToScreen = Matrix4::Identity();
    Matrix4 mScreenToWorld = Matrix4::Identity();

    Vector4 resolutionInfo = Vector4();
};

// TODO: Octree + Culling
class RenderManagerImpl
{
  private:
    VisualSystem* visualSystem;

    // External draw block handle -> internal handle to either pending draw block, or active draw block slot
    SlotMap<HandleEntry> handleTable;
    // Draw blocks whose mesh or material is still loading
    SlotMap<PendingDrawBlock> pendingDrawBlocks;
    // Ready-only draw blocks iterated on the hot path (buildVisibleSet)
    SlotMap<DrawBlockImpl> activeDrawBlocks;

    // Instance Data
    PoolAllocator<InstanceData,
                  4096 * 16 / sizeof(InstanceData),
                  PoolAllocatorPolicy::FixedSize>
        instanceDataPool;

    // Constant Buffer Data
    RenderView mainView;

    GlobalPixelShaderData pcb0Data;

  public:
    RenderManagerImpl(VisualSystem* _visualSystem);
    ~RenderManagerImpl();

    // TODO: This should be thread safe.
    DrawBlockHandle addDrawBlock(const DrawBlock& block);
    void updateInstanceData(DrawBlockHandle handle, InstanceData instanceData);
    void removeDrawBlock(DrawBlockHandle handle);

    void prepare();

    void setMainView(const RenderView& view);
    void setShadowViews(const RenderView* viewArr, uint32_t count);

    void perform(DeviceContext* context);

    void doImGui();

  private:
    DrawBlockImpl& getDrawBlock(DrawBlockHandle handle);

    void buildVisibleSet(const RenderView& view,
                         std::vector<ActiveDrawBlockSlot>& visibleBlocks);
    void buildRenderPass(RenderPass pass,
                         const std::vector<ActiveDrawBlockSlot>& visibleBlocks,
                         std::vector<DrawCall>& drawCalls);
    void renderDrawCalls(DeviceContext* context,
                         const std::vector<DrawCall>& drawCalls);
};

RenderManager::RenderManager() = default;
RenderManager::~RenderManager() = default;

DrawBlockHandle RenderManager::addDrawBlock(const DrawBlock& block)
{
    return mImpl->addDrawBlock(block);
}

void RenderManager::updateInstanceData(DrawBlockHandle handle,
                                       InstanceData instanceData)
{
    mImpl->updateInstanceData(handle, instanceData);
}

void RenderManager::removeDrawBlock(DrawBlockHandle handle)
{
    mImpl->removeDrawBlock(handle);
}

void RenderManager::prepare() { mImpl->prepare(); }

void RenderManager::setMainView(const RenderView& view)
{
    mImpl->setMainView(view);
}

void RenderManager::perform(DeviceContext* context) { mImpl->perform(context); }

std::unique_ptr<RenderManager>
RenderManager::create(VisualSystem* visual_system)
{
    std::unique_ptr<RenderManager> ptr =
        std::unique_ptr<RenderManager>(new RenderManager());
    ptr->mImpl = std::make_unique<RenderManagerImpl>(visual_system);
    return ptr;
}

RenderManagerImpl::RenderManagerImpl(VisualSystem* _visualSystem)
    : visualSystem(_visualSystem)
{
    // Allocate index 0 of the InstanceData pool for the identity Instance
    InstanceData* identity = instanceDataPool.allocate();
    assert(instanceDataPool.getIndex(identity) == kIdentityInstanceDataKey);
    *identity = InstanceData();
}
RenderManagerImpl::~RenderManagerImpl() = default;

DrawBlockImpl& RenderManagerImpl::getDrawBlock(DrawBlockHandle handle)
{
    assert(handle.isValid());
    assert(handleTable.contains(handle.id));
    const HandleEntry& entry = handleTable.get(handle.id);
    return entry.isPending ? pendingDrawBlocks.get(entry.slot).block
                           : activeDrawBlocks.get(entry.slot);
}

DrawBlockHandle RenderManagerImpl::addDrawBlock(const DrawBlock& block)
{
    DrawBlockHandle handle;
    handle.id = handleTable.allocate();

    DrawBlockImpl impl(block);
    HandleEntry& entry = handleTable.get(handle.id);

    if (isDrawBlockReady(impl))
    {
        entry.isPending = false;
        entry.slot = activeDrawBlocks.allocate();
        activeDrawBlocks.get(entry.slot) = std::move(impl);
    }
    else
    {
        entry.isPending = true;
        entry.slot = pendingDrawBlocks.allocate();
        PendingDrawBlock& pending = pendingDrawBlocks.get(entry.slot);
        pending.handle = handle;
        pending.block = std::move(impl);
    }

    return handle;
}

void RenderManagerImpl::updateInstanceData(DrawBlockHandle handle,
                                           InstanceData instanceData)
{
    DrawBlockImpl& drawBlock = getDrawBlock(handle);

    if (drawBlock.instanceData)
    {
        instanceDataPool.free(drawBlock.instanceData);
        drawBlock.instanceData = nullptr;
    }

    static const InstanceData kIdentityInstanceData = InstanceData();
    const bool isIdentityInstance =
        memcmp(&instanceData, &kIdentityInstanceData, sizeof(InstanceData)) ==
        0;
    if (!isIdentityInstance)
    {
        drawBlock.instanceData = instanceDataPool.allocate();
        *drawBlock.instanceData = instanceData;
    }
}

void RenderManagerImpl::removeDrawBlock(DrawBlockHandle handle)
{
    assert(handle.isValid());
    assert(handleTable.contains(handle.id));

    const HandleEntry entry = handleTable.get(handle.id);
    if (entry.isPending)
    {
        PendingDrawBlock& pending = pendingDrawBlocks.get(entry.slot);
        if (pending.block.instanceData)
        {
            instanceDataPool.free(pending.block.instanceData);
        }
        pendingDrawBlocks.destroy(entry.slot);
    }
    else
    {
        DrawBlockImpl& drawBlock = activeDrawBlocks.get(entry.slot);
        if (drawBlock.instanceData)
        {
            instanceDataPool.free(drawBlock.instanceData);
        }
        activeDrawBlocks.destroy(entry.slot);
    }

    handleTable.destroy(handle.id);
}

// Promotes any pending draw blocks whose resources are now ready into the
// active ready-only set.
void RenderManagerImpl::prepare()
{
    if (pendingDrawBlocks.empty())
        return;

    PROFILE_SCOPE("RenderManager::prepare");

    for (auto iter = pendingDrawBlocks.begin();
         iter != pendingDrawBlocks.end();)
    {
        PendingDrawBlock& pending = *iter;
        if (isDrawBlockReady(pending.block))
        {
            const ActiveDrawBlockSlot activeSlot = activeDrawBlocks.allocate();
            activeDrawBlocks.get(activeSlot) = std::move(pending.block);

            HandleEntry& entry = handleTable.get(pending.handle.id);
            entry.isPending = false;
            entry.slot = activeSlot;

            iter = pendingDrawBlocks.erase(iter);
        }
        else
        {
            ++iter;
        }
    }
}

void RenderManagerImpl::setMainView(const RenderView& view) { mainView = view; }

// Executes the Render Pipeline. Critical Path.
// A couple of assumptions are made here:
// --- CBUFFER LAYOUT ---
// CB0 is the global buffer. It is set once per frame.
// CB1 is the render pass buffer. It is set once per render pass.
// CB2 is the draw call buffer. It is set once per draw call.
// CB3 is the instance buffer. It stores instance data.
// Other constant buffers are unallocated and can be used for whatever.
void RenderManagerImpl::perform(DeviceContext* context)
{
    ResourceManager* resourceManager = visualSystem->getResourceManager();

    // Bind my atlases
    const std::shared_ptr<Texture>& colormap =
        resourceManager->getFallbackColormap();
    const std::shared_ptr<Texture>& shadowAtlas =
        visualSystem->getLightManager()->getAtlasTexture();
    context->bindPixelTexture(0, colormap, SamplerSettings::Point);
    context->bindPixelTexture(1, shadowAtlas, SamplerSettings::Shadow);
    context->clearDepthStencil(mainView.depthStencil);

    // Bind my global constant buffers (CB0)
    // Vertex Constant Buffer 0:
    // Stores the camera view and projection matrices
    {
        Matrix4 screenFromWorld =
            mainView.mLocalToFrustum * mainView.mWorldToLocal;
        context->loadVertexCB(0, &screenFromWorld, sizeof(screenFromWorld));
    }

    {
        pcb0Data.viewPosition = mainView.position;
        pcb0Data.viewZNear = mainView.zNear;
        pcb0Data.viewDirection = mainView.direction;
        pcb0Data.viewZFar = mainView.zFar;
        pcb0Data.mWorldToScreen =
            mainView.mLocalToFrustum * mainView.mWorldToLocal;
        pcb0Data.mScreenToWorld = pcb0Data.mWorldToScreen.inverse();
        pcb0Data.resolutionInfo = mainView.viewport;
        context->loadPixelCB(0, &pcb0Data, sizeof(pcb0Data));
    }

    // Vertex Constant Buffer 1:
    // Stores the camera view and projection matrices
    {
        struct VCB1
        {
            Matrix4 viewMatrix;
            Matrix4 projectionMatrix;
        };
        VCB1 vcb1Data;
        vcb1Data.viewMatrix = mainView.mWorldToLocal;
        vcb1Data.projectionMatrix = mainView.mLocalToFrustum;
        context->loadVertexCB(1, &vcb1Data, sizeof(vcb1Data));
    }

    // Pixel Constant Buffer 1: Light Data
    // Stores data that is needed for lighting / shadowing.
    {
        visualSystem->getLightManager()->bindLightData(context);
    }

    // Vertex Constant Buffer 3: Instance Data
    {
        // TODO We only need to reupload if instance data was uploaded this
        // frame. But that can only be done once we are completely migrated to
        // RenderManager.

        // if (instanceDataDirty)
        {
            context->loadVertexCB(3, instanceDataPool.getData(),
                                  instanceDataPool.getSize() *
                                      sizeof(InstanceData));
        }
    }

    {
        LightManager* lightManager = visualSystem->getLightManager();
        /*
        pipeline->bindRenderTarget(Target_UseExisting, Depth_TestAndWrite,
                                   Blend_Default);
        executeRenderPass(RenderPass::kOpaque, "Opaque");
        */
    }

    // Render!
    // Rendering is done in a few stages. These can be moved to async jobs later per view.
    // 1) Visible Set Building: Iterate draw block set and cull those that are not visible.
    // 2) Render Pass Building: Generate draw calls from visible blocks according to the render pass needed
    // 3) Render: Execute draw calls, batching where possible
    std::vector<ActiveDrawBlockSlot> visibleBlocksMain;
    buildVisibleSet(mainView, visibleBlocksMain);

    {
        PROFILE_SCOPE("Opaque Pass");
        context->bindRenderTargets(mainView.renderTarget, mainView.depthStencil,
                                   DepthSettings::Depth_TestAndWrite,
                                   BlendSettings::Blend_Default);
        std::vector<DrawCall> drawCalls;
        buildRenderPass(RenderPass::kOpaque, visibleBlocksMain, drawCalls);
        renderDrawCalls(context, drawCalls);
    }

    {
        PROFILE_SCOPE("Debug Pass")
        context->bindRenderTargets(mainView.renderTarget, mainView.depthStencil,
                                   DepthSettings::Depth_TestAndWrite,
                                   BlendSettings::Blend_Default);
        std::vector<DrawCall> drawCalls;
        buildRenderPass(RenderPass::kDebug, visibleBlocksMain, drawCalls);
        renderDrawCalls(context, drawCalls);
    }
}

void RenderManagerImpl::buildVisibleSet(
    const RenderView& view, std::vector<ActiveDrawBlockSlot>& visibleBlocks)
{
    PROFILE_SCOPE("RenderManager::buildVisibleSet");

    visibleBlocks.clear();

    const Frustum viewFrustum =
        Frustum(view.mLocalToFrustum * view.mWorldToLocal);

    auto iter = activeDrawBlocks.begin();
    while (iter != activeDrawBlocks.end())
    {
        const ActiveDrawBlockSlot slot = iter.handle();
        const DrawBlockImpl& drawBlock = *iter;

        bool isVisible = true;
        // Frustum Culling Check
        if (drawBlock.extents != AABB() && drawBlock.instanceData)
        {
            const Matrix4 localToWorld = drawBlock.instanceData->mLocalToWorld;
            const OBB obb = OBB(drawBlock.extents, localToWorld);
            isVisible = viewFrustum.intersectsOBB(obb);
        }

        if (isVisible)
        {
            visibleBlocks.push_back(slot);
        }

        ++iter;
    }
}

void RenderManagerImpl::buildRenderPass(
    RenderPass pass,
    const std::vector<ActiveDrawBlockSlot>& visibleBlocks,
    std::vector<DrawCall>& drawCalls)
{
    PROFILE_SCOPE("RenderManager::buildRenderPass");

    drawCalls.clear();

    for (const ActiveDrawBlockSlot visibleSlot : visibleBlocks)
    {
        const DrawBlockImpl& drawBlock = activeDrawBlocks.get(visibleSlot);
        const Technique* technique = drawBlock.material->getTechnique(pass);

        if (technique != nullptr)
        {
            DrawCall call;
            call.mesh = drawBlock.mesh.get();
            call.technique = technique;
            if (drawBlock.instanceData)
            {
                call.instanceDataIndex =
                    instanceDataPool.getIndex(drawBlock.instanceData);
            }
            drawCalls.push_back(call);
        }
    }

    std::sort(drawCalls.begin(), drawCalls.end(),
              [](const DrawCall& a, const DrawCall& b) { return a < b; });
}

void RenderManagerImpl::renderDrawCalls(DeviceContext* context,
                                        const std::vector<DrawCall>& drawCalls)
{
    PROFILE_SCOPE("RenderManager::renderDrawCalls");

    DrawCall drawCallBatch{};
    std::vector<InstanceDataKey> instanceDataIndices;

    auto batchDrawCall = [&drawCallBatch,
                          &instanceDataIndices](const DrawCall& draw) {
        if (drawCallBatch == draw)
        {
            instanceDataIndices.push_back(draw.instanceDataIndex);
            return true;
        }
        else
        {
            return false;
        }
    };

    size_t tail = 0;

    bool stop = false;
    while (tail < drawCalls.size())
    {
        instanceDataIndices.clear();

        // Begin draw call batch. Take the first draw call in my list
        drawCallBatch = drawCalls[tail];
        batchDrawCall(drawCallBatch);
        ++tail;

        // Attempt to batch subsequent draw calls with this one
        // While batchDrawCall returns true, we are batching.
        while (tail < drawCalls.size() && batchDrawCall(drawCalls[tail]))
        {
            ++tail;
        }

        // Execute draw call batch
        const Geometry* mesh = drawCallBatch.mesh;
        const Technique* technique = drawCallBatch.technique;

        context->bindShaderProgram(technique->vertexShader.c_str(),
                                   technique->pixelShader.c_str());
        for (int slot = 0; slot < kVertexConstantBufferMax; slot++)
        {
            const auto& buffer = technique->vertexCBuffers[slot];
            context->loadVertexCB(slot, buffer.data(), buffer.size());
        }

        for (int slot = 0; slot < kVertexResourceMax; slot++)
        {
            const auto& vertexResource = technique->getVertexResource(slot);
            if (vertexResource.bound)
            {
                context->bindVertexTexture(
                    slot, vertexResource.textureData.texture,
                    vertexResource.textureData.sampleState);
            }
        }

        for (int slot = 0; slot < kVertexConstantBufferMax; slot++)
        {
            const auto& buffer = technique->pixelCbuffers[slot];
            context->loadPixelCB(slot, buffer.data(), buffer.size());
        }

        for (int slot = 0; slot < kPixelResourceMax; slot++)
        {
            const auto& pixelResource = technique->getPixelResource(slot);
            if (pixelResource.bound)
            {
                context->bindPixelTexture(
                    slot, pixelResource.textureData.texture,
                    pixelResource.textureData.sampleState);
            }
        }

        context->loadVertexCB(4, instanceDataIndices.data(),
                              sizeof(InstanceDataKey) *
                                  instanceDataIndices.size());
        context->draw(mesh, instanceDataIndices.size());
    }
}

void RenderManagerImpl::doImGui()
{
#if defined(IMGUI_ENABLED)

#endif
}

/*
    // Old skinning code that needs to be ported...
    for (const AssetComponent* comp : asset_components) {
        const Asset* asset = comp->getAsset();

        if (asset->isSkinned()) {
            pipeline->bindVertexShader("SkinnedMesh");
        } else
            pipeline->bindVertexShader("TexturedMesh");

        for (const auto& mesh : asset->getMeshes()) {

            const Material mat = mesh->material;

            // Pixel CB2: Mesh Material Data
            {
                IConstantBuffer pCB2 = pipeline->loadPixelCB(CB2);

                const TextureRegion& region = mat.tex_region;
                pCB2.loadData(&region.x, FLOAT);
                pCB2.loadData(&region.y, FLOAT);
                pCB2.loadData(&region.width, FLOAT);
                pCB2.loadData(&region.height, FLOAT);
            }

            // Vertex CB2: Transform matrices
            const Matrix4& mLocalToWorld = comp->getLocalToWorldMatrix();
            {
                IConstantBuffer vCB2 = pipeline->loadVertexCB(CB2);

                // Load mesh vertex transformation matrix
                vCB2.loadData(&mLocalToWorld, FLOAT4X4);
                // Load mesh normal transformation matrix
                Matrix4 normalTransform =
   mLocalToWorld.inverse().transpose(); vCB2.loadData(&(normalTransform),
   FLOAT4X4);
            }

            // Skinning
            if (asset->isSkinned()) {
                // Vertex CB3: Joint Matrices
                {
                    IConstantBuffer vCB3 = pipeline->loadVertexCB(CB3);

                    const std::vector<SkinJoint>& skin =
   asset->getSkinJoints(); for (int i = 0; i < skin.size(); i++) {
                        // SUPER INEFFICIENT RN
                        // TODO: THIS IS BOTTLE NECKING MY CODE
                        const Matrix4 skin_matrix =
                            skin[i].getTransform(skin[i].node) *
                            skin[i].m_inverse_bind;
                        const Matrix4 skin_normal_matrix =
                            skin_matrix.inverse().transpose();

                        vCB3.loadData(&skin_matrix, FLOAT4X4);
                        vCB3.loadData(&skin_normal_matrix, FLOAT4X4);
                    }
                }
            }

            // Draw each mesh
            pipeline->drawMesh(mesh.get(), INDEX_LIST_START, INDEX_LIST_END,
   1);
        }
    }
*/

} // namespace Graphics
} // namespace Engine