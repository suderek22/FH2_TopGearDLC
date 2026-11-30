#pragma once

namespace TrackCollision3D {
inline constexpr char collisionShader[] = R"(
        cbuffer Camera : register(b0) {
            row_major float4x4 WorldToClip;
            float3 Player;
            float RadiusSquared;
        };
        struct LineVertex {
            float4 clipPosition : SV_Position;
            float3 relativePosition : TEXCOORD0;
        };
        LineVertex vs(float3 position : POSITION) {
            LineVertex vertex;
            vertex.clipPosition = mul(float4(position, 1), WorldToClip);
            vertex.relativePosition = position - Player;
            return vertex;
        }
        float4 ps(LineVertex vertex) : SV_Target {
            clip(RadiusSquared - dot(vertex.relativePosition, vertex.relativePosition));
            return float4(0.35, 0.85, 1.0, 1.0);
        }
    )";
}
