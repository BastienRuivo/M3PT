

#include <cstdio>

#include "asset/AssetImporter.h"
#include "application/ApplicationHelper.h"
#include "application/DebugLayer.h"
#include "asset/ImporterHelper.h"
#include "glm/ext/matrix_float4x4.hpp"
#include <cstddef>
#include <cstdint>
#include <string>
#include <sys/stat.h>
#include <vector>
#include <vulkan/vulkan.hpp>

bool AssetImporter::Load(const std::filesystem::path& path)
{
    if(path.empty() || !std::filesystem::exists(path))
    {
        DebugLayer::Log(DebugLayer::LogType::WARNING, "File '" + path.string() + "' does not exist");
        return false;
    }
    else if (path.extension() != ".m3vkasset")
    {
        DebugLayer::Log(DebugLayer::LogType::WARNING, "File '" + path.string() + "' is not a valid .m3vkasset file");
        return false;
    }

    auto file = fopen(path.string().c_str(), "rb");

    if(file == nullptr)
    {
        DebugLayer::Log(DebugLayer::LogType::WARNING, "Failed to open file " + path.string());
        return false;
    }

    fread(&Version, sizeof(uint32_t), 1, file);

    if(Version != VERSION)
    {
        DebugLayer::Log(DebugLayer::LogType::WARNING, "File '" + path.string() + "' version : " + std::to_string(Version) + " != " + std::to_string(VERSION));
        return false;
    }

    fread(&Header, sizeof(Header), 1, file);

    // DATAS
    Materials.resize(Header.MaterialCount);
    fread(Materials.data(), sizeof(MaterialImport), Header.MaterialCount, file);

    Textures.resize(Header.TextureCount);
    fread(Textures.data(), sizeof(TextureImport), Header.TextureCount, file);

    SubMeshes.resize(Header.SubMeshCount);
    fread(SubMeshes.data(), sizeof(SubMeshImport), Header.SubMeshCount, file);

    VertexDatas.resize(Header.VertexCount);
    fread(VertexDatas.data(), sizeof(Vertex), Header.VertexCount, file);

    IndexDatas.resize(Header.IndexCount);
    fread(IndexDatas.data(), sizeof(uint32_t), Header.IndexCount, file);

    TextureDatas.resize(Header.TextureDataCount);
    fread(TextureDatas.data(), sizeof(std::byte), Header.TextureDataCount, file);

    fclose(file);

    return true;
}

void AssetImporter::Clear()
{
    Materials.clear();
    Textures.clear();
    SubMeshes.clear();
    VertexDatas.clear();
    IndexDatas.clear();
    TextureDatas.clear();
}

void AssetImporter::LoadAsset(BindingManager& allocator, const std::filesystem::path & modelPath, MeshRegistry & meshRegistry, MaterialRegistry & materialRegistry, vk::CommandPool uploadPool, vk::Queue uploadQueue, vk::Sampler sampler, glm::mat4 transform)
{
    AssetImporter importer;

    std::chrono::high_resolution_clock::time_point t1 = std::chrono::high_resolution_clock::now();

    if(!importer.Load(modelPath))
    {
        return ;
    }

    std::chrono::high_resolution_clock::time_point t2 = std::chrono::high_resolution_clock::now();

    DebugLayer::Log(DebugLayer::LogType::INFO, "AssetImporter load time: " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(t2 - t1).count()) + "ms");

    uint32_t materialOffset = materialRegistry.MaterialsCount();
    {
        PoolStageBuffer uploadBuffer(4096 * 4096 * 4, StageBuffer::Usage::Upload);
        uploadBuffer.Map();
        std::array<ImporterHelper::UploadCommand, 16> uploadCommands;
        uint32_t uploadCommandCount = 0;

        MaterialProperties defaultMaterial = materialRegistry.DefaultMaterial();

        uint32_t materialOffset = materialRegistry.MaterialsCount();
        for(unsigned int i = 0; i < importer.Header.MaterialCount; i++)
        {
            const auto & material = importer.Materials[i];
            MaterialProperties gpuMaterial = MaterialProperties {
                .BaseColorTexId = material.BaseColorTexId,
                .NormalMapTexId = material.NormalMapTexId,
                .MRAOTexId = material.MRAOTexId,
                .MaterialType = material.MaterialType,
                .BaseColor = material.BaseColor,
                .Metallic = material.Metallic,
                .Roughness = material.Roughness
            };

            gpuMaterial.BaseColorTexId = material.BaseColorTexId == UINT32_MAX ? defaultMaterial.BaseColorTexId: ImporterHelper::LoadTexture(allocator, importer.Textures, importer.TextureDatas, material.BaseColorTexId, materialRegistry, uploadBuffer, uploadCommands.data(), uploadCommandCount, sampler, uploadPool, uploadQueue).StaticIndex();
            gpuMaterial.NormalMapTexId = material.NormalMapTexId == UINT32_MAX ? defaultMaterial.NormalMapTexId : ImporterHelper::LoadTexture(allocator, importer.Textures, importer.TextureDatas, material.NormalMapTexId, materialRegistry, uploadBuffer, uploadCommands.data(), uploadCommandCount, sampler, uploadPool, uploadQueue).StaticIndex();
            gpuMaterial.MRAOTexId = material.MRAOTexId == UINT32_MAX ? defaultMaterial.MRAOTexId : ImporterHelper::LoadTexture(allocator, importer.Textures, importer.TextureDatas, material.MRAOTexId, materialRegistry, uploadBuffer, uploadCommands.data(), uploadCommandCount, sampler, uploadPool, uploadQueue).StaticIndex();

            materialRegistry.RegisterMaterial(gpuMaterial);
        }

        ImporterHelper::UploadTexture({uploadCommands.data(), uploadCommandCount}, uploadBuffer, uploadQueue, uploadPool);
        uploadBuffer.Unmap();
    }

    std::chrono::high_resolution_clock::time_point t3 = std::chrono::high_resolution_clock::now();

    DebugLayer::Log(DebugLayer::LogType::INFO, "AssetImporter material load time: " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(t3 - t2).count()) + "ms");

    std::vector<MeshHandle> subMeshes;

    uint32_t meshCount = importer.Header.SubMeshCount;
    for(unsigned int i = 0; i < meshCount; i++)
    {
        const auto & mesh = importer.SubMeshes[i];

        std::span<const Vertex> vertices(importer.VertexDatas.data() + mesh.VertexOffset, mesh.VertexCount);
        std::span<const uint32_t> indices(importer.IndexDatas.data() + mesh.IndexOffset, mesh.IndexCount);

        MaterialProperties material = materialRegistry.Material(mesh.MaterialIndex + materialOffset);
        uint32_t submesh = meshRegistry.RegisterMesh(static_cast<MaterialType>(material.MaterialType), vertices, indices);
        InstanceData instance = {
            .LocalToWorldMatrix = transform,
            .AabbMin = mesh.AABBMin,
            .MaterialIndex = materialOffset + mesh.MaterialIndex,
            .AabbMax = mesh.AABBMax,
            .MeshIndex = submesh
        };

        meshRegistry.RegisterInstance(static_cast<MaterialType>(material.MaterialType), instance);
    }

    std::chrono::high_resolution_clock::time_point t4 = std::chrono::high_resolution_clock::now();
    DebugLayer::Log(DebugLayer::LogType::INFO, "AssetImporter mesh load time: " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(t4 - t3).count()) + "ms");
    DebugLayer::Log(DebugLayer::LogType::INFO, "AssetImporter load time: " + std::to_string(std::chrono::duration_cast<std::chrono::milliseconds>(t4 - t1).count()) + "ms -------------------------------------------");
}
