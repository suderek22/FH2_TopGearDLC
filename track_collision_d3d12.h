#pragma once
#include "track_collision_3d.h"
#include <d3d12.h>

namespace TrackCollision3D {

// The scene pass owns target transitions, viewport, scissor, and command submission.
class ScenePipeline12 {
    Microsoft::WRL::ComPtr<ID3D12RootSignature> root;
    Microsoft::WRL::ComPtr<ID3D12PipelineState> pipeline;
public:
    bool Initialize(ID3D12Device* device, DXGI_FORMAT color, DXGI_FORMAT depth,
                    DXGI_SAMPLE_DESC samples, bool reverseDepth);
    bool Record(ID3D12GraphicsCommandList* list, D3D12_VERTEX_BUFFER_VIEW vertices,
                const std::vector<Batch>& batches, const float (&worldToClip)[16], Position player) const;
};
}
