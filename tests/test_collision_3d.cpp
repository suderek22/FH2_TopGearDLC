#include "../track_collision_3d.h"
#include <cassert>
#include <cstdio>
#include <initializer_list>

#pragma comment(lib, "d3d11.lib")

int wmain(int argc, wchar_t** argv) {
    for (int index = 1; index < argc; ++index) {
        std::vector<TrackCollision3D::Position> positions;
        assert(TrackCollision3D::LoadEdges(argv[index], positions));
        std::printf("Loaded %zu static collision edges.\n", positions.size() / 2);
    }
    using Microsoft::WRL::ComPtr;
    ComPtr<ID3D11Device> device;
    ComPtr<ID3D11DeviceContext> context;
    assert(SUCCEEDED(D3D11CreateDevice(nullptr, D3D_DRIVER_TYPE_WARP, nullptr, 0, nullptr, 0,
        D3D11_SDK_VERSION, &device, nullptr, &context)));
    D3D11_TEXTURE2D_DESC desc{};
    desc.Width = desc.Height = 64;
    desc.MipLevels = desc.ArraySize = desc.SampleDesc.Count = 1;
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = D3D11_BIND_RENDER_TARGET;
    ComPtr<ID3D11Texture2D> color, depth, readback;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &color)));
    desc.Format = DXGI_FORMAT_D32_FLOAT;
    desc.BindFlags = D3D11_BIND_DEPTH_STENCIL;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &depth)));
    desc.Format = DXGI_FORMAT_R8G8B8A8_UNORM;
    desc.BindFlags = 0;
    desc.Usage = D3D11_USAGE_STAGING;
    desc.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
    assert(SUCCEEDED(device->CreateTexture2D(&desc, nullptr, &readback)));
    ComPtr<ID3D11RenderTargetView> rtv;
    ComPtr<ID3D11DepthStencilView> dsv;
    assert(SUCCEEDED(device->CreateRenderTargetView(color.Get(), nullptr, &rtv)));
    assert(SUCCEEDED(device->CreateDepthStencilView(depth.Get(), nullptr, &dsv)));
    const float transform[16] = {1,0,0,0, 0,1,0,0, 0,0,1,0, 0.25f,0,0,1};
    const float black[4] = {};
    const D3D11_VIEWPORT view{0,0,64,64,0,1};
    const TrackCollision3D::Position line[] = {{-0.5f,0,0.5f},{0.5f,0,0.5f}};
    TrackCollision3D::Renderer renderer;
    assert(renderer.Initialize(device.Get(), false));
    assert(renderer.Upload(device.Get(), line, 2));
    context->IASetPrimitiveTopology(D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    for (int scenario = 0; scenario < 4; ++scenario) {
        const float depthValue = scenario == 1 ? 0.1f : 1.f;
        const float playerX = scenario == 2 ? 100.f : scenario == 3 ? 101.f : 0.f;
        context->ClearRenderTargetView(rtv.Get(), black);
        context->ClearDepthStencilView(dsv.Get(), D3D11_CLEAR_DEPTH, depthValue, 0);
        assert(renderer.Draw(context.Get(), rtv.Get(), dsv.Get(), view, transform, {playerX, 0, 0}));
        D3D11_PRIMITIVE_TOPOLOGY topology{};
        context->IAGetPrimitiveTopology(&topology);
        assert(topology == D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
        context->CopyResource(readback.Get(), color.Get());
        D3D11_MAPPED_SUBRESOURCE pixels{};
        assert(SUCCEEDED(context->Map(readback.Get(), 0, D3D11_MAP_READ, 0, &pixels)));
        unsigned visible = 0, minX = 64;
        for (unsigned y = 0; y < 64; ++y) {
            const auto* rgb = static_cast<const unsigned char*>(pixels.pData) + y * pixels.RowPitch;
            for (unsigned x = 0; x < 64; ++x)
                if (rgb[x*4+2]) {
                    ++visible;
                    if (x < minX) minX = x;
                }
        }
        context->Unmap(readback.Get(), 0);
        if (scenario == 0) assert(visible > 20 && minX >= 23 && minX <= 25);
        else if (scenario == 2) assert(visible >= 14 && visible <= 17 && minX >= 39 && minX <= 41);
        else assert(visible == 0);
    }
    std::puts("World transform, occlusion, 100-metre clipping, and render state restoration passed.");
}
