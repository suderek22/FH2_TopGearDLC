#include "track_collision_d3d12.h"
#include "track_collision_shader.h"
#include <d3dcompiler.h>
#include <cmath>
#include <utility>

#pragma comment(lib, "d3d12.lib")
#pragma comment(lib, "d3dcompiler.lib")

namespace TrackCollision3D {
using Microsoft::WRL::ComPtr;

bool ScenePipeline12::Initialize(ID3D12Device* device, DXGI_FORMAT color, DXGI_FORMAT depth,
                                 DXGI_SAMPLE_DESC samples, bool reverseDepth) {
    if (!device || color == DXGI_FORMAT_UNKNOWN || depth == DXGI_FORMAT_UNKNOWN || !samples.Count)
        return false;
    D3D12_ROOT_PARAMETER camera{};
    camera.ParameterType = D3D12_ROOT_PARAMETER_TYPE_32BIT_CONSTANTS;
    camera.Constants.Num32BitValues = 20;
    camera.ShaderVisibility = D3D12_SHADER_VISIBILITY_ALL;
    D3D12_ROOT_SIGNATURE_DESC signature{};
    signature.NumParameters = 1;
    signature.pParameters = &camera;
    signature.Flags = D3D12_ROOT_SIGNATURE_FLAG_ALLOW_INPUT_ASSEMBLER_INPUT_LAYOUT;
    ScenePipeline12 next;
    ComPtr<ID3DBlob> serialized, vs, ps;
    if (FAILED(D3D12SerializeRootSignature(&signature, D3D_ROOT_SIGNATURE_VERSION_1, &serialized, nullptr)) ||
        FAILED(device->CreateRootSignature(0, serialized->GetBufferPointer(), serialized->GetBufferSize(),
                                           IID_PPV_ARGS(&next.root))) ||
        FAILED(D3DCompile(collisionShader, sizeof collisionShader - 1, nullptr, nullptr, nullptr,
                          "vs", "vs_5_0", 0, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(collisionShader, sizeof collisionShader - 1, nullptr, nullptr, nullptr,
                          "ps", "ps_5_0", 0, 0, &ps, nullptr)))
        return false;

    const D3D12_INPUT_ELEMENT_DESC element{
        "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D12_INPUT_CLASSIFICATION_PER_VERTEX_DATA, 0};
    D3D12_GRAPHICS_PIPELINE_STATE_DESC desc{};
    desc.pRootSignature = next.root.Get();
    desc.InputLayout = {&element, 1};
    desc.VS = {vs->GetBufferPointer(), vs->GetBufferSize()};
    desc.PS = {ps->GetBufferPointer(), ps->GetBufferSize()};
    desc.PrimitiveTopologyType = D3D12_PRIMITIVE_TOPOLOGY_TYPE_LINE;
    desc.SampleMask = UINT_MAX;
    desc.SampleDesc = samples;
    desc.NumRenderTargets = 1;
    desc.RTVFormats[0] = color;
    desc.DSVFormat = depth;
    desc.BlendState.RenderTarget[0].RenderTargetWriteMask = D3D12_COLOR_WRITE_ENABLE_ALL;
    desc.RasterizerState.FillMode = D3D12_FILL_MODE_SOLID;
    desc.RasterizerState.CullMode = D3D12_CULL_MODE_NONE;
    desc.RasterizerState.DepthClipEnable = TRUE;
    desc.RasterizerState.MultisampleEnable = samples.Count > 1;
    desc.DepthStencilState.DepthEnable = TRUE;
    desc.DepthStencilState.DepthWriteMask = D3D12_DEPTH_WRITE_MASK_ZERO;
    desc.DepthStencilState.DepthFunc = reverseDepth ? D3D12_COMPARISON_FUNC_GREATER_EQUAL
                                                   : D3D12_COMPARISON_FUNC_LESS_EQUAL;
    if (FAILED(device->CreateGraphicsPipelineState(&desc, IID_PPV_ARGS(&next.pipeline))))
        return false;
    *this = std::move(next);
    return true;
}

bool ScenePipeline12::Record(ID3D12GraphicsCommandList* list, D3D12_VERTEX_BUFFER_VIEW vertices,
                             const std::vector<Batch>& batches, const float (&worldToClip)[16], Position player) const {
    if (!pipeline || !list || !vertices.BufferLocation || vertices.StrideInBytes != sizeof(Position))
        return false;
    for (float value : worldToClip)
        if (!std::isfinite(value)) return false;
    if (!std::isfinite(player.x) || !std::isfinite(player.y) || !std::isfinite(player.z))
        return false;
    const UINT vertexCount = vertices.SizeInBytes / sizeof(Position);
    for (const Batch& batch : batches)
        if (!batch.count || batch.count % 2 || batch.first % 2 ||
            static_cast<UINT64>(batch.first) + batch.count > vertexCount)
            return false;

    const float radiusConstants[] = {player.x, player.y, player.z, radiusSquared};
    list->SetGraphicsRootSignature(root.Get());
    list->SetPipelineState(pipeline.Get());
    list->SetGraphicsRoot32BitConstants(0, 16, worldToClip, 0);
    list->SetGraphicsRoot32BitConstants(0, 4, radiusConstants, 16);
    list->IASetPrimitiveTopology(D3D_PRIMITIVE_TOPOLOGY_LINELIST);
    list->IASetVertexBuffers(0, 1, &vertices);
    for (const Batch& batch : batches)
        if (batch.IsNearby(player))
            list->DrawInstanced(batch.count, 1, batch.first, 0);
    return true;
}
}
