#pragma once

#include "application/UserInterface.h"
#include "application/Window.h"
#include "allocation/BindingManager.h"
#include "modules/FullscreenDrawDebug.h"
#include "modules/Module.h"
#include "rendering/Camera.h"
#include "rendering/GraphicsBuffer.h"
#include "rendering/GraphicsImage.h"
#include "rendering/Shaders/ShaderLibrary.h"
#include "rendering/SwapChain.h"
#include <memory>
#include <vector>
#include <vulkan/vulkan.hpp>

// Empty path tracing frame:
//   1. clear the accumulation image (RGBA32F storage image, stays in VK_IMAGE_LAYOUT_GENERAL)
//   2. <- the path tracing compute pass will go here
//   3. blit the accumulation image to the swapchain image
//   4. ImGui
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

    // Restart progressive accumulation (camera moved, resize, scene changed...)
    inline void ResetAccumulation() { _accumulatedCount = 0; }

    protected:
    void FrameInit(const CommandBuffer& cmdBuffer, vk::Rect2D renderArea) const;
    void BindAccumulationImage() const;

    BindingManager _bindingManager;
    vk::raii::Sampler _samplerLinear;
    vk::raii::Sampler _samplerNearest;
    ShaderLibrary _shaderLibrary;

    // Ressources
    static constexpr vk::Format AccumulationFormat = vk::Format::eR32G32B32A32Sfloat;
    GraphicsImage _accumulationImage;

    GraphicsBuffer _cameraDataBuffer;
    Camera _camera;

    // Modules (path tracing passes will be added here)
    std::vector<std::unique_ptr<Module>> _modules;
    FullscreenDrawDebug _drawTextureDebug;

    // Accumulation state
    uint32_t _frameIndex = 0;
    uint32_t _accumulatedCount = 0;
    vk::ClearColorValue _clearColor = vk::ClearColorValue(0.0f, 0.0f, 0.0f, 1.0f);
};
