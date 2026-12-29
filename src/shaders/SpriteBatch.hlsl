// OpenKneeboard
//
// Copyright (c) 2025 Fred Emmott <fred@fredemmott.com>
//
// This program is open source; see the LICENSE file in the root of the OpenKneeboard repository.

// Modified for OpenKneeboard::Vulkan::SpriteBatch:
// - use descriptor indexing
// - accept pre-projected clip-space vertex coordinates
// - add VK annotations
//
// This means the shader now requires Shader Model 5.1, which despite some
// documentation to the contrary, is not supported by Direct3D 11.

// Limit MUST match C++
#define MaxSourcesPerBatch 16

#ifdef VK
#define VK_BINDING(N) [[vk::binding(N)]]
#else
#define VK_BINDING(N)
#endif

VK_BINDING(0) sampler TextureSampler : register(s0);
VK_BINDING(1) Texture2D<float4> Sources[MaxSourcesPerBatch] : register(t0);

void SpriteVertexShader(
    inout float4 position   : SV_Position,
    inout float4 color      : COLOR0,
    inout float2 texCoord   : TEXCOORD0,
    inout float4 sourceClamp : SOURCE_CLAMP,
    inout uint sourceIndex   : SOURCE_INDEX) {

    position = position;
    color = color;
    sourceClamp = sourceClamp;
    sourceIndex = sourceIndex;
}

float4 SpritePixelShader(
    float4 position   : SV_Position,
    float4 color      : COLOR0,
    float2 texCoord   : TEXCOORD0,
    float4 sourceClamp : SOURCE_CLAMP,
    uint sourceIndex   : SOURCE_INDEX) : SV_Target0 {
    texCoord = clamp(texCoord, sourceClamp.xy, sourceClamp.zw);
    return Sources[NonUniformResourceIndex(sourceIndex)].Sample(TextureSampler, texCoord) * color;
}