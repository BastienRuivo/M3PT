#include "application/Pipeline.h"
#include "Camera.h"
#include "ShaderBindings.h"
#include "allocation/BindingManager.h"
#include "allocation/RaiiHelper.h"
#include "application/ApplicationInfo.h"
#include "application/UserInterface.h"
#include "application/Window.h"
#include "rendering/CommandBuffer.h"
#include "rendering/ImageHelper.h"
#include "rendering/SwapChain.h"
#include <cstring>
#include <imgui.h>
#include <vulkan/vulkan.hpp>

Pipeline::Pipeline(const SwapChain& swapChain, vk::CommandPool graphicsCommandPool, vk::Queue graphicsComputeQueue)
: _bindingManager(),
    _samplerLinear(RaiiHelper::MakeSampler()),
    _samplerNearest(RaiiHelper::MakeSampler(vk::Filter::eNearest, vk::Filter::eNearest, vk::SamplerMipmapMode::eNearest, false)),
    // Single (Static) image: samples are accumulated across frames, so every frame reads what the previous one wrote.
    // It lives in eGeneral for its whole life: written by compute shaders, read by the blit.
    _accumulationImage(RessourceUsage::Static, graphicsCommandPool, graphicsComputeQueue,
        vk::ImageLayout::eGeneral,
        swapChain.GetExtent().width, swapChain.GetExtent().height,
        vk::ImageUsageFlagBits::eStorage | vk::ImageUsageFlagBits::eSampled
            | vk::ImageUsageFlagBits::eTransferSrc | vk::ImageUsageFlagBits::eTransferDst,
        AccumulationFormat,
        1u),
    _cameraDataBuffer(_bindingManager, BINDING_CAMERA_BUFFER, GraphicsBuffer::STORAGE, RessourceUsage::PerFrame, 1, sizeof(CameraData)),
    _camera(glm::vec3(0.0f, 1.0f, 5.0f), glm::vec3(0.0f, 1.0f, 0.0f), 45.0f, (float)swapChain.GetExtent().width / (float)swapChain.GetExtent().height),
    _drawTextureDebug(_shaderLibrary, _bindingManager)
{
    BindAccumulationImage();
}

Pipeline::~Pipeline()
{

}

void Pipeline::BindAccumulationImage() const
{
    // storage image: no sampler, layout must match the one used at access time
    _bindingManager.RegisterImage(ImageHelper::ImageBinding(_accumulationImage.Internal(), vk::Sampler{}, vk::ImageLayout::eGeneral).Descriptor,
        BINDING_ACCUMULATION_IMAGE, 0);
}

void Pipeline::OnMouseMove(float dx, float dy)
{
    if(dx != 0.0f || dy != 0.0f)
    {
        _camera.Rotate(dx, dy);
        ResetAccumulation();
    }
}

void Pipeline::FrameInit(const CommandBuffer& cmdBuffer, vk::Rect2D renderArea) const
{
    cmdBuffer.BeginMarker("Pipeline Init");
    {
        // Dynamic states required by shader objects (only used by the debug / UI draws for now)
        cmdBuffer.SetPrimitiveTopology(vk::PrimitiveTopology::eTriangleList);
        cmdBuffer.SetPrimitiveRestart(false);
        cmdBuffer.SetRasterizerDiscard(false);
        cmdBuffer.SetDepthClampEnable(false);
        cmdBuffer.SetPolygonMode(vk::PolygonMode::eFill);
        cmdBuffer.SetFrontFace(vk::FrontFace::eCounterClockwise);
        cmdBuffer.SetDepthBiasEnable(false);
        cmdBuffer.SetLineWidth(1.0f);

        cmdBuffer.SetRasterizationSamples(vk::SampleCountFlagBits::e1);
        cmdBuffer.SetSampleMask(vk::SampleCountFlagBits::e1, 0xFFFFFFFF);
        cmdBuffer.SetAlphaToCoverageEnable(false);
        cmdBuffer.SetAlphaToOneEnable(false);

        cmdBuffer.SetViewport(0, 0, renderArea.extent.width, renderArea.extent.height);
        cmdBuffer.SetScissor(renderArea);

        // Global bindless set, bound once for both bind points
        cmdBuffer.BindDescriptorSets(_bindingManager.GlobalLayout(), _bindingManager.GlobalDescriptorSet(), vk::PipelineBindPoint::eCompute, 0);
        cmdBuffer.BindDescriptorSets(_bindingManager.GlobalLayout(), _bindingManager.GlobalDescriptorSet(), vk::PipelineBindPoint::eGraphics, 0);

        GlobalConstants gConstants
        {
            .Cameras = _cameraDataBuffer.GetGPUIndex(),
            .FrameIndex = _frameIndex,
            .AccumulatedCount = _accumulatedCount,
            .ScreenSize = glm::uvec2(renderArea.extent.width, renderArea.extent.height),
            .ScreenPixelSize = glm::vec2(1.0f / renderArea.extent.width, 1.0f / renderArea.extent.height),
        };
        cmdBuffer.PushConstants(_bindingManager.GlobalLayout(), 0, COMMON_INDEXES_OFFSET, &gConstants);
    }
    cmdBuffer.EndMarker();
}

void Pipeline::Execute(const CommandBuffer& cmdBuffer, const SwapChain& swapChain, const UserInterface& ui, uint32_t imageIndex)
{
    vk::Rect2D renderArea = vk::Rect2D{}
        .setOffset({0, 0})
        .setExtent(swapChain.GetExtent());

    const ImageReference& backBuffer = swapChain.Images[imageIndex];
    const ImageReference accumulation = _accumulationImage.Internal();

    // there is no depth / stencil buffer
    vk::RenderingAttachmentInfo noAttachment{};

    cmdBuffer.Begin();
    {
        FrameInit(cmdBuffer, renderArea);

        cmdBuffer.BeginMarker("Path Tracing");
        {
            if(_accumulatedCount == 0)
            {
                // wait for the previous frame blit before overwriting
                ImageHelper::TransitionLayoutCommand(cmdBuffer, accumulation, vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral);
                cmdBuffer.ClearColorImage(accumulation, vk::ImageLayout::eGeneral, _clearColor);
            }

            // TODO: path tracing compute pass
            //  - one invocation per pixel, generate a camera ray (CameraData::InverseViewProjectionMatrix)
            //  - add the sample to imageLoad(accumulation) and imageStore it back
            //  - ++_accumulatedCount
        }
        cmdBuffer.EndMarker();

        cmdBuffer.BeginMarker("Copy To Back Buffer");
        {
            // compute / clear writes -> blit read
            ImageHelper::TransitionLayoutCommand(cmdBuffer, accumulation, vk::ImageLayout::eGeneral, vk::ImageLayout::eGeneral);
            ImageHelper::TransitionLayoutCommand(cmdBuffer, backBuffer, vk::ImageLayout::eUndefined, vk::ImageLayout::eTransferDstOptimal);

            // Blit (not copy): converts RGBA32F to the swapchain format (and encodes sRGB if the swapchain is sRGB)
            cmdBuffer.Blit(accumulation, vk::ImageLayout::eGeneral, backBuffer, vk::ImageLayout::eTransferDstOptimal, vk::Filter::eNearest);

            ImageHelper::TransitionLayoutCommand(cmdBuffer, backBuffer, vk::ImageLayout::eTransferDstOptimal, vk::ImageLayout::eColorAttachmentOptimal);
        }
        cmdBuffer.EndMarker();

        cmdBuffer.BeginMarker("Render UI");
        {
            vk::RenderingAttachmentInfo uiColorAttachment = ImageHelper::AttachmentInfo(backBuffer.View, vk::ImageLayout::eColorAttachmentOptimal, vk::AttachmentLoadOp::eLoad, vk::AttachmentStoreOp::eStore);
            cmdBuffer.BeginRendering(renderArea, {&uiColorAttachment, 1}, noAttachment, noAttachment);
            {
                for(const auto & module : _modules)
                {
                    module->RenderUI(cmdBuffer, _drawTextureDebug, _bindingManager.GlobalLayout());
                }
                ui.Draw(cmdBuffer.GetInternal());
            }
            cmdBuffer.EndRendering();
        }
        cmdBuffer.EndMarker();
        ImageHelper::TransitionLayoutCommand(cmdBuffer, backBuffer, vk::ImageLayout::eColorAttachmentOptimal, vk::ImageLayout::ePresentSrcKHR);
    }
    cmdBuffer.End();

    _frameIndex++;
}

void Pipeline::PreRender(vk::Extent2D size)
{
    UpdateCameraData(size);
}

void Pipeline::Refresh(const CommandBuffer& cmdBuffer, vk::Extent2D newSize)
{
    _camera._aspect = static_cast<float>(newSize.width) / static_cast<float>(newSize.height);

    if(_accumulationImage.Resize(newSize.width, newSize.height))
    {
        ImageHelper::TransitionLayoutCommand(cmdBuffer, _accumulationImage.Internal(), vk::ImageLayout::eUndefined, vk::ImageLayout::eGeneral);
        // the image (and its view) has been recreated, the descriptor must point to the new one
        BindAccumulationImage();
    }
    ResetAccumulation();

    for(auto & module : _modules)
    {
        module->Resize(cmdBuffer, _bindingManager, newSize.width, newSize.height);
    }
}

void Pipeline::DoKeyboardInput(const Window& window, float deltaTime)
{
    float speed = _camera.speed * deltaTime;

    if(window.IsKeyPressed(GLFW_KEY_LEFT_SHIFT)) speed *= 10.0;
    if(window.IsKeyPressed(GLFW_KEY_LEFT_CONTROL)) speed /= 10.0;

    const glm::vec3 previousPosition = _camera.position;

    if(window.IsKeyPressed(GLFW_KEY_W)) _camera.position += speed * _camera.Front();
    if(window.IsKeyPressed(GLFW_KEY_S)) _camera.position -= speed * _camera.Front();
    if(window.IsKeyPressed(GLFW_KEY_A)) _camera.position -= speed * glm::normalize(glm::cross(_camera.Front(), _camera.Up()));
    if(window.IsKeyPressed(GLFW_KEY_D)) _camera.position += speed * glm::normalize(glm::cross(_camera.Front(), _camera.Up()));
    if(window.IsKeyPressed(GLFW_KEY_E)) _camera.position += speed * _camera.Up();
    if(window.IsKeyPressed(GLFW_KEY_Q)) _camera.position -= speed * _camera.Up();

    if(_camera.position != previousPosition)
    {
        ResetAccumulation();
    }
}

void Pipeline::DoUI(const UserInterface& ui)
{
    ImGui::Begin("Parameters");

    ImGui::Text("GPU : %s", ApplicationInfo::GetProperties().deviceName.data());
    ImGui::Text("Hardware ray query : %s", ApplicationInfo::SupportsRayQuery() ? "yes" : "no");
    ImGui::Separator();

    ImGui::Text("Accumulated samples : %u", _accumulatedCount);
    if(ImGui::Button("Reset accumulation"))
    {
        ResetAccumulation();
    }
    if(ImGui::ColorEdit3("Clear color", _clearColor.float32.data()))
    {
        ResetAccumulation();
    }
    ImGui::Separator();

    double currentSize = (double)ApplicationInfo::GetVRAMUsage() / 1048576; //(MB)
    ImGui::Text("Application average %.3f ms/frame (%.1f FPS)", 1000.0f / ImGui::GetIO().Framerate, ImGui::GetIO().Framerate);
    ImGui::Text("VRAM Usage = %.3f MB", currentSize);

    ImGui::End();

    for(auto& module : _modules)
    {
        module->DoUI(ui);
    }
}

void Pipeline::UpdateCameraData(vk::Extent2D extent)
{
    CameraData cameraData =
    {
        .WorldToCameraMatrix = _camera.GetViewMatrix(),
        .ProjectionMatrix = _camera.GetProjectionMatrix()
    };
    // glm::perspective is designed for OpenGL (Y up in clip space), flip it for Vulkan
    cameraData.ProjectionMatrix[1][1] *= -1;

    cameraData.CameraToWorldMatrix = glm::inverse(cameraData.WorldToCameraMatrix);
    cameraData.InverseProjectionMatrix = glm::inverse(cameraData.ProjectionMatrix);
    cameraData.ViewProjectionMatrix = cameraData.ProjectionMatrix * cameraData.WorldToCameraMatrix;
    cameraData.InverseViewProjectionMatrix = glm::inverse(cameraData.ViewProjectionMatrix);

    memcpy(_cameraDataBuffer.GetDataPtr(), &cameraData, sizeof(cameraData));
}
