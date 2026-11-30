#include "track_collision_3d.h"
#include "track_collision_shader.h"
#include <d3dcompiler.h>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <fstream>
#include <utility>

#pragma comment(lib, "d3dcompiler.lib")

namespace TrackCollision3D {
using Microsoft::WRL::ComPtr;
namespace {
struct DrawConstants {
    float worldToClip[16];
    Position player;
    float radiusSquared;
};
}

bool LoadEdges(const std::filesystem::path& file, std::vector<Position>& positions) {
    static_assert(sizeof(Position) == 3 * sizeof(float));
    constexpr uint32_t maxEdges = 2'000'000;
    std::ifstream input(file, std::ios::binary | std::ios::ate);
    if (!input) return false;
    const auto bytes = input.tellg();
    input.seekg(0);
    char signature[4];
    uint32_t count = 0;
    if (!input.read(signature, sizeof signature) ||
        std::memcmp(signature, "TLC1", sizeof signature) != 0 ||
        !input.read(reinterpret_cast<char*>(&count), sizeof count) ||
        count == 0 || count > maxEdges)
        return false;

    const size_t vertexCount = size_t{count} * 2;
    const auto payload = static_cast<std::streamsize>(vertexCount * sizeof(Position));
    if (bytes != static_cast<std::streamoff>(sizeof signature + sizeof count) + payload)
        return false;

    std::vector<Position> loaded(vertexCount);
    if (!input.read(reinterpret_cast<char*>(loaded.data()), payload)) return false;
    for (const Position& point : loaded)
        if (!std::isfinite(point.x) || !std::isfinite(point.y) || !std::isfinite(point.z))
            return false;
    positions.swap(loaded);
    return true;
}

bool Renderer::Initialize(ID3D11Device* device, bool reverseDepth) {
    if (!device || deferred) return false;
    Renderer next;
    ComPtr<ID3DBlob> vs, ps;
    if (FAILED(D3DCompile(collisionShader, sizeof collisionShader - 1, nullptr, nullptr, nullptr,
                          "vs", "vs_5_0", 0, 0, &vs, nullptr)) ||
        FAILED(D3DCompile(collisionShader, sizeof collisionShader - 1, nullptr, nullptr, nullptr,
                          "ps", "ps_5_0", 0, 0, &ps, nullptr)) ||
        FAILED(device->CreateDeferredContext(0, &next.deferred)) ||
        FAILED(device->CreateVertexShader(vs->GetBufferPointer(), vs->GetBufferSize(), nullptr, &next.vertexShader)) ||
        FAILED(device->CreatePixelShader(ps->GetBufferPointer(), ps->GetBufferSize(), nullptr, &next.pixelShader)))
        return false;
    const D3D11_INPUT_ELEMENT_DESC element = {
        "POSITION", 0, DXGI_FORMAT_R32G32B32_FLOAT, 0, 0, D3D11_INPUT_PER_VERTEX_DATA, 0};
    D3D11_BUFFER_DESC constantDesc{};
    constantDesc.ByteWidth = sizeof(DrawConstants);
    constantDesc.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
    D3D11_DEPTH_STENCIL_DESC depthDesc{};
    depthDesc.DepthEnable = TRUE;
    depthDesc.DepthWriteMask = D3D11_DEPTH_WRITE_MASK_ZERO;
    depthDesc.DepthFunc = reverseDepth ? D3D11_COMPARISON_GREATER_EQUAL : D3D11_COMPARISON_LESS_EQUAL;
    D3D11_RASTERIZER_DESC rasterDesc{};
    rasterDesc.FillMode = D3D11_FILL_SOLID;
    rasterDesc.CullMode = D3D11_CULL_NONE;
    rasterDesc.DepthClipEnable = TRUE;
    if (FAILED(device->CreateInputLayout(&element, 1, vs->GetBufferPointer(), vs->GetBufferSize(), &next.layout)) ||
        FAILED(device->CreateBuffer(&constantDesc, nullptr, &next.constants)) ||
        FAILED(device->CreateDepthStencilState(&depthDesc, &next.depth)) ||
        FAILED(device->CreateRasterizerState(&rasterDesc, &next.rasterizer)))
        return false;
    *this = std::move(next);
    return true;
}

bool Renderer::Upload(ID3D11Device* device, const Position* positions, size_t count) {
    if (!deferred || !device || !positions || !count || count % 2 || count > 4'000'000) return false;
    for (size_t i = 0; i < count; ++i)
        if (!std::isfinite(positions[i].x) || !std::isfinite(positions[i].y) ||
            !std::isfinite(positions[i].z)) return false;
    D3D11_BUFFER_DESC desc{};
    desc.ByteWidth = static_cast<UINT>(count * sizeof(Position));
    desc.Usage = D3D11_USAGE_IMMUTABLE;
    desc.BindFlags = D3D11_BIND_VERTEX_BUFFER;
    D3D11_SUBRESOURCE_DATA data{};
    data.pSysMem = positions;
    ComPtr<ID3D11Buffer> newVertices;
    if (FAILED(device->CreateBuffer(&desc, &data, &newVertices))) return false;
    auto newBatches = BuildBatches(positions, count);
    vertices = std::move(newVertices);
    batches = std::move(newBatches);
    return true;
}

bool Renderer::Draw(ID3D11DeviceContext* immediate, ID3D11RenderTargetView* target,
                    ID3D11DepthStencilView* sceneDepth, const D3D11_VIEWPORT& viewport,
                    const float (&worldToClip)[16], Position player) {
    if (!deferred || !vertices || !immediate || !target || !sceneDepth ||
        immediate->GetType() != D3D11_DEVICE_CONTEXT_IMMEDIATE) return false;
    for (float value : worldToClip)
        if (!std::isfinite(value)) return false;
    if (!std::isfinite(player.x) || !std::isfinite(player.y) || !std::isfinite(player.z))
        return false;
    DrawConstants draw{};
    std::memcpy(draw.worldToClip, worldToClip, sizeof worldToClip);
    draw.player = player;
    draw.radiusSquared = TrackCollision3D::radiusSquared;
    deferred->UpdateSubresource(constants.Get(), 0, nullptr, &draw, 0, 0);
    auto vertex = vertices.Get();
    auto constant = constants.Get();
    const UINT stride = sizeof(Position), offset = 0;
    deferred->IASetInputLayout(layout.Get());
    deferred->IASetVertexBuffers(0, 1, &vertex, &stride, &offset);
    deferred->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_LINELIST);
    deferred->VSSetShader(vertexShader.Get(), nullptr, 0);
    deferred->VSSetConstantBuffers(0, 1, &constant);
    deferred->PSSetShader(pixelShader.Get(), nullptr, 0);
    deferred->PSSetConstantBuffers(0, 1, &constant);
    deferred->RSSetState(rasterizer.Get());
    deferred->RSSetViewports(1, &viewport);
    deferred->OMSetRenderTargets(1, &target, sceneDepth);
    deferred->OMSetDepthStencilState(depth.Get(), 0);
    for (const Batch& batch : batches) {
        if (batch.IsNearby(player))
            deferred->Draw(batch.count, batch.first);
    }
    ComPtr<ID3D11CommandList> commands;
    if (FAILED(deferred->FinishCommandList(FALSE, &commands))) return false;
    immediate->ExecuteCommandList(commands.Get(), TRUE);
    return true;
}
}
