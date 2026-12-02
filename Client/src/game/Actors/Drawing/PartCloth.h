#pragma once

#include "Core/Expected.h"
#include "Data/Models/Model.h"
#include "GameApi.h"
#include "Models/Cloth.h"
#include "Models/Skinning.h"
#include "Render/TextureSlot.h"
#include "Actors/Drawing/ClothCarry.h"

#include <cstdint>
#include <optional>
#include <span>
#include <string>

// The cloth of a worn part (0x60d18b..0x60d425 of 0x60cf70, 08 P-C22 f): the part record's +0x14 (how many), +0x18
// (the cloths) and +0x1c, which three pants build on one of their meshes with the class of vtable 0x6b8d04. Contract:
// 06 § La tela de los pantalones.
namespace Client::Actors::Drawing
{
// 0x60d198..0x60d1b0: the pants that put a cloth on the part.
[[nodiscard]] GAME_API bool PutsAClothOnThePart(std::uint16_t model);

enum class PartClothFrame : std::uint8_t
{
    // No cloth: the part goes as 0x4ebc80 skinned it.
    None,
    // Its particles in their mesh, which 0x60b3d0 draws.
    Written,
    // 0x4fb1a0(0, object, part): released with the object's cloths (+0x190), because the part no longer puts one or a
    // step broke it. The next frame builds it again.
    Released,
};

class GAME_API PartCloth
{
public:
    // One frame of the original on the part of `model`, after 0x4ebc80 skinned `meshes` and before 0x60b3d0 draws
    // them. Without a cloth and with pants that put one, it builds it: 0x1424 and 0x1428, the grid on mesh 2
    // (0x4561d0) over the record that ModelOf gives, if there is one, or `record`, with `texture` as 0x1428's; 0x1425,
    // the cloth on mesh 3 (0x455ea0); and their spheres on bone 2 (0x455cd0). Then 0x455190(0.005f, 5) with `body` and,
    // in meshVertices, its mesh of `meshes`. Without that mesh in `record` or in `meshes`, it cuts with 0x455f06.
    [[nodiscard]] Core::Expected<PartClothFrame, std::string>
    Frame(std::uint16_t model, const Data::Models::Model& record, Render::TextureSlot texture,
          std::span<Models::SkinnedMesh> meshes, const Models::ClothBody& body, Models::ClothWorld& world,
          std::uint8_t map);

    // A draw between frames of the original: without building or simulating it, its particles to its mesh of
    // `meshes`, carried with its bone from the body of its last simulation to `body`. Without a cloth, nothing.
    [[nodiscard]] PartClothFrame DrawCurrent(std::span<Models::SkinnedMesh> meshes,
                                             const Models::ClothBody& body) const;

    // The record of `model` as the last grid built on it left it (0x4561d0 writes the model's record, and every later
    // draw of the part reads it, its outline included), or nullptr.
    [[nodiscard]] const Data::Models::Model* ModelOf(std::uint16_t model) const;

    // The +0x18 that 0x4fb1a0 releases. The record the grid wrote stays written, as in the original.
    void Release();

    // The part record's +0x18, or none.
    [[nodiscard]] const std::optional<Models::Cloth>& Cloth() const
    {
        return m_cloth;
    }

private:
    [[nodiscard]] Core::Expected<void, std::string> Build(std::uint16_t model, const Data::Models::Model& record,
                                                          Render::TextureSlot texture,
                                                          std::span<const Models::SkinnedMesh> meshes,
                                                          const Models::ClothBody& body);
    void Write(std::span<Models::SkinnedMesh> meshes, const std::optional<ClothCarry>& carry) const;

    std::optional<Models::Cloth> m_cloth;
    std::optional<SimulatedClothBody> m_simulatedBody;
    std::uint16_t m_writtenModel = 0;
    std::optional<Data::Models::Model> m_written;
};
} // namespace Client::Actors::Drawing
