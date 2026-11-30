#include "../track_collision_d3d12.h"
#include <dxgi1_4.h>
#include <cassert>
#include <cstdio>
#pragma comment(lib, "dxgi.lib")

int main() {
    using Microsoft::WRL::ComPtr;
    ComPtr<IDXGIFactory4> factory;
    ComPtr<IDXGIAdapter> adapter;
    ComPtr<ID3D12Device> device;
    assert(SUCCEEDED(CreateDXGIFactory1(IID_PPV_ARGS(&factory))));
    assert(SUCCEEDED(factory->EnumWarpAdapter(IID_PPV_ARGS(&adapter))));
    assert(SUCCEEDED(D3D12CreateDevice(adapter.Get(), D3D_FEATURE_LEVEL_11_0, IID_PPV_ARGS(&device))));
    TrackCollision3D::ScenePipeline12 forward, reverse;
    assert(forward.Initialize(device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_D32_FLOAT, {1, 0}, false));
    assert(reverse.Initialize(device.Get(), DXGI_FORMAT_R8G8B8A8_UNORM, DXGI_FORMAT_D32_FLOAT, {4, 0}, true));
    std::vector<TrackCollision3D::Position> points(514, {900, 0, 0});
    points[512] = {-120, 0, 0};
    points[513] = {120, 0, 0};
    const auto batches = TrackCollision3D::BuildBatches(points.data(), points.size());
    assert(batches.size() == 2);
    assert(!batches[0].IsNearby({0, 0, 0}));
    assert(batches[1].IsNearby({0, 0, 0}));
    assert(batches[1].IsNearby({0, 100, 0}));
    assert(!batches[1].IsNearby({0, 101, 0}));
    std::puts("Nearby batch selection passed for distant, crossing, and vertical geometry.");
    std::puts("D3D12 line pipeline creation passed for normal and reverse depth.");
}
