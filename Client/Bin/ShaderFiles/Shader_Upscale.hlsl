
#include "Engine_Shader_Defines.hlsli"

/* CRenderer 전용: 1배 크기로 그린 화면(픽셀 렌더 타깃)을 백 버퍼 크기로 확대한다.
   배율이 정수가 아니므로(예: 1.2) 점 샘플링으로 늘리면 원본 1픽셀이 화면 1px/2px로 섞여 줄무늬가 생긴다.
   sharp bilinear: 픽셀 안쪽은 원본 색 그대로, 픽셀 경계 약 1 화면 픽셀만 선형으로 섞는다 → 또렷하면서 크기가 고르게 보인다 */
Texture2D g_Texture;
float2 g_vSourceSize;		/* 렌더 타깃 픽셀 크기 */
float2 g_vScale;			/* 백 버퍼 / 렌더 타깃 */

sampler ClampLinearSampler = sampler_state
{
    Filter = MIN_MAG_MIP_LINEAR;
    AddressU = Clamp;
    AddressV = Clamp;
};

struct VS_IN
{
    float2 vPosition : POSITION;	/* 화면 전체를 덮는 삼각형 (클립 좌표) */
};

struct VS_OUT
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
};

VS_OUT VS_MAIN(VS_IN In)
{
    VS_OUT Out;

    Out.vPosition = float4(In.vPosition, 0.f, 1.f);
    Out.vTexcoord = float2(In.vPosition.x * 0.5f + 0.5f, -In.vPosition.y * 0.5f + 0.5f);

    return Out;
}

struct PS_IN
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
};

struct PS_OUT
{
    float4 vColor : SV_TARGET0;
};

PS_OUT PS_MAIN(PS_IN In)
{
    PS_OUT Out;

    float2 vTexel = In.vTexcoord * g_vSourceSize;
    float2 vTexelFloor = floor(vTexel);
    float2 vCenterDist = frac(vTexel) - 0.5f;

    /* 텍셀 가운데 이 범위 안은 섞지 않는다 (배율이 클수록 넓어짐) */
    float2 vRegion = 0.5f - 0.5f / g_vScale;
    float2 vOffset = (vCenterDist - clamp(vCenterDist, -vRegion, vRegion)) * g_vScale + 0.5f;

    Out.vColor = g_Texture.Sample(ClampLinearSampler, (vTexelFloor + vOffset) / g_vSourceSize);
    Out.vColor.a = 1.f;

    return Out;
}

technique11 DefaultTechnique
{
    pass UpscalePass
    {
        SetRasterizerState(RS_CullNone);
        SetDepthStencilState(DSS_ZNone, 0);
        SetBlendState(BS_Default, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN();
    }
}
