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

#include "Radient01_BasicScene.hpp"

#include "Errors.hpp"
#include "FileSystem.hpp"
#include "imgui.h"

#include <algorithm>
#include <cmath>
#include <string>
#include <unordered_map>
#include <utility>

namespace Diligent
{

namespace
{

RadientTransform MakeCameraTransform(const TrackballCamera<float>& Camera)
{
    const float4x4 CameraView =
        Camera.GetRotation().ToMatrix() *
        float4x4::Translation(0.f, 0.f, -Camera.GetDist());

    const float4x4 CameraWorld = CameraView.Inverse();

    float3      Position;
    float3      Scale;
    QuaternionF Rotation;
    CameraWorld.Decompose(Position, Rotation, Scale);

    const QuaternionF NormalizedRotation = Rotation.q != float4{} ? normalize(Rotation) : QuaternionF{};

    RadientTransform Transform{};
    Transform.Position = {Position.x, Position.y, Position.z};
    Transform.Rotation = {NormalizedRotation.q.x, NormalizedRotation.q.y, NormalizedRotation.q.z, NormalizedRotation.q.w};
    Transform.Scale    = {Scale.x, Scale.y, Scale.z};
    return Transform;
}

void CheckRadientStatus(RADIENT_STATUS Status, const char* Operation)
{
    CHECK_ERR(RADIENT_SUCCEEDED(Status),
              Operation, " failed with Radient status ", static_cast<Int32>(Status));
}

void UpdateDebugVisualizationControl(IRadientView& View)
{
    static constexpr const char* DebugVisualizationNames[] = {
        "None",
        "Texture Coordinates 0",
        "Texture Coordinates 1",
        "Base Color",
        "Transparency",
        "Occlusion",
        "Emissive",
        "Metallic",
        "Roughness",
        "Diffuse Color",
        "Specular Color",
        "Reflectance 90",
        "Mesh Normal",
        "Shading Normal",
        "Motion Vectors",
        "N dot V",
        "Punctual Lighting",
        "Diffuse IBL",
        "Specular IBL",
        "White Base Color",
        "Clear Coat",
        "Clear Coat Factor",
        "Clear Coat Roughness",
        "Clear Coat Normal",
        "Sheen",
        "Sheen Color",
        "Specular Factor",
        "Specular Color Factor",
        "Sheen Roughness",
        "Anisotropy Strength",
        "Anisotropy Direction",
        "Iridescence",
        "Iridescence Factor",
        "Iridescence Thickness",
        "Transmission",
        "Thickness",
        "Scene Depth",
    };
    static_assert(_countof(DebugVisualizationNames) == RADIENT_DEBUG_VISUALIZATION_COUNT,
                  "Please update debug visualization names");

    int DebugVisualization = static_cast<int>(View.GetDesc().DebugVisualization);
    if (ImGui::Combo("Debug Visualization",
                     &DebugVisualization,
                     DebugVisualizationNames,
                     _countof(DebugVisualizationNames)))
    {
        CheckRadientStatus(
            View.SetDebugVisualization(static_cast<RADIENT_DEBUG_VISUALIZATION>(DebugVisualization)),
            "IRadientView::SetDebugVisualization");
    }
}

void UpdateSkyboxControls(IRadientView& View)
{
    static constexpr const char* SkyboxSourceNames[] = {
        "None",
        "Environment Map",
        "Explicit Texture",
        "Irradiance",
        "Prefiltered Environment",
    };
    static_assert(_countof(SkyboxSourceNames) == RADIENT_SKYBOX_SOURCE_COUNT,
                  "Please update skybox source names");

    RadientSkyboxDesc Skybox  = View.GetDesc().Skybox;
    int               Source  = static_cast<int>(Skybox.Source);
    bool              Changed = ImGui::Combo("Background Mode",
                                             &Source,
                                             SkyboxSourceNames,
                                             _countof(SkyboxSourceNames));
    if (Changed)
        Skybox.Source = static_cast<RADIENT_SKYBOX_SOURCE>(Source);

    Changed |= ImGui::SliderFloat("Environment Map Mip", &Skybox.MipLevel, 0.f, 7.f);
    if (Changed)
        CheckRadientStatus(View.SetSkybox(Skybox), "IRadientView::SetSkybox");
}

bool UpdateBloomControls(RadientBloomDesc& Bloom)
{
    bool Changed = false;

    ImGui::PushID("Bloom");

    bool Enabled = Bloom.Enabled != False;
    if (ImGui::Checkbox("Enabled", &Enabled))
    {
        Bloom.Enabled = Enabled ? True : False;
        Changed       = true;
    }

    ImGui::BeginDisabled(!Enabled);
    Changed |= ImGui::SliderFloat("Intensity", &Bloom.Intensity, 0.f, 2.f);
    Changed |= ImGui::SliderFloat("Threshold", &Bloom.Threshold, 0.f, 5.f);
    Changed |= ImGui::SliderFloat("Soft Threshold", &Bloom.SoftThreshold, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Radius", &Bloom.Radius, 0.01f, 1.f);
    ImGui::EndDisabled();

    ImGui::PopID();
    return Changed;
}

bool UpdateTemporalAntiAliasingControls(RadientTemporalAntiAliasingDesc& TemporalAntiAliasing)
{
    bool Changed = false;

    ImGui::PushID("TemporalAntiAliasing");

    bool Enabled = TemporalAntiAliasing.Enabled != False;
    if (ImGui::Checkbox("Enabled", &Enabled))
    {
        TemporalAntiAliasing.Enabled = Enabled ? True : False;
        Changed                      = true;
    }

    ImGui::BeginDisabled(!Enabled);
    Changed |= ImGui::SliderFloat("Temporal Stability Factor",
                                  &TemporalAntiAliasing.TemporalStabilityFactor,
                                  0.f,
                                  1.f);
    ImGui::EndDisabled();

    ImGui::PopID();
    return Changed;
}

bool UpdateSSAOControls(RadientSSAODesc& SSAO)
{
    bool Changed = false;

    ImGui::PushID("SSAO");

    bool Enabled = SSAO.Enabled != False;
    if (ImGui::Checkbox("Enabled", &Enabled))
    {
        SSAO.Enabled = Enabled ? True : False;
        Changed      = true;
    }

    ImGui::BeginDisabled(!Enabled);

    static constexpr const char* AlgorithmNames[] = {"GTAO", "HBAO", "VBAO"};
    int                          Algorithm        = static_cast<int>(SSAO.Algorithm);
    if (ImGui::Combo("Algorithm", &Algorithm, AlgorithmNames, _countof(AlgorithmNames)))
    {
        SSAO.Algorithm = static_cast<RADIENT_SSAO_ALGORITHM>(Algorithm);
        Changed        = true;
    }

    if (SSAO.Algorithm == RADIENT_SSAO_ALGORITHM_VBAO)
        Changed |= ImGui::SliderFloat("Bitmask Thickness", &SSAO.BitmaskThickness, 0.05f, 2.f);

    Changed |= ImGui::SliderFloat("Effect Radius", &SSAO.EffectRadius, 0.f, 10.f);
    Changed |= ImGui::SliderFloat("Effect Falloff Range", &SSAO.EffectFalloffRange, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Radius Multiplier", &SSAO.RadiusMultiplier, 0.3f, 3.f);
    Changed |= ImGui::SliderFloat("Depth MIP Sampling Offset", &SSAO.DepthMIPSamplingOffset, 2.f, 6.f);
    Changed |= ImGui::SliderFloat("Temporal Stability Factor", &SSAO.TemporalStabilityFactor, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Spatial Reconstruction", &SSAO.SpatialReconstructionRadius, 0.f, 8.f);

    ImGui::EndDisabled();
    ImGui::PopID();
    return Changed;
}

bool UpdateSSRControls(RadientSSRDesc& SSR)
{
    bool Changed = false;

    ImGui::PushID("SSR");

    bool Enabled = SSR.Enabled != False;
    if (ImGui::Checkbox("Enabled", &Enabled))
    {
        SSR.Enabled = Enabled ? True : False;
        Changed     = true;
    }

    ImGui::BeginDisabled(!Enabled);

    Changed |= ImGui::SliderFloat("Depth Buffer Thickness", &SSR.DepthBufferThickness, 0.f, 1.f, "%.3f");
    Changed |= ImGui::SliderFloat("Roughness Threshold", &SSR.RoughnessThreshold, 0.f, 1.f);

    int MostDetailedMip = static_cast<int>(SSR.MostDetailedMip);
    if (ImGui::SliderInt("Most Detailed Mip", &MostDetailedMip, 0, 6))
    {
        SSR.MostDetailedMip = static_cast<Uint32>(MostDetailedMip);
        Changed             = true;
    }

    int MaxTraversalIntersections = static_cast<int>(SSR.MaxTraversalIntersections);
    if (ImGui::SliderInt("Max Traversal Intersections", &MaxTraversalIntersections, 1, 256))
    {
        SSR.MaxTraversalIntersections = static_cast<Uint32>(MaxTraversalIntersections);
        Changed                       = true;
    }

    Changed |= ImGui::SliderFloat("GGX Importance Sample Bias", &SSR.GGXImportanceSampleBias, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Spatial Reconstruction Radius", &SSR.SpatialReconstructionRadius, 0.f, 8.f);
    Changed |= ImGui::SliderFloat("Temporal Radiance Stability", &SSR.TemporalRadianceStabilityFactor, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Temporal Variance Stability", &SSR.TemporalVarianceStabilityFactor, 0.f, 1.f);
    Changed |= ImGui::SliderFloat("Bilateral Cleanup Spatial Sigma", &SSR.BilateralCleanupSpatialSigmaFactor, 0.f, 4.f);

    ImGui::EndDisabled();
    ImGui::PopID();
    return Changed;
}

bool UpdateDepthOfFieldControls(RadientDepthOfFieldDesc& DepthOfField)
{
    bool Changed = false;

    ImGui::PushID("DepthOfField");

    bool Enabled = DepthOfField.Enabled != False;
    if (ImGui::Checkbox("Enabled", &Enabled))
    {
        DepthOfField.Enabled = Enabled ? True : False;
        Changed              = true;
    }

    ImGui::BeginDisabled(!Enabled);

    Changed |= ImGui::SliderFloat("Maximum Circle of Confusion", &DepthOfField.MaxCircleOfConfusion, 0.005f, 0.02f, "%.3f");

    bool TemporalSmoothing = DepthOfField.TemporalSmoothing != False;
    if (ImGui::Checkbox("Temporal Smoothing", &TemporalSmoothing))
    {
        DepthOfField.TemporalSmoothing = TemporalSmoothing ? True : False;
        Changed                        = true;
    }

    ImGui::BeginDisabled(!TemporalSmoothing);
    Changed |= ImGui::SliderFloat("Temporal Stability Factor", &DepthOfField.TemporalStabilityFactor, 0.f, 1.f);
    ImGui::EndDisabled();

    int BokehKernelRingCount = static_cast<int>(DepthOfField.BokehKernelRingCount);
    if (ImGui::SliderInt("Bokeh Kernel Ring Count", &BokehKernelRingCount, 2, 5))
    {
        DepthOfField.BokehKernelRingCount = static_cast<Uint32>(BokehKernelRingCount);
        Changed                           = true;
    }

    int BokehKernelRingDensity = static_cast<int>(DepthOfField.BokehKernelRingDensity);
    if (ImGui::SliderInt("Bokeh Kernel Ring Density", &BokehKernelRingDensity, 2, 7))
    {
        DepthOfField.BokehKernelRingDensity = static_cast<Uint32>(BokehKernelRingDensity);
        Changed                             = true;
    }

    bool KarisInverse = DepthOfField.KarisInverse != False;
    if (ImGui::Checkbox("Karis Inverse", &KarisInverse))
    {
        DepthOfField.KarisInverse = KarisInverse ? True : False;
        Changed                   = true;
    }

    ImGui::EndDisabled();
    ImGui::PopID();
    return Changed;
}

} // namespace

SampleBase* CreateSample()
{
    return new Radient01_BasicScene();
}

Radient01_BasicScene::~Radient01_BasicScene()
{
    if (m_pAssetManager != nullptr)
        CheckRadientStatus(m_pAssetManager->Stop(m_pImmediateContext), "IRadientAssetManager::Stop");
}

void Radient01_BasicScene::Initialize(const SampleInitInfo& InitInfo)
{
    SampleBase::Initialize(InitInfo);

    CreateRadientObjects();
    LoadScene();
}

// Render a frame
void Radient01_BasicScene::Render()
{
    // Clear the back buffer
    const float ClearColor[] = {0.350f, 0.350f, 0.350f, 1.0f};
    // Let the engine perform required state transitions
    ITextureView* pRTV = m_pSwapChain->GetCurrentBackBufferRTV();
    ITextureView* pDSV = m_pSwapChain->GetDepthBufferDSV();
    m_pImmediateContext->ClearRenderTarget(pRTV, ClearColor, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    m_pImmediateContext->ClearDepthStencil(pDSV, CLEAR_DEPTH_FLAG, 1.f, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    CreateFrameRenderTarget();

    RadientRenderAttribs RenderAttribs{};
    RenderAttribs.pView          = m_pView;
    RenderAttribs.pDeviceContext = m_pImmediateContext;
    RenderAttribs.Time           = m_CurrTime;
    RenderAttribs.DeltaTime      = m_ElapsedTime;

    CheckRadientStatus(m_pRenderer->Render(RenderAttribs), "IRadientRenderer::Render");
}

void Radient01_BasicScene::Update(double CurrTime, double ElapsedTime, bool DoUpdateUI)
{
    SampleBase::Update(CurrTime, ElapsedTime, DoUpdateUI);

    m_CurrTime    = CurrTime;
    m_ElapsedTime = ElapsedTime;

    UpdateRadient();
}

void Radient01_BasicScene::UpdateUI()
{
    ImGui::SetNextWindowPos(ImVec2{10, 10}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Settings", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
#if FILE_DIALOG_SUPPORTED
        if (ImGui::Button("Load GLTF"))
        {
            FileDialogAttribs OpenDialogAttribs{FILE_DIALOG_TYPE_OPEN};
            OpenDialogAttribs.Title  = "Select GLTF file";
            OpenDialogAttribs.Filter = "glTF files\0*.gltf;*.glb\0";

            const std::string FileName = FileSystem::FileDialog(OpenDialogAttribs);
            if (!FileName.empty())
                LoadGLTFModel(FileName.c_str());
        }
#endif

        UpdateAnimationControls();

        if (m_pView != nullptr)
        {
            UpdateDebugVisualizationControl(*m_pView);
            UpdateSkyboxControls(*m_pView);
        }

        if (m_pView != nullptr && ImGui::CollapsingHeader("Bloom", ImGuiTreeNodeFlags_DefaultOpen))
        {
            RadientBloomDesc Bloom = m_pView->GetDesc().Bloom;
            if (UpdateBloomControls(Bloom))
                CheckRadientStatus(m_pView->SetBloom(Bloom), "IRadientView::SetBloom");
        }

        if (m_pView != nullptr && ImGui::CollapsingHeader("Temporal Anti-Aliasing", ImGuiTreeNodeFlags_DefaultOpen))
        {
            RadientTemporalAntiAliasingDesc TemporalAntiAliasing = m_pView->GetDesc().TemporalAntiAliasing;
            if (UpdateTemporalAntiAliasingControls(TemporalAntiAliasing))
            {
                CheckRadientStatus(m_pView->SetTemporalAntiAliasing(TemporalAntiAliasing),
                                   "IRadientView::SetTemporalAntiAliasing");
            }
        }

        if (m_pView != nullptr && ImGui::CollapsingHeader("Screen-Space Ambient Occlusion", ImGuiTreeNodeFlags_DefaultOpen))
        {
            RadientSSAODesc SSAO = m_pView->GetDesc().SSAO;
            if (UpdateSSAOControls(SSAO))
                CheckRadientStatus(m_pView->SetSSAO(SSAO), "IRadientView::SetSSAO");
        }

        if (m_pView != nullptr && ImGui::CollapsingHeader("Screen-Space Reflections", ImGuiTreeNodeFlags_DefaultOpen))
        {
            RadientSSRDesc SSR = m_pView->GetDesc().SSR;
            if (UpdateSSRControls(SSR))
                CheckRadientStatus(m_pView->SetSSR(SSR), "IRadientView::SetSSR");
        }

        if (m_pView != nullptr && ImGui::CollapsingHeader("Depth of Field", ImGuiTreeNodeFlags_DefaultOpen))
        {
            RadientDepthOfFieldDesc DepthOfField = m_pView->GetDesc().DepthOfField;
            if (UpdateDepthOfFieldControls(DepthOfField))
                CheckRadientStatus(m_pView->SetDepthOfField(DepthOfField), "IRadientView::SetDepthOfField");

            RadientCameraComponent Camera;
            if (m_CameraEntity != InvalidRadientEntityID &&
                RADIENT_SUCCEEDED(m_pScene->GetCamera(m_CameraEntity, Camera)))
            {
                ImGui::BeginDisabled(DepthOfField.Enabled == False);
                bool CameraChanged = false;
                CameraChanged |= ImGui::SliderFloat("Aperture (f-stop)",
                                                    &Camera.FStop,
                                                    1.f,
                                                    64.f,
                                                    "%.3f",
                                                    ImGuiSliderFlags_Logarithmic | ImGuiSliderFlags_AlwaysClamp);

                // The full clipping range is much wider than the useful focus
                // range and makes it difficult to place the focus plane on a
                // visible surface. Scale the control around the orbit distance.
                const float CameraDistance   = m_CameraController.GetDist();
                const float MinFocusDistance = std::max(Camera.ClippingRange.x, CameraDistance / 100.f);
                const float MaxFocusDistance = std::min(Camera.ClippingRange.y, CameraDistance * 3.f);
                CameraChanged |= ImGui::SliderFloat("Focus Distance",
                                                    &Camera.FocusDistance,
                                                    MinFocusDistance,
                                                    MaxFocusDistance,
                                                    "%.3f",
                                                    ImGuiSliderFlags_AlwaysClamp);
                if (CameraChanged)
                {
                    CheckRadientStatus(m_pSceneWriter->SetCamera(m_CameraEntity, Camera),
                                       "IRadientSceneWriter::SetCamera");
                }
                ImGui::EndDisabled();
            }
        }
    }
    ImGui::End();
}

void Radient01_BasicScene::UpdateRadient()
{
    const RADIENT_STATUS ImportStatus = m_pSceneImporter->ProcessPendingImports();
    CheckRadientStatus(ImportStatus,
                       "IRadientSceneImporter::ProcessPendingImports");

    if (m_AnimationDiscoveryPending && ImportStatus != RADIENT_STATUS_PENDING)
    {
        m_AnimationDiscoveryPending = false;
        if (RADIENT_SUCCEEDED(ImportStatus))
            DiscoverSceneAnimations();
    }

    UpdateAnimationPlayback();

    if (m_CameraEntity != InvalidRadientEntityID)
    {
        m_CameraController.Update(m_InputController);
        CheckRadientStatus(m_pSceneWriter->SetLocalTransform(m_CameraEntity, MakeCameraTransform(m_CameraController)),
                           "IRadientSceneWriter::SetLocalTransform(Camera)");
    }

    CheckRadientStatus(m_pSceneWriter->CommitChanges(), "IRadientSceneWriter::CommitChanges");
}

void Radient01_BasicScene::ReleaseSwapChainBuffers()
{
    if (m_pView != nullptr)
        CheckRadientStatus(m_pView->SetRenderTarget(nullptr), "IRadientView::SetRenderTarget");

    m_pRenderTarget.Release();
}

void Radient01_BasicScene::CreateRadientObjects()
{
    RadientEngineCreateInfo EngineCI{};
    EngineCI.Backend.Desc.Name         = "Radient local backend";
    EngineCI.Backend.Desc.Type         = RADIENT_BACKEND_TYPE_LOCAL;
    EngineCI.Backend.pDevice           = m_pDevice;
    EngineCI.Backend.pImmediateContext = m_pImmediateContext;
    EngineCI.Backend.pSwapChain        = m_pSwapChain;
    EngineCI.Assets.Desc.Name          = "Radient tutorial assets";

    CheckRadientStatus(CreateRadientEngine(EngineCI, &m_pRadientEngine), "CreateRadientEngine");

    RadientSceneCreateInfo SceneCI{};
    SceneCI.Desc.Name = "Radient basic scene";
    CheckRadientStatus(m_pRadientEngine->CreateScene(SceneCI, &m_pScene), "IRadientEngine::CreateScene");
    CheckRadientStatus(m_pRadientEngine->CreateSceneWriter(m_pScene, &m_pSceneWriter),
                       "IRadientEngine::CreateSceneWriter");
    CheckRadientStatus(m_pRadientEngine->CreateSceneImporter(m_pSceneWriter, &m_pSceneImporter),
                       "IRadientEngine::CreateSceneImporter");
    CheckRadientStatus(m_pRadientEngine->GetAssetManager(&m_pAssetManager),
                       "IRadientEngine::GetAssetManager");

    RadientRendererDesc RendererDesc{};
    RendererDesc.Name = "Radient basic scene renderer";
    CheckRadientStatus(m_pRadientEngine->CreateRenderer(RendererDesc, &m_pRenderer), "IRadientEngine::CreateRenderer");

    RadientViewDesc ViewDesc{};
    ViewDesc.TemporalAntiAliasing.Enabled = True;
    ViewDesc.Name                         = "Radient basic scene view";
    ViewDesc.pScene                       = m_pScene;
    CheckRadientStatus(m_pRenderer->CreateView(ViewDesc, &m_pView), "IRadientRenderer::CreateView");
}

void Radient01_BasicScene::LoadScene()
{
    m_CameraController.SetDistRange(1.f, 200.f);
    m_CameraController.SetDefaultDistance(5.f);
    m_CameraController.SetRotationSpeed(0.005f);
    m_CameraController.SetZoomSpeed(0.5f);
    m_CameraController.ResetDefaults();

    RadientEntityDesc CameraDesc{};
    CameraDesc.Name      = "Main Camera";
    CameraDesc.Transform = MakeCameraTransform(m_CameraController);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(CameraDesc, m_CameraEntity),
                       "IRadientSceneWriter::CreateEntity(Camera)");

    RadientCameraComponent Camera{};
    Camera.FocalLength   = 35.f;
    Camera.FStop         = 5.6f;
    Camera.FocusDistance = m_CameraController.GetDist();
    CheckRadientStatus(m_pSceneWriter->SetCamera(m_CameraEntity, Camera), "IRadientSceneWriter::SetCamera");
    CheckRadientStatus(m_pView->SetCamera(m_CameraEntity), "IRadientView::SetCamera");

    RadientTextureLoadInfo EnvironmentMapLoadInfo{};
    EnvironmentMapLoadInfo.URI = "C:/GitHub/RadientAssets/Environments/colosseum_1k.hdr";

    RefCntAutoPtr<IRadientTextureAsset> pEnvironmentMap;
    CheckRadientStatus(m_pAssetManager->LoadTexture(EnvironmentMapLoadInfo, &pEnvironmentMap),
                       "IRadientAssetManager::LoadTexture(EnvironmentMap)");

    RadientEnvironmentDesc Environment{};
    Environment.pEnvironmentMap = pEnvironmentMap;
    Environment.Color           = {1.f, 1.f, 1.f};
    Environment.Intensity       = 0.85f;
    CheckRadientStatus(m_pView->SetEnvironment(Environment), "IRadientView::SetEnvironment");

    RadientSkyboxDesc Skybox{};
    Skybox.Source    = RADIENT_SKYBOX_SOURCE_ENVIRONMENT;
    Skybox.Color     = Environment.Color;
    Skybox.Intensity = Environment.Intensity;
    Skybox.Exposure  = Environment.Exposure;
    CheckRadientStatus(m_pView->SetSkybox(Skybox), "IRadientView::SetSkybox");

#if 0
    RadientMaterialCreateInfo SphereMaterialCI{};
    SphereMaterialCI.Name            = "Procedural Sphere Material";
    SphereMaterialCI.BaseColorFactor = {0.2f, 0.55f, 0.95f, 1.f};
    SphereMaterialCI.MetallicFactor  = 1.0f;
    SphereMaterialCI.RoughnessFactor = 0.0f;

    RefCntAutoPtr<IRadientMaterialAsset> pSphereMaterial;
    CheckRadientStatus(m_pAssetManager->CreateMaterial(SphereMaterialCI, &pSphereMaterial),
                       "IRadientAssetManager::CreateMaterial(Sphere)");

    RadientSphereMeshCreateInfo SphereMeshCI{};
    SphereMeshCI.Name         = "Procedural Sphere";
    SphereMeshCI.Radius       = 0.65f;
    SphereMeshCI.Subdivisions = 32;
    SphereMeshCI.pMaterial    = pSphereMaterial;

    RefCntAutoPtr<IRadientMeshAsset> pSphereMesh;
    CheckRadientStatus(CreateRadientSphereMesh(m_pAssetManager, SphereMeshCI, &pSphereMesh),
                       "CreateRadientSphereMesh");

    RadientEntityID   SphereEntity = InvalidRadientEntityID;
    RadientEntityDesc SphereDesc{};
    SphereDesc.Name                 = "Procedural Sphere";
    SphereDesc.Transform.Position.x = 1.65f;
    CheckRadientStatus(m_pSceneWriter->CreateEntity(SphereDesc, SphereEntity),
                       "IRadientSceneWriter::CreateEntity(Sphere)");

    RadientMeshComponent SphereMesh{};
    SphereMesh.pMesh = pSphereMesh;
    CheckRadientStatus(m_pSceneWriter->SetMesh(SphereEntity, SphereMesh),
                       "IRadientSceneWriter::SetMesh(Sphere)");

    RadientMeshRendererComponent SphereRenderer{};
    CheckRadientStatus(m_pSceneWriter->SetMeshRenderer(SphereEntity, SphereRenderer),
                       "IRadientSceneWriter::SetMeshRenderer(Sphere)");

    RadientMaterialCreateInfo CubeMaterialCI{};
    CubeMaterialCI.Name            = "Colored Cube Material";
    CubeMaterialCI.BaseColorFactor = {1.f, 1.f, 1.f, 1.f};
    CubeMaterialCI.MetallicFactor  = 0.0f;
    CubeMaterialCI.RoughnessFactor = 0.45f;

    RefCntAutoPtr<IRadientMaterialAsset> pCubeMaterial;
    CheckRadientStatus(m_pAssetManager->CreateMaterial(CubeMaterialCI, &pCubeMaterial),
                       "IRadientAssetManager::CreateMaterial(Cube)");

    const RadientColorRGBA8 CubeFaceColors[] =
        {
            {255, 64, 64, 255},
            {64, 220, 100, 255},
            {80, 140, 255, 255},
            {255, 220, 64, 255},
            {220, 80, 255, 255},
            {64, 230, 230, 255},
        };

    RadientCubeMeshCreateInfo CubeMeshCI{};
    CubeMeshCI.Name        = "Colored Cube";
    CubeMeshCI.Size        = 1.1f;
    CubeMeshCI.pMaterial   = pCubeMaterial;
    CubeMeshCI.pFaceColors = CubeFaceColors;

    RefCntAutoPtr<IRadientMeshAsset> pCubeMesh;
    CheckRadientStatus(CreateRadientCubeMesh(m_pAssetManager, CubeMeshCI, &pCubeMesh),
                       "CreateRadientCubeMesh");

    RadientEntityID   CubeEntity = InvalidRadientEntityID;
    RadientEntityDesc CubeDesc{};
    CubeDesc.Name                 = "Colored Cube";
    CubeDesc.Transform.Position.x = -1.65f;
    CheckRadientStatus(m_pSceneWriter->CreateEntity(CubeDesc, CubeEntity),
                       "IRadientSceneWriter::CreateEntity(Cube)");

    RadientMeshComponent CubeMesh{};
    CubeMesh.pMesh = pCubeMesh;
    CheckRadientStatus(m_pSceneWriter->SetMesh(CubeEntity, CubeMesh),
                       "IRadientSceneWriter::SetMesh(Cube)");

    RadientMeshRendererComponent CubeRenderer{};
    CheckRadientStatus(m_pSceneWriter->SetMeshRenderer(CubeEntity, CubeRenderer),
                       "IRadientSceneWriter::SetMeshRenderer(Cube)");
#endif

#if 0
    RadientEntityID   KeyLightEntity = InvalidRadientEntityID;
    RadientEntityDesc KeyLightDesc{};
    KeyLightDesc.Name               = "Key Directional Light";
    KeyLightDesc.Transform.Rotation = MakeXRotation(-0.65f);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(KeyLightDesc, KeyLightEntity),
                       "IRadientSceneWriter::CreateEntity(KeyLight)");

    RadientLightComponent KeyLight{};
    KeyLight.Type      = RADIENT_LIGHT_TYPE_DIRECTIONAL;
    KeyLight.Color     = {1.f, 0.95f, 0.85f};
    KeyLight.Intensity = 2.5f;
    CheckRadientStatus(m_pSceneWriter->SetLight(KeyLightEntity, KeyLight),
                       "IRadientSceneWriter::SetLight(KeyLight)");

    RadientEntityID   FillDirectionalLightEntity = InvalidRadientEntityID;
    RadientEntityDesc FillDirectionalLightDesc{};
    FillDirectionalLightDesc.Name               = "Cool Fill Directional Light";
    FillDirectionalLightDesc.Transform.Rotation = MakeYRotation(-2.2f);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(FillDirectionalLightDesc, FillDirectionalLightEntity),
                       "IRadientSceneWriter::CreateEntity(FillDirectionalLight)");

    RadientLightComponent FillDirectionalLight{};
    FillDirectionalLight.Type      = RADIENT_LIGHT_TYPE_DIRECTIONAL;
    FillDirectionalLight.Color     = {0.45f, 0.6f, 1.f};
    FillDirectionalLight.Intensity = 0.8f;
    CheckRadientStatus(m_pSceneWriter->SetLight(FillDirectionalLightEntity, FillDirectionalLight),
                       "IRadientSceneWriter::SetLight(FillDirectionalLight)");

    RadientEntityID   RimDirectionalLightEntity = InvalidRadientEntityID;
    RadientEntityDesc RimDirectionalLightDesc{};
    RimDirectionalLightDesc.Name               = "Warm Rim Directional Light";
    RimDirectionalLightDesc.Transform.Rotation = MakeYRotation(2.4f);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(RimDirectionalLightDesc, RimDirectionalLightEntity),
                       "IRadientSceneWriter::CreateEntity(RimDirectionalLight)");

    RadientLightComponent RimDirectionalLight{};
    RimDirectionalLight.Type      = RADIENT_LIGHT_TYPE_DIRECTIONAL;
    RimDirectionalLight.Color     = {1.f, 0.45f, 0.25f};
    RimDirectionalLight.Intensity = 1.1f;
    CheckRadientStatus(m_pSceneWriter->SetLight(RimDirectionalLightEntity, RimDirectionalLight),
                       "IRadientSceneWriter::SetLight(RimDirectionalLight)");
#endif
    LoadGLTFModel("Box/BoxTextured.gltf");

    CheckRadientStatus(m_pSceneWriter->CommitChanges(), "IRadientSceneWriter::CommitChanges");
}

void Radient01_BasicScene::LoadGLTFModel(const Char* URI)
{
    if (URI == nullptr || *URI == '\0')
        return;

    RadientSceneLoadInfo LoadInfo{};
    LoadInfo.URI = URI;

    RefCntAutoPtr<IRadientAnimationRegistry> pAnimationRegistry;
    const RADIENT_STATUS                     RegistryStatus = m_pRadientEngine->CreateAnimationRegistry(
        m_pScene, pAnimationRegistry.GetAddressOfEmpty());
    CheckRadientStatus(RegistryStatus, "IRadientEngine::CreateAnimationRegistry");
    if (RADIENT_FAILED(RegistryStatus))
        return;

    RadientSceneInstantiateInfo InstantiateInfo{};
    InstantiateInfo.Name               = "Radient GLTF Model";
    InstantiateInfo.pAnimationRegistry = pAnimationRegistry;

    RefCntAutoPtr<IRadientSceneAsset> pModel;
    RadientEntityID                   Root         = InvalidRadientEntityID;
    const RADIENT_STATUS              ImportStatus = m_pSceneImporter->ImportScene(
        LoadInfo, InstantiateInfo, pModel.GetAddressOfEmpty(), Root);
    CheckRadientStatus(ImportStatus, "IRadientSceneImporter::ImportScene");
    if (RADIENT_FAILED(ImportStatus))
        return;

    if (m_BoxRoot != InvalidRadientEntityID)
        CheckRadientStatus(m_pSceneWriter->DestroyEntity(m_BoxRoot), "IRadientSceneWriter::DestroyEntity");

    m_pBoxModel          = pModel;
    m_pAnimationRegistry = pAnimationRegistry;
    m_BoxRoot            = Root;

    m_AnimationPlaybackBindings.clear();
    m_AnimationRegistryRevision    = m_pAnimationRegistry->GetState().Revision;
    m_SelectedAnimation            = 0;
    m_AnimationTime                = 0.f;
    m_AnimationPlaying             = false;
    m_AnimationEvaluationRequested = false;
    m_AnimationDiscoveryPending    = m_pBoxModel != nullptr && m_BoxRoot != InvalidRadientEntityID;
}

void Radient01_BasicScene::DiscoverSceneAnimations()
{
    m_AnimationPlaybackBindings.clear();

    if (m_pAnimationRegistry == nullptr || m_pBoxModel == nullptr)
        return;

    const RadientAnimationRegistryState& RegistryState = m_pAnimationRegistry->GetState();
    m_AnimationRegistryRevision                        = RegistryState.Revision;

    std::unordered_map<IRadientSkeletonAnimationAsset*, Uint32> RegistryEntryIndices;
    RegistryEntryIndices.reserve(RegistryState.EntryCount);
    for (Uint32 EntryIndex = 0; EntryIndex < RegistryState.EntryCount; ++EntryIndex)
    {
        IRadientSkeletonAnimationAsset* const pAnimation = RegistryState.pEntries[EntryIndex].pAnimation;
        if (pAnimation != nullptr)
            RegistryEntryIndices.emplace(pAnimation, EntryIndex);
    }

    const RadientSceneAssetDesc& SceneDesc = m_pBoxModel->GetDesc();
    m_AnimationPlaybackBindings.reserve(SceneDesc.AnimationCount);
    for (Uint32 AnimationIndex = 0; AnimationIndex < SceneDesc.AnimationCount; ++AnimationIndex)
    {
        const RadientSceneAnimationDesc& Animation = SceneDesc.pAnimations[AnimationIndex];

        AnimationPlaybackBinding Binding;
        Binding.SceneAnimationIndex = AnimationIndex;
        Binding.RegistryEntryIndices.reserve(Animation.SkeletonAnimationCount);
        for (Uint32 BindingIndex = 0; BindingIndex < Animation.SkeletonAnimationCount; ++BindingIndex)
        {
            const auto EntryIt = RegistryEntryIndices.find(Animation.pSkeletonAnimations[BindingIndex].pAnimation);
            if (EntryIt != RegistryEntryIndices.end())
                Binding.RegistryEntryIndices.push_back(EntryIt->second);
        }

        if (!Binding.RegistryEntryIndices.empty())
            m_AnimationPlaybackBindings.emplace_back(std::move(Binding));
    }

    if (!m_AnimationPlaybackBindings.empty())
    {
        m_SelectedAnimation            = 0;
        m_AnimationTime                = 0.f;
        m_AnimationPlaying             = true;
        m_AnimationEvaluationRequested = true;
    }
}

void Radient01_BasicScene::UpdateAnimationPlayback()
{
    if (m_pAnimationRegistry == nullptr || m_pBoxModel == nullptr)
        return;

    if (m_pAnimationRegistry->GetState().Revision != m_AnimationRegistryRevision)
        DiscoverSceneAnimations();

    const RadientSceneAssetDesc& SceneDesc = m_pBoxModel->GetDesc();
    if (m_SelectedAnimation >= m_AnimationPlaybackBindings.size())
        return;

    const AnimationPlaybackBinding&  Binding   = m_AnimationPlaybackBindings[m_SelectedAnimation];
    const RadientSceneAnimationDesc& Animation = SceneDesc.pAnimations[Binding.SceneAnimationIndex];
    if (m_AnimationPlaying)
    {
        if (Animation.Duration > 0.f)
        {
            m_AnimationTime += static_cast<Float32>(m_ElapsedTime);
            if (m_LoopAnimation)
            {
                m_AnimationTime = std::fmod(m_AnimationTime, Animation.Duration);
            }
            else if (m_AnimationTime >= Animation.Duration)
            {
                m_AnimationTime    = Animation.Duration;
                m_AnimationPlaying = false;
            }
        }
        else
        {
            m_AnimationTime    = 0.f;
            m_AnimationPlaying = false;
        }
        m_AnimationEvaluationRequested = true;
    }

    if (m_AnimationEvaluationRequested)
    {
        EvaluateSelectedAnimation();
        m_AnimationEvaluationRequested = false;
    }
}

void Radient01_BasicScene::EvaluateSelectedAnimation()
{
    if (m_pAnimationRegistry == nullptr || m_pBoxModel == nullptr ||
        m_SelectedAnimation >= m_AnimationPlaybackBindings.size())
        return;

    const RadientAnimationRegistryState& RegistryState = m_pAnimationRegistry->GetState();
    const AnimationPlaybackBinding&      Binding       = m_AnimationPlaybackBindings[m_SelectedAnimation];
    for (Uint32 EntryIndex : Binding.RegistryEntryIndices)
    {
        if (EntryIndex >= RegistryState.EntryCount)
            continue;

        const RadientAnimationRegistryEntry& Entry = RegistryState.pEntries[EntryIndex];
        if (Entry.pAnimation == nullptr)
            continue;

        for (Uint32 TargetIndex = 0; TargetIndex < Entry.TargetCount; ++TargetIndex)
        {
            IRadientSkeletonPose* const pPose = Entry.pTargets[TargetIndex].pPose;
            if (pPose == nullptr)
                continue;

            CheckRadientStatus(Entry.pAnimation->Evaluate(m_AnimationTime, pPose, True),
                               "IRadientSkeletonAnimationAsset::Evaluate");
        }
    }
}

void Radient01_BasicScene::UpdateAnimationControls()
{
    if (m_pBoxModel == nullptr)
        return;

    const RadientSceneAssetDesc& SceneDesc = m_pBoxModel->GetDesc();
    if (m_SelectedAnimation >= m_AnimationPlaybackBindings.size())
        return;

    if (!ImGui::CollapsingHeader("Animations", ImGuiTreeNodeFlags_DefaultOpen))
        return;

    const AnimationPlaybackBinding&  SelectedBinding   = m_AnimationPlaybackBindings[m_SelectedAnimation];
    const RadientSceneAnimationDesc& SelectedAnimation = SceneDesc.pAnimations[SelectedBinding.SceneAnimationIndex];
    const char* const                PreviewName       = SelectedAnimation.Name[0] != '\0' ? SelectedAnimation.Name : "Unnamed";
    if (ImGui::BeginCombo("Animation", PreviewName))
    {
        for (Uint32 AnimationIndex = 0; AnimationIndex < static_cast<Uint32>(m_AnimationPlaybackBindings.size()); ++AnimationIndex)
        {
            const AnimationPlaybackBinding&  Binding   = m_AnimationPlaybackBindings[AnimationIndex];
            const RadientSceneAnimationDesc& Animation = SceneDesc.pAnimations[Binding.SceneAnimationIndex];
            const bool                       Selected  = AnimationIndex == m_SelectedAnimation;
            const char* const                Name      = Animation.Name[0] != '\0' ? Animation.Name : "Unnamed";
            ImGui::PushID(static_cast<int>(AnimationIndex));
            if (ImGui::Selectable(Name, Selected))
            {
                m_SelectedAnimation            = AnimationIndex;
                m_AnimationTime                = 0.f;
                m_AnimationEvaluationRequested = true;
            }
            if (Selected)
                ImGui::SetItemDefaultFocus();
            ImGui::PopID();
        }
        ImGui::EndCombo();
    }

    ImGui::Checkbox("Playing", &m_AnimationPlaying);
    ImGui::SameLine();
    ImGui::Checkbox("Loop", &m_LoopAnimation);

    const Float32 Duration = SelectedAnimation.Duration;
    ImGui::BeginDisabled(Duration <= 0.f);
    if (ImGui::SliderFloat("Time", &m_AnimationTime, 0.f, std::max(Duration, 0.001f), "%.3f s"))
        m_AnimationEvaluationRequested = true;
    ImGui::EndDisabled();
}

void Radient01_BasicScene::CreateFrameRenderTarget()
{
    const SwapChainDesc& SCDesc = m_pSwapChain->GetDesc();

    RadientRenderTargetDesc TargetDesc{};
    TargetDesc.Name       = "Main swap chain target";
    TargetDesc.Size       = {SCDesc.Width, SCDesc.Height};
    TargetDesc.pSwapChain = m_pSwapChain;
    TargetDesc.pColorRTV  = m_pSwapChain->GetCurrentBackBufferRTV();
    TargetDesc.pDepthDSV  = m_pSwapChain->GetDepthBufferDSV();

    m_pRenderTarget.Release();
    CheckRadientStatus(m_pRenderer->CreateRenderTarget(TargetDesc, &m_pRenderTarget),
                       "IRadientRenderer::CreateRenderTarget");
    CheckRadientStatus(m_pView->SetRenderTarget(m_pRenderTarget), "IRadientView::SetRenderTarget");
}

} // namespace Diligent
