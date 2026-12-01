#include "allocation/RaiiHelper.h"
#include "application/ApplicationHelper.h"
#include "application/VkExtManager.h"
#include "application/ApplicationInfo.h"
#include <cstdint>
#include <cstring>
#include <set>
#include <stdexcept>
#include <vector>
#include <vulkan/vulkan.hpp>
#include <vulkan/vulkan_raii.hpp>
#include "application/DebugLayer.h"

vk::raii::Instance RaiiHelper::MakeInstance(const vk::raii::Context& context,
        const std::string_view name,
        const uint32_t appVersion,
        const uint32_t engineVersion,
        const uint32_t apiVersion)
{
    VkExtManager::InitLoader();

    vk::ApplicationInfo appInfo = vk::ApplicationInfo{}
        .setPApplicationName(name.data())
        .setApplicationVersion(appVersion)
        .setEngineVersion(engineVersion)
        .setApiVersion(apiVersion);

    std::vector<vk::ExtensionProperties> supportedExtensions = vk::enumerateInstanceExtensionProperties();

    if(DebugLayer::Enabled)
    {
        DebugLayer::Log(DebugLayer::LogType::VERBOSE, "List of actives VK Extensions");
        for(const vk::ExtensionProperties& extension : supportedExtensions)
        {
            DebugLayer::Log(DebugLayer::LogType::VERBOSE, std::string("\t - ") + extension.extensionName.data());
        }
    }

    std::vector<const char *> requiredExtensions = RaiiHelper::GetRequiredExtensions();
    std::vector<const char *> missingExtensions;
    for(int i = 0; i < requiredExtensions.size(); ++i)
    {
        bool isPresent = false;
        for(const vk::ExtensionProperties& extension : supportedExtensions)
        {
            if(strcmp(requiredExtensions[i], extension.extensionName.data()) == 0)
            {
                isPresent = true;
                break;
            }
        }

        if(!isPresent)
        {
            missingExtensions.push_back(requiredExtensions[i]);
        }
    }

    if(missingExtensions.size() > 0)
    {
        for(const char* missingExtension : missingExtensions)
        {
            DebugLayer::Log(DebugLayer::LogType::ERROR, "Missing VK Extension : " + std::string(missingExtension));
        }
        throw std::runtime_error("Missing required VK Extensions");
    }

    if(!DebugLayer::CheckValidationLayerSupport())
    {
        throw std::runtime_error("Validation layer requested but not available !");
    }

    vk::InstanceCreateInfo createInfo = vk::InstanceCreateInfo{}
        .setPApplicationInfo(&appInfo)
        .setEnabledExtensionCount(static_cast<uint32_t>(requiredExtensions.size()))
        .setPpEnabledExtensionNames(requiredExtensions.data());

    // ensure it is not destroyed before vkCreateInstance
    vk::DebugUtilsMessengerCreateInfoEXT debugInfoCreate;
    DebugLayer::SetupCreateInfo(createInfo, debugInfoCreate);

    vk::raii::Instance instance(context, createInfo);

    VkExtManager::InitInstance(instance);
    // Note: ApplicationInfo::Instance() isn't bound here - `instance` is a local about to be moved
    // into Application::_instance, so its address isn't stable yet. DebugLayer, the next thing built
    // from it, does the actual binding once it receives the real, permanently-addressed object.

    return instance;
}

std::vector<const char *> RaiiHelper::GetRequiredExtensions()
{
    uint32_t glfwExtensionCount = 0;
    const char** glfwExtensions = glfwGetRequiredInstanceExtensions(&glfwExtensionCount);

    std::vector<const char*> extensions(glfwExtensions, glfwExtensions + glfwExtensionCount);

    if(DebugLayer::Enabled)
    {
        extensions.push_back(VK_EXT_DEBUG_UTILS_EXTENSION_NAME);
    }

    return extensions;
}

vk::raii::SurfaceKHR RaiiHelper::MakeSurface(const vk::raii::Instance& instance, GLFWwindow *pWindow)
{
    VkSurfaceKHR rawSurface;
    if(glfwCreateWindowSurface(*instance, pWindow, nullptr, &rawSurface) != VK_SUCCESS)
    {
        throw std::runtime_error("Failed to create windows surface !");
    }

    return vk::raii::SurfaceKHR(instance, rawSurface);
}

bool RaiiHelper::CheckPhysicalDeviceExtensionSupport(vk::PhysicalDevice device, std::span<const char* const> deviceExtensions, bool logMissing)
{
    uint32_t extensionCount = 0;
    vk::Result result = device.enumerateDeviceExtensionProperties(nullptr, &extensionCount, nullptr);

    if(result != vk::Result::eSuccess)
    {
        DebugLayer::Log(DebugLayer::ERROR, "Fail to query device extension properties size");
    }

    std::vector<vk::ExtensionProperties> properties(extensionCount);
    result = device.enumerateDeviceExtensionProperties(nullptr, &extensionCount, properties.data());

    if(result != vk::Result::eSuccess)
    {
        DebugLayer::Log(DebugLayer::ERROR, "Fail to enumerate device extension properties");
    }

    for(const auto& extension : deviceExtensions)
    {
        bool foundExtension = false;
        for(const vk::ExtensionProperties& property : properties)
        {
            if(strcmp(extension, property.extensionName.data()) == 0)
            {
                foundExtension = true;
                break;
            }
        }
        if(!foundExtension)
        {
            if(DebugLayer::Enabled && logMissing)
            {
                DebugLayer::Log(DebugLayer::LogType::ERROR, (std::string("Extension not supported : ") + std::string(extension)).c_str());
            }
            return false;
        }
    }

    return true;
}

uint32_t RaiiHelper::FindMemoryType(vk::PhysicalDevice device, uint32_t typeFilter, vk::MemoryPropertyFlags properties)
{
    vk::PhysicalDeviceMemoryProperties memoryProperties;
    device.getMemoryProperties(&memoryProperties);

    for (uint32_t memoryType = 0; memoryType < memoryProperties.memoryTypeCount; ++memoryType)
    {
        // is suitable for buffer & writable by CPU
        if((typeFilter & (1 << memoryType)) && ((memoryProperties.memoryTypes[memoryType].propertyFlags & properties) == properties))
        {
            return memoryType;
        }
    }

    throw std::runtime_error("Can't find suitable memory type for buffer");
}

int RaiiHelper::ScorePhysicalDeviceSuitability(vk::PhysicalDevice device, vk::SurfaceKHR windowSurface, const std::vector<const char *>& deviceExtensions, vk::PhysicalDeviceProperties& deviceProperties, QueueFamilyIds& familyIds)
{
    device.getProperties(&deviceProperties);

    // support of addtionnal feature (texture compression, 64bit double, multi viewport rendering)
    vk::PhysicalDeviceFeatures deviceFeatures = device.getFeatures();

    int score = 0;


    familyIds = QueueFamilyIds::QueryQueueFamilies(device, windowSurface);

    bool areAllRequiredExtensionsSupported = RaiiHelper::CheckPhysicalDeviceExtensionSupport(device, deviceExtensions);

    ApplicationHelper::SwapChainSupportDetails swapChainDetails = ApplicationHelper::QuerySwapChainSupportDetail(device, windowSurface);

    // Mandatory feature, if any return 0 and this will be the only way to have 0 score meaning there's no suitable GPU
    if(!QueueFamilyIds::AreAllQueueAvailable(familyIds)
        || !areAllRequiredExtensionsSupported
        || !swapChainDetails.CheckSwapChainSupportAdequate()
        || !deviceFeatures.samplerAnisotropy
        || !RaiiHelper::SupportsRequiredFeatures(device))
    {
        return 0;
    }

    // Hardware ray tracing is optional but nice to have
    if(RaiiHelper::SupportsRayQuery(device))
    {
        score += 100;
    }

    // Else we try to find the best available GPU for our criteria
    switch (deviceProperties.deviceType)
    {
        case vk::PhysicalDeviceType::eVirtualGpu: score += 600; break;
        case vk::PhysicalDeviceType::eIntegratedGpu: score += 800; break;
        case vk::PhysicalDeviceType::eDiscreteGpu: score += 1000; break;
        default: break;
    }

    return score;
}

vk::raii::PhysicalDevice RaiiHelper::MakePhysicalDevice(const vk::raii::Instance& instance, vk::SurfaceKHR windowSurface, const std::vector<const char *>& deviceExtensions)
{
    std::vector<vk::raii::PhysicalDevice> physicalDevices = instance.enumeratePhysicalDevices();

    if(physicalDevices.empty())
    {
        throw std::runtime_error("Failed to find a Vulkan compatible GPU on this device");
    }

    QueueFamilyIds queueFamilyIds;
    vk::PhysicalDeviceProperties properties;

    vk::PhysicalDevice selected = nullptr;

    int bestScore = 0;
    for(const vk::raii::PhysicalDevice& physicalDevice : physicalDevices)
    {
        QueueFamilyIds localQueueIds;
        vk::PhysicalDeviceProperties localProperties;
        int score = RaiiHelper::ScorePhysicalDeviceSuitability(*physicalDevice, windowSurface, deviceExtensions, localProperties, localQueueIds);
        if(score > bestScore)
        {
            bestScore = score;
            selected = *physicalDevice;
            queueFamilyIds = localQueueIds;
            properties = localProperties;
        }
    }

    if(!selected)
    {
        throw std::runtime_error("Failed to find a suitable GPU on this device");
    }

    return vk::raii::PhysicalDevice(instance, selected);
}

// Everything the renderer relies on. Checked on the physical device before selecting it.
bool RaiiHelper::SupportsRequiredFeatures(vk::PhysicalDevice device)
{
    if(device.getProperties().apiVersion < vk::ApiVersion13)
    {
        return false;
    }

    auto chain = device.getFeatures2<vk::PhysicalDeviceFeatures2,
        vk::PhysicalDeviceVulkan11Features,
        vk::PhysicalDeviceVulkan12Features,
        vk::PhysicalDeviceVulkan13Features>();

    const auto& f10 = chain.get<vk::PhysicalDeviceFeatures2>().features;
    const auto& f11 = chain.get<vk::PhysicalDeviceVulkan11Features>();
    const auto& f12 = chain.get<vk::PhysicalDeviceVulkan12Features>();
    const auto& f13 = chain.get<vk::PhysicalDeviceVulkan13Features>();

    return f10.shaderInt64 && f10.samplerAnisotropy
        && f11.shaderDrawParameters
        && f12.bufferDeviceAddress && f12.scalarBlockLayout && f12.timelineSemaphore
        && f12.descriptorIndexing && f12.runtimeDescriptorArray && f12.descriptorBindingPartiallyBound
        && f12.descriptorBindingVariableDescriptorCount
        && f12.shaderSampledImageArrayNonUniformIndexing && f12.shaderStorageImageArrayNonUniformIndexing
        && f12.descriptorBindingSampledImageUpdateAfterBind && f12.descriptorBindingStorageImageUpdateAfterBind
        && f12.descriptorBindingStorageBufferUpdateAfterBind
        && f13.dynamicRendering && f13.synchronization2 && f13.maintenance4;
}

bool RaiiHelper::SupportsRayQuery(vk::PhysicalDevice device)
{
    return CheckPhysicalDeviceExtensionSupport(device, RayTracingExtensions, false);
}

vk::raii::Device RaiiHelper::MakeDevice(const vk::raii::PhysicalDevice& physicalDevice, vk::SurfaceKHR windowSurface, const std::vector<const char*>& requiredExtensions)
{
    // Computed locally rather than read from ApplicationInfo: at this point in construction nothing
    // has populated ApplicationInfo's queue family ids yet, so Surface is taken as a parameter instead.
    QueueFamilyIds queueFamilyIds = QueueFamilyIds::QueryQueueFamilies(physicalDevice, windowSurface);

    std::vector<vk::DeviceQueueCreateInfo> queueCreateInfos;
    std::set<uint32_t> uniqueQueueIds =
    {
        queueFamilyIds.GraphicsCompute.value(),
        queueFamilyIds.Present.value(),
        queueFamilyIds.Transfer.value()
    };

    float queuePriority = 1.0f;
    for(uint32_t queueId : uniqueQueueIds)
    {
        queueCreateInfos.push_back(vk::DeviceQueueCreateInfo{}
            .setQueueFamilyIndex(queueId)
            .setQueueCount(1)
            .setPQueuePriorities(&queuePriority));
    }

    // One struct per core version instead of one per promoted extension: VulkanXXFeatures can't be
    // chained together with the individual structs they absorb (e.g. DescriptorIndexingFeatures).
    vk::StructureChain<
        vk::DeviceCreateInfo,
        vk::PhysicalDeviceFeatures2,
        vk::PhysicalDeviceVulkan11Features,
        vk::PhysicalDeviceVulkan12Features,
        vk::PhysicalDeviceVulkan13Features,
        vk::PhysicalDeviceShaderObjectFeaturesEXT,
        vk::PhysicalDeviceExtendedDynamicState3FeaturesEXT,
        vk::PhysicalDeviceAccelerationStructureFeaturesKHR,
        vk::PhysicalDeviceRayQueryFeaturesKHR> chain;

    chain.get<vk::PhysicalDeviceFeatures2>().features = vk::PhysicalDeviceFeatures{}
        .setSampleRateShading(vk::True)
        .setMultiDrawIndirect(vk::True)
        .setDrawIndirectFirstInstance(vk::True)
        .setFillModeNonSolid(vk::True)
        .setSamplerAnisotropy(vk::True)
        .setShaderInt64(vk::True);   // needed to manipulate buffer device addresses in shaders

    chain.get<vk::PhysicalDeviceVulkan11Features>()
        .setShaderDrawParameters(vk::True);

    chain.get<vk::PhysicalDeviceVulkan12Features>()
        // Buffer device address: GPU pointers to buffers (GL_EXT_buffer_reference), the backbone
        // of a bindless path tracer (vertices, indices, BVH nodes, materials... without descriptors)
        .setBufferDeviceAddress(vk::True)
        // C-like layout for buffers (no vec3 padding madness) - lets C++ structs be shared as-is
        .setScalarBlockLayout(vk::True)
        // GPU/CPU sync with a single monotonically increasing counter
        .setTimelineSemaphore(vk::True)
        // Bindless (descriptor indexing)
        .setDescriptorIndexing(vk::True)
        .setShaderSampledImageArrayNonUniformIndexing(vk::True) // different invocations in the same wave can access different textures
        .setShaderStorageImageArrayNonUniformIndexing(vk::True)
        .setShaderStorageBufferArrayNonUniformIndexing(vk::True)
        .setDescriptorBindingSampledImageUpdateAfterBind(vk::True) // descriptor can be updated while bound
        .setDescriptorBindingStorageBufferUpdateAfterBind(vk::True)
        .setDescriptorBindingStorageImageUpdateAfterBind(vk::True)
        .setDescriptorBindingPartiallyBound(vk::True) // slot can be empty
        .setDescriptorBindingVariableDescriptorCount(vk::True) // actual count set at allocation
        .setRuntimeDescriptorArray(vk::True); // unsized array in shaders

    chain.get<vk::PhysicalDeviceVulkan13Features>()
        .setDynamicRendering(vk::True)
        .setSynchronization2(vk::True)
        .setMaintenance4(vk::True);

    chain.get<vk::PhysicalDeviceShaderObjectFeaturesEXT>()
        .setShaderObject(vk::True);

    chain.get<vk::PhysicalDeviceExtendedDynamicState3FeaturesEXT>()
        .setExtendedDynamicState3RasterizationSamples(vk::True)
        .setExtendedDynamicState3ColorBlendEnable(vk::True)
        .setExtendedDynamicState3ColorBlendEquation(vk::True)
        .setExtendedDynamicState3ColorWriteMask(vk::True)
        .setExtendedDynamicState3PolygonMode(vk::True)
        .setExtendedDynamicState3AlphaToCoverageEnable(vk::True)
        .setExtendedDynamicState3DepthClampEnable(vk::True)
        .setExtendedDynamicState3LogicOpEnable(vk::True)
        .setExtendedDynamicState3AlphaToOneEnable(vk::True);

    // Hardware ray tracing (ray queries from compute shaders) when available
    std::vector<const char*> extensions = requiredExtensions;
    if(SupportsRayQuery(*physicalDevice))
    {
        extensions.insert(extensions.end(), RayTracingExtensions.begin(), RayTracingExtensions.end());
        chain.get<vk::PhysicalDeviceAccelerationStructureFeaturesKHR>().setAccelerationStructure(vk::True);
        chain.get<vk::PhysicalDeviceRayQueryFeaturesKHR>().setRayQuery(vk::True);
    }
    else
    {
        chain.unlink<vk::PhysicalDeviceAccelerationStructureFeaturesKHR>();
        chain.unlink<vk::PhysicalDeviceRayQueryFeaturesKHR>();
    }

    // pEnabledFeatures must stay null when PhysicalDeviceFeatures2 is chained
    chain.get<vk::DeviceCreateInfo>()
        .setQueueCreateInfos(queueCreateInfos)
        .setPEnabledExtensionNames(extensions);

    vk::raii::Device device(physicalDevice, chain.get<vk::DeviceCreateInfo>());
    VkExtManager::InitDevice(device);
    return device;
}

vk::raii::Sampler RaiiHelper::MakeSampler(vk::Filter oversampling, vk::Filter undersampling, vk::SamplerMipmapMode mipmapMode, bool hasAniso)
{
    // Mag -> Oversampling, Min -> Undersampling
    // what to do when reading OOB (repeat, clamp, mirror...)
    // Anisotropy -> Avoiding blur caused by mipmapping by doing clever more sampling
    // Comparaison operation for shadow mapping apparently
    vk::SamplerCreateInfo createInfo = vk::SamplerCreateInfo{}
        .setMagFilter(static_cast<vk::Filter>(oversampling))
        .setMinFilter(static_cast<vk::Filter>(undersampling))
        .setAddressModeU(vk::SamplerAddressMode::eRepeat)
        .setAddressModeV(vk::SamplerAddressMode::eRepeat)
        .setAddressModeW(vk::SamplerAddressMode::eRepeat)
        .setAnisotropyEnable(hasAniso ? VK_TRUE : VK_FALSE)
        .setMaxAnisotropy(hasAniso ? ApplicationInfo::Get().GetProperties().limits.maxSamplerAnisotropy : 0.0f)
        .setBorderColor(vk::BorderColor::eIntOpaqueBlack)
        .setUnnormalizedCoordinates(VK_FALSE)
        .setCompareEnable(VK_FALSE)
        .setCompareOp(vk::CompareOp::eAlways)
        .setMipmapMode(static_cast<vk::SamplerMipmapMode>(mipmapMode))
        .setMipLodBias(0.0f)
        .setMinLod(0.0f)
        .setMaxLod(VK_LOD_CLAMP_NONE);

    return vk::raii::Sampler(ApplicationInfo::RaiiDevice(), createInfo);
}

vk::raii::ImageView RaiiHelper::MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount)
{
    return RaiiHelper::MakeImageView(image, format, mipCount, ApplicationHelper::GetImageAspectFlags(format));
}

vk::raii::ImageView RaiiHelper::MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount, vk::ImageAspectFlags aspectMask)
{
    return RaiiHelper::MakeImageView(image, format, mipCount, aspectMask, vk::ImageViewType::e2D);
}

vk::raii::ImageView RaiiHelper::MakeImageView(vk::Image image, vk::Format format, uint32_t mipCount, vk::ImageAspectFlags aspectMask, vk::ImageViewType type)
{
    vk::ImageSubresourceRange subresourceRange = vk::ImageSubresourceRange{}
        .setAspectMask(aspectMask)
        .setBaseMipLevel(0)
        .setLevelCount(mipCount)
        .setBaseArrayLayer(0)
        .setLayerCount(type == vk::ImageViewType::eCube ? 6u : 1u);

    vk::ImageViewCreateInfo createInfo = vk::ImageViewCreateInfo{}
        .setImage(image)
        .setViewType(type)
        .setFormat(format)
        .setSubresourceRange(subresourceRange);

    return vk::raii::ImageView(ApplicationInfo::RaiiDevice(), createInfo);
}
