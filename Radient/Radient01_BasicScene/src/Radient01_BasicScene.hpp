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

#pragma once

#include "SampleBase.hpp"
#include "TrackballCamera.hpp"
#include "Radient.h"

#include <vector>

namespace Diligent
{

class Radient01_BasicScene final : public SampleBase
{
public:
    ~Radient01_BasicScene();

    virtual void Initialize(const SampleInitInfo& InitInfo) override final;

    virtual void Render() override final;
    virtual void Update(double CurrTime, double ElapsedTime, bool DoUpdateUI) override final;
    virtual void UpdateUI() override final;

    virtual void ReleaseSwapChainBuffers() override final;

    virtual const Char* GetSampleName() const override final { return "Radient Tutorial 01: Basic Scene"; }

private:
    struct AnimationPlaybackBinding
    {
        Uint32              SceneAnimationIndex = 0;
        std::vector<Uint32> RegistryEntryIndices;
    };

    void CreateRadientObjects();
    void LoadScene();
    void LoadGLTFModel(const Char* URI);
    void UpdateRadient();
    void DiscoverSceneAnimations();
    void UpdateAnimationPlayback();
    void EvaluateSelectedAnimation();
    void UpdateAnimationControls();
    void CreateFrameRenderTarget();

    RefCntAutoPtr<IRadientEngine>            m_pRadientEngine;
    RefCntAutoPtr<IRadientScene>             m_pScene;
    RefCntAutoPtr<IRadientSceneWriter>       m_pSceneWriter;
    RefCntAutoPtr<IRadientSceneImporter>     m_pSceneImporter;
    RefCntAutoPtr<IRadientAnimationRegistry> m_pAnimationRegistry;
    RefCntAutoPtr<IRadientAssetManager>      m_pAssetManager;
    RefCntAutoPtr<IRadientRenderer>          m_pRenderer;
    RefCntAutoPtr<IRadientRenderTarget>      m_pRenderTarget;
    RefCntAutoPtr<IRadientView>              m_pView;

    RadientEntityID                   m_CameraEntity = InvalidRadientEntityID;
    RadientEntityID                   m_BoxRoot      = InvalidRadientEntityID;
    RefCntAutoPtr<IRadientSceneAsset> m_pBoxModel;

    std::vector<AnimationPlaybackBinding> m_AnimationPlaybackBindings;
    RadientRevision                       m_AnimationRegistryRevision    = 0;
    Uint32                                m_SelectedAnimation            = 0;
    Float32                               m_AnimationTime                = 0.f;
    bool                                  m_AnimationPlaying             = false;
    bool                                  m_LoopAnimation                = true;
    bool                                  m_AnimationEvaluationRequested = false;
    bool                                  m_AnimationDiscoveryPending    = false;

    TrackballCamera<float> m_CameraController;

    double m_CurrTime    = 0.0;
    double m_ElapsedTime = 0.0;
};

} // namespace Diligent
