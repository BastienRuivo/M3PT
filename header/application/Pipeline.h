#pragma once

#include "Material.h"
#include "application/UserInterface.h"
#include "application/Window.h"
#include "modules/CullingModule.h"
#include "modules/DrawModule.h"
#include "modules/HiZGenerateModule.h"
#include "modules/SkyboxModule.h"
#include "allocation/Registry.h"
#include "rendering/Camera.h"
#include "allocation/BindingManager.h"
#include "rendering/GraphicsImage.h"
#include "rendering/Shaders/ShaderLibrary.h"
#include "rendering/SwapChain.h"
#include <vulkan/vulkan.hpp>

class MeshRegistry;
class MaterialRegistry;

class Pipeline
{
    public:
    Pipeline(const SwapChain& swapChain, vk::CommandPool graphicsCommandPool, vk::Queue graphicsComputeQueue);
    ~Pipeline();

    void PreRender(vk::Extent2D size);
    void Refresh(const CommandBuffer& cmdBuffer, vk::Extent2D size);

    void DoUI(const UserInterface& ui);
    void DoKeyboardInput(const Window& window, float deltaTime);

    void UpdateCameraData(vk::Extent2D size);
    void Execute(const CommandBuffer& cmdBuffer, const SwapChain& swapChain, const UserInterface& ui, uint32_t imageIndex);
    void OnMouseMove(float dx, float dy);

    protected:
    void InitModules(const SwapChain& swapChain, vk::CommandPool pool, vk::Queue queue);

    static void MakeCubeBenchmarkScene(MeshRegistry& meshRegistry, MaterialRegistry& materialRegistry,
        uint32_t instanceCount = 250000,
        uint32_t randomMaterialCount = 100,
        float axisLength = 10.0f,
        float axisThickness = 0.00625f,
        float scatterRadius = 80.0f,
        float scatterScaleFactor = 25.0f);

    // Registers 3 thin, colored box instances of `meshIndex` (one per axis) meeting at `origin`,
    // sharing `baseMaterial` as a template (only BaseColor is overridden per axis).
    static void MakeAxisGizmo(MeshRegistry& meshRegistry, MaterialRegistry& materialRegistry,
        uint32_t meshIndex, const glm::vec3& aabbMin, const glm::vec3& aabbMax,
        MaterialProperties baseMaterial,
        const glm::vec3& origin = glm::vec3(0.0f),
        const glm::vec3& rotation = glm::vec3(0.0f),
        float axisLength = 10.0f,
        float axisThickness = 0.00625f,
        const glm::vec4& xAxisColor = glm::vec4(1.0f, 0.0f, 0.0f, 1.0f),
        const glm::vec4& yAxisColor = glm::vec4(0.0f, 1.0f, 0.0f, 1.0f),
        const glm::vec4& zAxisColor = glm::vec4(0.0f, 0.0f, 1.0f, 1.0f));

    void RefreshDrawModule(MaterialType type, const ShaderLibrary::VertexBinding& vertex, const ShaderLibrary::FragmentBinding& frag) ;
    void InitDrawModules(bool DebugOn);
    void FrameInit(const CommandBuffer& cmdBuffer, vk::Rect2D renderArea) const;

    BindingManager _bindingManager;
    vk::raii::Sampler _samplerLinear;
    vk::raii::Sampler _samplerNearest;
    ShaderLibrary _shaderLibrary;
    std::array<std::unique_ptr<Registry>, 2> _registries;
    enum class RegistryType
    {
        Mesh = 0,
        Material = 1
    };

    // Ressources
    // Pipeline
    GraphicsImage _msaaColorTarget;
    GraphicsImage _msaaDepthTarget;
    BindingManager::BindlessTexture _finalColorTarget;
    BindingManager::BindlessTexture _finalDepthTarget;

    GraphicsBuffer _cameraDataBuffer;
    Camera _camera;

    // Modules
    std::vector<std::unique_ptr<Module>> _modules;

    CullingModule* _cullingModule;
    std::array<DrawModule*, MaterialType::Count> _drawModules;
    SkyboxModule* _skyboxModule;
    HiZGenerateModule* _hizGenerateModule;

    FullscreenDrawDebug _drawTextureDebug;

    // debug
    bool _wireframe = false;

    enum DebugMode
    {
        DB_None,
        DB_VertexNormal,
        DB_Normal,
        DB_Count
    };
    DebugMode _debug = DebugMode::DB_None;
    const char* DebugModeNames[DebugMode::DB_Count] =
    {
        "None",
        "VertexNormal",
        "Normal"
    };

    enum ImageVizualizationMode
    {
        IMV_None,
        IMV_BackBuffer,
        IMV_DepthBuffer,
        IMV_Count
    };
    ImageVizualizationMode _imageVizualizationMode = ImageVizualizationMode::IMV_None;
    const char* ImageVizualizationModeNames[ImageVizualizationMode::IMV_Count] =
    {
        "None",
        "BackBuffer",
        "DepthBuffer"
    };
};
