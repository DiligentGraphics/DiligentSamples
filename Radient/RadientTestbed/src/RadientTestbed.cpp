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

#include "RadientTestbed.hpp"

#include "Errors.hpp"
#include "Timer.hpp"
#include "imgui.h"

namespace Diligent
{

namespace
{

void UpdateSmoothedTime(double LastTimeMs, double& SmoothedTimeMs)
{
    static constexpr double SmoothFactor = 0.01;
    SmoothedTimeMs                       = SmoothedTimeMs <= 0.0 ?
                              LastTimeMs :
                              SmoothedTimeMs * (1.0 - SmoothFactor) + LastTimeMs * SmoothFactor;
}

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

} // namespace

SampleBase* CreateSample()
{
    return new RadientTestbed();
}

RadientTestbed::~RadientTestbed()
{
    if (m_pAssetManager != nullptr)
        CheckRadientStatus(m_pAssetManager->Stop(m_pImmediateContext), "IRadientAssetManager::Stop");
}

void RadientTestbed::ModifyEngineInitInfo(const ModifyEngineInitInfoAttribs& Attribs)
{
    SampleBase::ModifyEngineInitInfo(Attribs);

#if VULKAN_SUPPORTED
    if (Attribs.DeviceType == RENDER_DEVICE_TYPE_VULKAN)
    {
        EngineVkCreateInfo& EngineVkCI = static_cast<EngineVkCreateInfo&>(Attribs.EngineCI);
        EngineVkCI.DynamicHeapSize     = 128 << 20;
        EngineVkCI.DynamicHeapPageSize = 2 << 20;
    }
#endif
#if WEBGPU_SUPPORTED
    if (Attribs.DeviceType == RENDER_DEVICE_TYPE_WEBGPU)
    {
        EngineWebGPUCreateInfo& EngineWgpuCI = static_cast<EngineWebGPUCreateInfo&>(Attribs.EngineCI);
        EngineWgpuCI.DynamicHeapSize         = 64 << 20;
        EngineWgpuCI.DynamicHeapPageSize     = 2 << 20;
    }
#endif
}

void RadientTestbed::Initialize(const SampleInitInfo& InitInfo)
{
    SampleBase::Initialize(InitInfo);

    CreateRadientObjects();
    CreateTestScenes();
    LoadScene();
}

void RadientTestbed::Render()
{
    const float ClearColor[] = {0.08f, 0.09f, 0.10f, 1.0f};

    ITextureView* pRTV = m_pSwapChain->GetCurrentBackBufferRTV();
    ITextureView* pDSV = m_pSwapChain->GetDepthBufferDSV();
    m_pImmediateContext->ClearRenderTarget(pRTV, ClearColor, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);
    m_pImmediateContext->ClearDepthStencil(pDSV, CLEAR_DEPTH_FLAG, 1.f, 0, RESOURCE_STATE_TRANSITION_MODE_TRANSITION);

    CreateFrameRenderTarget();

    RadientFrameAttribs FrameAttribs{};
    FrameAttribs.pDeviceContext = m_pImmediateContext;
    FrameAttribs.Time           = m_CurrTime;
    FrameAttribs.DeltaTime      = m_ElapsedTime;

    RadientRenderAttribs RenderAttribs{};
    RenderAttribs.pView = m_pView;

    Timer RenderTimer;
    CheckRadientStatus(m_pRenderer->BeginFrame(FrameAttribs), "IRadientRenderer::BeginFrame");
    const RADIENT_STATUS RenderStatus   = m_pRenderer->Render(RenderAttribs);
    const RADIENT_STATUS EndFrameStatus = m_pRenderer->EndFrame();
    CheckRadientStatus(RenderStatus, "IRadientRenderer::Render");
    CheckRadientStatus(EndFrameStatus, "IRadientRenderer::EndFrame");
    m_LastRenderTimeMs = RenderTimer.GetElapsedTime() * 1000.0;
    UpdateSmoothedTime(m_LastRenderTimeMs, m_SmoothRenderTimeMs);
}

void RadientTestbed::Update(double CurrTime, double ElapsedTime, bool DoUpdateUI)
{
    SampleBase::Update(CurrTime, ElapsedTime, DoUpdateUI);

    m_CurrTime    = CurrTime;
    m_ElapsedTime = ElapsedTime;

    UpdateRadient();
}

void RadientTestbed::UpdateUI()
{
    ImGui::SetNextWindowPos(ImVec2{10, 10}, ImGuiCond_FirstUseEver);
    if (ImGui::Begin("Radient Testbed", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
    {
        int SelectedScene = m_SelectedSceneIndex;
        if (ImGui::Combo("Scene", &SelectedScene, m_TestSceneNames.data(), static_cast<int>(m_TestSceneNames.size())) &&
            SelectedScene != m_SelectedSceneIndex)
        {
            m_SelectedSceneIndex = SelectedScene;
            m_RebuildScene       = true;
        }

        if (IRadientTestScene* pScene = GetSelectedScene())
            pScene->DrawSettingsUI(m_RebuildScene);

        ImGui::Separator();
        ImGui::Text("Diligent update state: %.3f ms (%.3f ms avg)", m_LastDiligentUpdateTimeMs, m_SmoothDiligentUpdateTimeMs);
        ImGui::Text("Render: %.3f ms (%.3f ms avg)", m_LastRenderTimeMs, m_SmoothRenderTimeMs);
    }
    ImGui::End();
}

void RadientTestbed::UpdateRadient()
{
    Timer UpdateTimer;

    CheckRadientStatus(m_pSceneImporter->ProcessPendingImports(),
                       "IRadientSceneImporter::ProcessPendingImports");

    if (m_RebuildScene)
    {
        BuildSelectedScene();
        m_RebuildScene = false;
    }

    if (m_CameraEntity != InvalidRadientEntityID)
    {
        m_CameraController.Update(m_InputController);
        CheckRadientStatus(m_pSceneWriter->SetLocalTransform(m_CameraEntity, MakeCameraTransform(m_CameraController)),
                           "IRadientSceneWriter::SetLocalTransform(Camera)");
    }

    if (IRadientTestScene* pScene = GetActiveScene())
        pScene->Update(GetTestSceneContext());

    CheckRadientStatus(m_pSceneWriter->CommitChanges(), "IRadientSceneWriter::CommitChanges");

    m_LastDiligentUpdateTimeMs = UpdateTimer.GetElapsedTime() * 1000.0;
    UpdateSmoothedTime(m_LastDiligentUpdateTimeMs, m_SmoothDiligentUpdateTimeMs);
}

void RadientTestbed::ReleaseSwapChainBuffers()
{
    if (m_pView != nullptr)
        CheckRadientStatus(m_pView->SetRenderTarget(nullptr), "IRadientView::SetRenderTarget");

    m_pRenderTarget.Release();
}

void RadientTestbed::CreateRadientObjects()
{
    RadientEngineCreateInfo EngineCI{};
    EngineCI.Backend.Desc.Name         = "Radient testbed backend";
    EngineCI.Backend.Desc.Type         = RADIENT_BACKEND_TYPE_LOCAL;
    EngineCI.Backend.pDevice           = m_pDevice;
    EngineCI.Backend.pImmediateContext = m_pImmediateContext;
    EngineCI.Backend.pSwapChain        = m_pSwapChain;
    EngineCI.Assets.Desc.Name          = "Radient testbed assets";

    CheckRadientStatus(CreateRadientEngine(EngineCI, &m_pRadientEngine), "CreateRadientEngine");

    RadientSceneCreateInfo SceneCI{};
    SceneCI.Desc.Name = "Radient testbed scene";
    CheckRadientStatus(m_pRadientEngine->CreateScene(SceneCI, &m_pScene), "IRadientEngine::CreateScene");
    CheckRadientStatus(m_pRadientEngine->CreateSceneWriter(m_pScene, &m_pSceneWriter),
                       "IRadientEngine::CreateSceneWriter");
    CheckRadientStatus(m_pRadientEngine->CreateSceneImporter(m_pSceneWriter, &m_pSceneImporter),
                       "IRadientEngine::CreateSceneImporter");
    CheckRadientStatus(m_pRadientEngine->GetAssetManager(&m_pAssetManager),
                       "IRadientEngine::GetAssetManager");

    RadientRendererDesc RendererDesc{};
    RendererDesc.Name = "Radient testbed renderer";
    CheckRadientStatus(m_pRadientEngine->CreateRenderer(RendererDesc, &m_pRenderer), "IRadientEngine::CreateRenderer");

    RadientViewDesc ViewDesc{};
    ViewDesc.Name   = "Radient testbed view";
    ViewDesc.pScene = m_pScene;
    CheckRadientStatus(m_pRenderer->CreateView(ViewDesc, &m_pView), "IRadientRenderer::CreateView");
}

void RadientTestbed::LoadScene()
{
    m_CameraController.SetDistRange(1.f, 500.f);
    m_CameraController.SetDefaultDistance(45.f);
    m_CameraController.SetRotationSpeed(0.005f);
    m_CameraController.SetZoomSpeed(1.0f);
    m_CameraController.ResetDefaults();

    RadientEntityDesc CameraDesc{};
    CameraDesc.Name      = "Main Camera";
    CameraDesc.Transform = MakeCameraTransform(m_CameraController);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(CameraDesc, m_CameraEntity),
                       "IRadientSceneWriter::CreateEntity(Camera)");

    RadientCameraComponent Camera{};
    Camera.FocalLength   = 50.f;
    Camera.ClippingRange = {0.1f, 1000.f};
    CheckRadientStatus(m_pSceneWriter->SetCamera(m_CameraEntity, Camera), "IRadientSceneWriter::SetCamera");
    CheckRadientStatus(m_pView->SetCamera(m_CameraEntity), "IRadientView::SetCamera");

    RadientEnvironmentDesc Environment{};
    Environment.Color     = {1.f, 1.f, 1.f};
    Environment.Intensity = 0.25f;
    CheckRadientStatus(m_pView->SetEnvironment(Environment), "IRadientView::SetEnvironment");

    RadientSkyboxDesc Skybox{};
    Skybox.Source = RADIENT_SKYBOX_SOURCE_NONE;
    CheckRadientStatus(m_pView->SetSkybox(Skybox), "IRadientView::SetSkybox");

    RadientEntityID   KeyLightEntity = InvalidRadientEntityID;
    RadientEntityDesc KeyLightDesc{};
    KeyLightDesc.Name               = "Key Directional Light";
    KeyLightDesc.Transform.Rotation = MakeXRotation(-0.65f);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(KeyLightDesc, KeyLightEntity),
                       "IRadientSceneWriter::CreateEntity(KeyLight)");

    RadientLightComponent KeyLight{};
    KeyLight.Type      = RADIENT_LIGHT_TYPE_DIRECTIONAL;
    KeyLight.Color     = {1.f, 0.95f, 0.85f};
    KeyLight.Intensity = 3.0f;
    CheckRadientStatus(m_pSceneWriter->SetLight(KeyLightEntity, KeyLight),
                       "IRadientSceneWriter::SetLight(KeyLight)");

    RadientEntityID   FillLightEntity = InvalidRadientEntityID;
    RadientEntityDesc FillLightDesc{};
    FillLightDesc.Name               = "Fill Directional Light";
    FillLightDesc.Transform.Rotation = MakeYRotation(-2.2f);
    CheckRadientStatus(m_pSceneWriter->CreateEntity(FillLightDesc, FillLightEntity),
                       "IRadientSceneWriter::CreateEntity(FillLight)");

    RadientLightComponent FillLight{};
    FillLight.Type      = RADIENT_LIGHT_TYPE_DIRECTIONAL;
    FillLight.Color     = {0.4f, 0.55f, 1.f};
    FillLight.Intensity = 1.2f;
    CheckRadientStatus(m_pSceneWriter->SetLight(FillLightEntity, FillLight),
                       "IRadientSceneWriter::SetLight(FillLight)");

    BuildSelectedScene();

    CheckRadientStatus(m_pSceneWriter->CommitChanges(), "IRadientSceneWriter::CommitChanges");
}

void RadientTestbed::CreateTestScenes()
{
    m_TestScenes.clear();
    m_TestSceneNames.clear();

    m_TestScenes.emplace_back(CreateHierarchyCubesScene());

    for (const std::unique_ptr<IRadientTestScene>& pScene : m_TestScenes)
        m_TestSceneNames.push_back(pScene->GetName());
}

void RadientTestbed::ClearActiveTestScene()
{
    if (IRadientTestScene* pScene = GetActiveScene())
        pScene->Clear(m_pSceneWriter.RawPtr());

    m_ActiveSceneIndex = -1;
}

void RadientTestbed::BuildSelectedScene()
{
    ClearActiveTestScene();

    if (IRadientTestScene* pScene = GetSelectedScene())
    {
        pScene->Build(GetTestSceneContext());
        m_ActiveSceneIndex = m_SelectedSceneIndex;
    }
}

IRadientTestScene* RadientTestbed::GetSelectedScene()
{
    if (m_SelectedSceneIndex < 0 ||
        static_cast<size_t>(m_SelectedSceneIndex) >= m_TestScenes.size())
    {
        return nullptr;
    }

    return m_TestScenes[static_cast<size_t>(m_SelectedSceneIndex)].get();
}

IRadientTestScene* RadientTestbed::GetActiveScene()
{
    if (m_ActiveSceneIndex < 0 ||
        static_cast<size_t>(m_ActiveSceneIndex) >= m_TestScenes.size())
    {
        return nullptr;
    }

    return m_TestScenes[static_cast<size_t>(m_ActiveSceneIndex)].get();
}

RadientTestSceneContext RadientTestbed::GetTestSceneContext() const
{
    RadientTestSceneContext Context{};
    Context.pSceneWriter  = m_pSceneWriter.RawPtr();
    Context.pAssetManager = m_pAssetManager.RawPtr();
    Context.Time          = m_CurrTime;
    return Context;
}

void RadientTestbed::CreateFrameRenderTarget()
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
