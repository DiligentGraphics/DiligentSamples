/*
 *  Copyright 2026 Diligent Graphics LLC
 *
 *  Licensed under the Apache License, Version 2.0 (the "License");
 *  you may not use this file except in compliance with the License.
 *  You may obtain a copy of the License at
 *
 *      http://www.apache.org/licenses/LICENSE-2.0
 *
 *  Unless required by applicable law or agreed to in writing, software
 *  distributed under the License is distributed on an "AS IS" BASIS,
 *  WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *  See the License for the specific language governing permissions and
 *  limitations under the License.
 *
 *  In no event and under no legal theory, whether in tort (including negligence),
 *  contract, or otherwise, unless required by applicable law (such as deliberate
 *  and grossly negligent acts) or agreed to in writing, shall any Contributor be
 *  liable for any damages, including any direct, indirect, special, incidental,
 *  or consequential damages of any character arising as a result of this License or
 *  out of the use or inability to use the software (including but not limited to damages
 *  for loss of goodwill, work stoppage, computer failure or malfunction, or any and
 *  all other commercial damages or losses), even if such Contributor has been advised
 *  of the possibility of such damages.
 */

#include "RadientTestScene.hpp"

#include "Errors.hpp"
#include "RefCntAutoPtr.hpp"
#include "imgui.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <vector>

namespace Diligent
{

namespace
{

constexpr Float32 Pi = 3.14159265358979323846f;

constexpr int MinCubeCount       = 1;
constexpr int MaxCubeCount       = 100000;
constexpr int MinBranchingFactor = 2;
constexpr int MaxBranchingFactor = 16;

Uint32 ClampToUint(int Value, int MinValue, int MaxValue)
{
    Value = std::max(MinValue, std::min(Value, MaxValue));
    return static_cast<Uint32>(Value);
}

RadientTransform MakeRootTransform(double Time)
{
    static constexpr Float32 RotationSpeed = 0.35f;

    RadientTransform Transform{};
    Transform.Rotation = MakeYRotation(static_cast<Float32>(Time) * RotationSpeed);
    return Transform;
}

RadientTransform MakeCubeTransform(Uint32 CubeIndex, Uint32 BranchingFactor)
{
    const Uint32  Slot  = CubeIndex % BranchingFactor;
    const Float32 Step  = 2.f * Pi / static_cast<Float32>(BranchingFactor);
    const Float32 Angle = static_cast<Float32>(Slot) * Step;

    RadientTransform Transform{};
    Transform.Position = {
        static_cast<Float32>(std::cos(Angle)) * 1.35f,
        (Slot & 0x1u) != 0 ? 0.45f : -0.45f,
        static_cast<Float32>(std::sin(Angle)) * 1.35f};
    Transform.Scale = {0.28f, 0.28f, 0.28f};
    return Transform;
}

void CheckRadientStatus(RADIENT_STATUS Status, const char* Operation)
{
    CHECK_ERR(RADIENT_SUCCEEDED(Status),
              Operation, " failed with Radient status ", static_cast<Int32>(Status));
}

class HierarchyCubesScene final : public IRadientTestScene
{
public:
    virtual const Char* GetName() const override final { return "Hierarchy Cubes"; }
    virtual void        DrawSettingsUI(bool& RebuildScene) override final;
    virtual void        Build(const RadientTestSceneContext& Context) override final;
    virtual void        Update(const RadientTestSceneContext& Context) override final;
    virtual void        Clear(IRadientSceneWriter* pSceneWriter) override final;

private:
    void EnsureAssets(IRadientAssetManager* pAssetManager);

    int m_CubeCount       = 50000;
    int m_BranchingFactor = 8;

    Uint32 m_ActiveCubeCount       = 0;
    Uint32 m_ActiveBranchingFactor = 0;

    RadientEntityID m_Root = InvalidRadientEntityID;

    RefCntAutoPtr<IRadientMaterialAsset> m_pCubeMaterial;
    RefCntAutoPtr<IRadientMeshAsset>     m_pCubeMesh;
    std::vector<RadientEntityID>         m_CubeEntities;
};

void HierarchyCubesScene::DrawSettingsUI(bool& RebuildScene)
{
    ImGui::SliderInt("Cube count", &m_CubeCount, MinCubeCount, MaxCubeCount);
    ImGui::SliderInt("Branching factor", &m_BranchingFactor, MinBranchingFactor, MaxBranchingFactor);

    if (ImGui::Button("Rebuild Scene"))
        RebuildScene = true;

    ImGui::Text("Active cubes: %u", m_ActiveCubeCount);
    ImGui::Text("Active branching factor: %u", m_ActiveBranchingFactor);
}

void HierarchyCubesScene::Build(const RadientTestSceneContext& Context)
{
    EnsureAssets(Context.pAssetManager);

    m_ActiveCubeCount       = ClampToUint(m_CubeCount, MinCubeCount, MaxCubeCount);
    m_ActiveBranchingFactor = ClampToUint(m_BranchingFactor, MinBranchingFactor, MaxBranchingFactor);

    RadientEntityDesc RootDesc{};
    RootDesc.Name      = "Hierarchy Cubes Root";
    RootDesc.Transform = MakeRootTransform(Context.Time);
    CheckRadientStatus(Context.pSceneWriter->CreateEntity(RootDesc, m_Root),
                       "IRadientSceneWriter::CreateEntity(HierarchyRoot)");

    m_CubeEntities.resize(m_ActiveCubeCount, InvalidRadientEntityID);

    RadientMeshComponent CubeMesh{};
    CubeMesh.pMesh = m_pCubeMesh;

    RadientMeshRendererComponent CubeRenderer{};

    for (Uint32 CubeIndex = 0; CubeIndex < m_ActiveCubeCount; ++CubeIndex)
    {
        RadientEntityDesc CubeDesc{};
        CubeDesc.Parent    = CubeIndex < m_ActiveBranchingFactor ?
               m_Root :
               m_CubeEntities[(CubeIndex - m_ActiveBranchingFactor) / m_ActiveBranchingFactor];
        CubeDesc.Transform = MakeCubeTransform(CubeIndex, m_ActiveBranchingFactor);
        CheckRadientStatus(Context.pSceneWriter->CreateEntity(CubeDesc, m_CubeEntities[CubeIndex]),
                           "IRadientSceneWriter::CreateEntity(HierarchyCube)");

        CheckRadientStatus(Context.pSceneWriter->SetMesh(m_CubeEntities[CubeIndex], CubeMesh),
                           "IRadientSceneWriter::SetMesh(HierarchyCube)");
        CheckRadientStatus(Context.pSceneWriter->SetMeshRenderer(m_CubeEntities[CubeIndex], CubeRenderer),
                           "IRadientSceneWriter::SetMeshRenderer(HierarchyCube)");
    }
}

void HierarchyCubesScene::Update(const RadientTestSceneContext& Context)
{
    if (m_Root == InvalidRadientEntityID)
        return;

    CheckRadientStatus(Context.pSceneWriter->SetLocalTransform(m_Root, MakeRootTransform(Context.Time)),
                       "IRadientSceneWriter::SetLocalTransform(HierarchyRoot)");
}

void HierarchyCubesScene::Clear(IRadientSceneWriter* pSceneWriter)
{
    if (m_Root != InvalidRadientEntityID)
    {
        CheckRadientStatus(pSceneWriter->DestroyEntity(m_Root),
                           "IRadientSceneWriter::DestroyEntity(HierarchyRoot)");
        m_Root = InvalidRadientEntityID;
    }

    m_CubeEntities.clear();
    m_ActiveCubeCount       = 0;
    m_ActiveBranchingFactor = 0;
}

void HierarchyCubesScene::EnsureAssets(IRadientAssetManager* pAssetManager)
{
    if (!m_pCubeMaterial)
    {
        RadientMaterialCreateInfo MaterialCI{};
        MaterialCI.Name            = "Hierarchy Cube Material";
        MaterialCI.BaseColorFactor = {1.f, 1.f, 1.f, 1.f};
        MaterialCI.MetallicFactor  = 0.0f;
        MaterialCI.RoughnessFactor = 0.55f;
        CheckRadientStatus(pAssetManager->CreateMaterial(MaterialCI, &m_pCubeMaterial),
                           "IRadientAssetManager::CreateMaterial(HierarchyCube)");
    }

    if (!m_pCubeMesh)
    {
        static constexpr std::array<RadientColorRGBA8, 6> FaceColors =
            {
                RadientColorRGBA8{255, 64, 64, 255},
                RadientColorRGBA8{64, 220, 100, 255},
                RadientColorRGBA8{80, 140, 255, 255},
                RadientColorRGBA8{255, 220, 64, 255},
                RadientColorRGBA8{220, 80, 255, 255},
                RadientColorRGBA8{64, 230, 230, 255},
            };

        RadientCubeMeshCreateInfo MeshCI{};
        MeshCI.Name        = "Hierarchy Cube Mesh";
        MeshCI.Size        = 1.0f;
        MeshCI.pMaterial   = m_pCubeMaterial;
        MeshCI.pFaceColors = FaceColors.data();
        CheckRadientStatus(CreateRadientCubeMesh(pAssetManager, MeshCI, &m_pCubeMesh),
                           "CreateRadientCubeMesh(HierarchyCube)");
    }
}

} // namespace

std::unique_ptr<IRadientTestScene> CreateHierarchyCubesScene()
{
    return std::unique_ptr<IRadientTestScene>{new HierarchyCubesScene{}};
}

} // namespace Diligent
