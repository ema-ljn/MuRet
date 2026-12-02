#include "Actors/Drawing/PartCloth.h"

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "Maps/ClothWind.h"
#include "Models/Cloth.h"
#include "Models/Skinning.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/ClothCarry.h"

#include <glm/ext/vector_float3.hpp>

#include <algorithm>
#include <array>
#include <bit>
#include <cstddef>
#include <cstdint>
#include <format>
#include <optional>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace Client::Actors::Drawing
{
namespace
{
constexpr std::uint16_t GridPants = 0x1424;
constexpr std::uint16_t MeshPants = 0x1425;
constexpr std::uint16_t WideGridPants = 0x1428;
// 0x60d3e4: 0x455190 with 0.005f (0x3ba3d70a) and 5, without looking at +0x78.
constexpr float StepTime = std::bit_cast<float>(0x3ba3d70au);
constexpr int StepsPerFrame = 5;
// 0x60d27d and 0x60d348: the +0x20 (0x4561d0) on mesh 2, bone 0x11, from (0, 9, 7), with 0x62a (Item\t_lower_14m.tga)
// on 0x1424 and the record's texture of mesh 2 on 0x1428, and flags 0x1406.
constexpr std::int32_t GridMesh = 2;
constexpr std::int32_t GridBone = 0x11;
constexpr glm::vec3 GridAnchor{0.0f, 9.0f, 7.0f};
constexpr Render::TextureSlot GridTexture{0x62a};
constexpr std::uint32_t GridFlags = 0x1406;
// 0x60d2d0: the +0x24 (0x455ea0) on mesh 3, bone 2, with flags 0x20000400.
constexpr std::int32_t ClothMesh = 3;
constexpr std::int32_t ClothBone = 2;
constexpr std::uint32_t ClothFlags = 0x20000400;
constexpr std::int32_t SphereBone = 2;

struct Sphere
{
    glm::vec3 local{};
    float radius = 0.0f;
};
// 0x60d29b and 0x60d364..0x60d3a1.
constexpr Sphere GridSphere{.local = {0.0f, -15.0f, -20.0f}, .radius = 30.0f};
// 0x60d2e1..0x60d3a1.
constexpr std::array<Sphere, 5> ClothSpheres{{{.local = {0.0f, 0.0f, -15.0f}, .radius = 22.0f},
                                              {.local = {0.0f, 0.0f, -27.0f}, .radius = 23.0f},
                                              {.local = {0.0f, 0.0f, -40.0f}, .radius = 24.0f},
                                              {.local = {0.0f, 0.0f, -54.0f}, .radius = 25.0f},
                                              {.local = {0.0f, 0.0f, -69.0f}, .radius = 26.0f}}};

Core::Unexpected<std::string> WithoutTheMesh(std::uint16_t model, std::int32_t mesh)
{
    return Core::Unexpected(std::format("0x455f06: el modelo {:#x} no tiene la malla {} de la tela", model, mesh));
}
} // namespace

bool PutsAClothOnThePart(std::uint16_t model)
{
    return model == GridPants || model == MeshPants || model == WideGridPants;
}

Core::Expected<PartClothFrame, std::string> PartCloth::Frame(std::uint16_t model, const Data::Models::Model& record,
                                                             Render::TextureSlot texture,
                                                             std::span<Models::SkinnedMesh> meshes,
                                                             const Models::ClothBody& body, Models::ClothWorld& world,
                                                             std::uint8_t map)
{
    const bool puts = PutsAClothOnThePart(model);
    if (!m_cloth && puts)
    {
        if (auto built = Build(model, record, texture, meshes, body); !built.HasValue())
            return Core::Unexpected(built.Error());
    }
    if (!m_cloth)
        return PartClothFrame::None;
    // 0x60d3c8: a part that no longer puts one releases it.
    if (!puts)
    {
        Release();
        return PartClothFrame::Released;
    }
    Models::ClothBody onTheMesh = body;
    const auto index = static_cast<std::size_t>(m_cloth->Mesh());
    if (index < meshes.size())
        onTheMesh.meshVertices = meshes[index].positions;
    m_simulatedBody = SimulatedBodyOf(onTheMesh);
    if (!m_cloth->Simulate(StepTime, StepsPerFrame, onTheMesh, world, Maps::ClothWindForMap(map)))
    {
        Release();
        return PartClothFrame::Released;
    }
    // 0x60d40b: the +0x18 with (0, 0).
    Write(meshes, std::nullopt);
    return PartClothFrame::Written;
}

PartClothFrame PartCloth::DrawCurrent(std::span<Models::SkinnedMesh> meshes, const Models::ClothBody& body) const
{
    if (!m_cloth)
        return PartClothFrame::None;
    std::optional<ClothCarry> carry;
    if (m_simulatedBody)
        carry = ClothCarryOf(*m_simulatedBody, body, m_cloth->Bone());
    Write(meshes, carry);
    return PartClothFrame::Written;
}

const Data::Models::Model* PartCloth::ModelOf(std::uint16_t model) const
{
    return m_written && m_writtenModel == model ? &*m_written : nullptr;
}

void PartCloth::Release()
{
    if (m_cloth)
        m_cloth->Release();
    m_cloth.reset();
    m_simulatedBody.reset();
}

Core::Expected<void, std::string> PartCloth::Build(std::uint16_t model, const Data::Models::Model& record,
                                                   Render::TextureSlot texture,
                                                   std::span<const Models::SkinnedMesh> meshes,
                                                   const Models::ClothBody& body)
{
    Models::Cloth cloth;
    if (model == MeshPants)
    {
        constexpr auto Index = static_cast<std::size_t>(ClothMesh);
        if (Index >= record.meshes.size() || Index >= meshes.size())
            return WithoutTheMesh(model, ClothMesh);
        cloth.BuildOnTheMesh(record.meshes[Index], ClothMesh, ClothBone, ClothFlags, meshes[Index].positions);
        for (const Sphere& sphere : ClothSpheres)
            cloth.AddSphere(sphere.local, sphere.radius, SphereBone);
    }
    else
    {
        constexpr auto Index = static_cast<std::size_t>(GridMesh);
        const Data::Models::Model& source = ModelOf(model) != nullptr ? *ModelOf(model) : record;
        if (Index >= source.meshes.size())
            return WithoutTheMesh(model, GridMesh);
        const bool wide = model == WideGridPants;
        const Models::ClothShape shape{.bone = GridBone,
                                       .anchor = GridAnchor,
                                       .columns = wide ? 7 : 5,
                                       .rows = wide ? 5 : 8,
                                       .width = wide ? 50.0f : 45.0f,
                                       .height = wide ? 100.0f : 85.0f,
                                       .front = wide ? texture : GridTexture,
                                       .back = wide ? texture : GridTexture,
                                       .flags = GridFlags};
        Data::Models::Model written = source;
        cloth.BuildTheGridOnTheMesh(shape, GridMesh, body, written.meshes[Index]);
        cloth.AddSphere(GridSphere.local, GridSphere.radius, SphereBone);
        m_written = std::move(written);
        m_writtenModel = model;
    }
    m_cloth = std::move(cloth);
    return {};
}

void PartCloth::Write(std::span<Models::SkinnedMesh> meshes, const std::optional<ClothCarry>& carry) const
{
    // 0x4568f0: particle k to vertex k of its mesh in 0x5786f9c, the ones that mesh holds.
    const auto index = static_cast<std::size_t>(m_cloth->Mesh());
    if (index >= meshes.size())
        return;
    std::vector<glm::vec3>& positions = meshes[index].positions;
    const auto particles = m_cloth->Particles();
    const std::size_t count = std::min(particles.size(), positions.size());
    for (std::size_t vertex = 0; vertex < count; ++vertex)
        positions[vertex] = carry ? carry->Carried(particles[vertex].position) : particles[vertex].position;
}
} // namespace Client::Actors::Drawing
