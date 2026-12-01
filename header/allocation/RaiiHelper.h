#pragma once

#include "GLFW/glfw3.h"
#include "rendering/QueueFamilyIds.h"
#include "vulkan/vulkan.hpp"
#include <cstdint>
#include <array>
#include <span>
#include <vector>
#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>

namespace RaiiHelper
{
    std::vector<const char*> GetRequiredExtensions();

        int ScorePhysicalDeviceSuitability(vk::PhysicalDevice device, vk::SurfaceKHR windowSurface,
            const std::vector<const char *>& deviceExtensions,
            vk::PhysicalDeviceProperties& deviceProperties,
            QueueFamilyIds& familyIds);

    bool CheckPhysicalDeviceExtensionSupport(vk::PhysicalDevice physicalDevice,
        std::span<const char* const> deviceExtensions, bool logMissing = true);

    // Vulkan 1.3 + bindless + buffer device address... (see RaiiHelper.cpp)
    bool SupportsRequiredFeatures(vk::PhysicalDevice physicalDevice);

    // Optional hardware ray tracing, enabled on the device when supported
    inline const std::array<const char*, 3> RayTracingExtensions =
    {
        VK_KHR_ACCELERATION_STRUCTURE_EXTENSION_NAME,
        VK_KHR_DEFERRED_HOST_OPERATIONS_EXTENSION_NAME, // required by acceleration structure
        VK_KHR_RAY_QUERY_EXTENSION_NAME
    };
    bool SupportsRayQuery(vk::PhysicalDevice physicalDevice);

        uint32_t FindMemoryType(vk::PhysicalDevice device, uint32_t typeFilter,
            vk::MemoryPropertyFlags properties);

    vk::raii::Instance MakeInstance(const vk::raii::Context& context,
        const std::string_view name,
        const uint32_t appVersion,
        const uint32_t engineVersion,
        const uint32_t apiVersion);

    vk::raii::SurfaceKHR MakeSurface(const vk::raii::Instance& instance, GLFWwindow* pWindow);
    vk::raii::PhysicalDevice MakePhysicalDevice(const vk::raii::Instance& instance, vk::SurfaceKHR windowSurface, const std::vector<const char *>& deviceExtensions);
    vk::raii::Device MakeDevice(const vk::raii::PhysicalDevice& physicalDevice, vk::SurfaceKHR windowSurface, const std::vector<const char*>& deviceExtensions);
    vk::raii::Sampler MakeSampler(vk::Filter oversampling = vk::Filter::eLinear, vk::Filter undersampling = vk::Filter::eLinear,
        vk::SamplerMipmapMode mipmapMode = vk::SamplerMipmapMode::eLinear,
        bool hasAniso = true);

    vk::raii::ImageView MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount);
    vk::raii::ImageView MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount, vk::ImageAspectFlags aspectMask);
    vk::raii::ImageView MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount, vk::ImageAspectFlags aspectMask, vk::ImageViewType type);
};
