#pragma once
#include <d3d11.h>
#include <wrl/client.h>
#include <cstddef>
#include <filesystem>
#include <vector>
#include <algorithm>

namespace TrackCollision3D {
struct Position { float x, y, z; };

// Read world-space line pairs exported from a track's static physics chunks.
bool LoadEdges(const std::filesystem::path& file, std::vector<Position>& positions);

inline constexpr float radiusSquared = 100.0f * 100.0f;
struct Batch {
    Position minimum, maximum;
    UINT first, count;

    bool IsNearby(Position player) const {
        const float dx = player.x - std::clamp(player.x, minimum.x, maximum.x);
        const float dy = player.y - std::clamp(player.y, minimum.y, maximum.y);
        const float dz = player.z - std::clamp(player.z, minimum.z, maximum.z);
        return dx * dx + dy * dy + dz * dz <= radiusSquared;

    }
};

inline std::vector<Batch> BuildBatches(const Position* positions, size_t count) {
    // Exported edges follow physics chunk order. Cull contiguous batches before drawing.
    constexpr UINT batchSize = 512;
    std::vector<Batch> newBatches;
    newBatches.reserve((count + batchSize - 1) / batchSize);
    for (UINT first = 0; first < count; first += batchSize) {
        const UINT length = (std::min)(batchSize, static_cast<UINT>(count) - first);
        Batch batch{positions[first], positions[first], first, length};
        for (UINT i = first + 1; i < first + length; ++i) {
            const auto& point = positions[i];
            batch.minimum = {(std::min)(batch.minimum.x, point.x), (std::min)(batch.minimum.y, point.y),
                             (std::min)(batch.minimum.z, point.z)};
            batch.maximum = {(std::max)(batch.maximum.x, point.x), (std::max)(batch.maximum.y, point.y),
                             (std::max)(batch.maximum.z, point.z)};
        }
        newBatches.push_back(batch);
    }
    return newBatches;
}

// Draw into a caller-selected scene target while retaining the game's state.
class Renderer {
    Microsoft::WRL::ComPtr<ID3D11DeviceContext> deferred;
    Microsoft::WRL::ComPtr<ID3D11VertexShader> vertexShader;
    Microsoft::WRL::ComPtr<ID3D11PixelShader> pixelShader;
    Microsoft::WRL::ComPtr<ID3D11InputLayout> layout;
    Microsoft::WRL::ComPtr<ID3D11Buffer> vertices, constants;
    Microsoft::WRL::ComPtr<ID3D11DepthStencilState> depth;
    Microsoft::WRL::ComPtr<ID3D11RasterizerState> rasterizer;
    std::vector<Batch> batches;
public:
    bool Initialize(ID3D11Device* device, bool reverseDepth);
    bool Upload(ID3D11Device* device, const Position* positions, size_t count);
    bool Draw(ID3D11DeviceContext* immediate, ID3D11RenderTargetView* target,
              ID3D11DepthStencilView* sceneDepth, const D3D11_VIEWPORT& viewport,
              const float (&worldToClip)[16], Position player);
};
}
