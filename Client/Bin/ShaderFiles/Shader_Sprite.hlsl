
#include "Engine_Shader_Defines.hlsli"

/* CSpriteBatch 전용: 정점 위치는 이미 월드(화면 픽셀) 좌표라 월드 행렬이 없다 */
float4x4 g_ViewMatrix, g_ProjMatrix;
Texture2D g_Texture;
int g_iOutlineWidth = 2;            /* 외곽선 두께 px. CSpriteBatch가 그리는 구간마다 넘긴다 (= C++에서 넓혀 그린 양 fExpand) */

struct VS_IN
{
    float3 vPosition : POSITION;
    float2 vTexcoord : TEXCOORD0;
    float4 vColor : COLOR0;
    float4 vUVRect : TEXCOORD1;     /* 이 프레임의 아틀라스 UV 범위 (u0, v0, u1, v1) */
};

struct VS_OUT
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
    float4 vColor : COLOR0;
    float4 vUVRect : TEXCOORD1;
};

VS_OUT VS_MAIN(VS_IN In)
{
    VS_OUT Out;

    matrix matVP = mul(g_ViewMatrix, g_ProjMatrix);

    Out.vPosition = mul(vector(In.vPosition, 1.f), matVP);
    Out.vTexcoord = In.vTexcoord;
    Out.vColor = In.vColor;
    Out.vUVRect = In.vUVRect;

    return Out;
}

struct PS_IN
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
    float4 vColor : COLOR0;
    float4 vUVRect : TEXCOORD1;
};

struct PS_OUT
{
    float4 vColor : SV_TARGET0;
};

/* 도트가 번지지 않도록 점 샘플링. 색은 곱하기 (흰색 = 원본, 검정 반투명 = 그림자) */
PS_OUT PS_MAIN(PS_IN In)
{
    PS_OUT Out;

    Out.vColor = g_Texture.Sample(PointSampler, In.vTexcoord) * In.vColor;

    clip(Out.vColor.a - 0.01f);

    return Out;
}

/* 프레임 범위 밖(아틀라스의 옆 프레임)은 투명으로 본다 */
float Sample_Alpha(float2 vUV, float4 vUVRect)
{
    const float fInside = (vUV.x >= vUVRect.x && vUV.y >= vUVRect.y && vUV.x <= vUVRect.z && vUV.y <= vUVRect.w) ? 1.f : 0.f;

    return g_Texture.SampleLevel(PointSampler, vUV, 0).a * fInside;
}

/* 외곽선 (SPRITE_PASS::OUTLINE): 사각형은 사방으로 g_iOutlineWidth px 넓혀 그려진다.
   이 픽셀이 투명하고, 반지름 g_iOutlineWidth 원 안에 불투명 픽셀이 있으면 = 실루엣 바깥 테두리 → 정점 색으로 칠한다.
   몸보다 먼저(뒤에) 그리므로 레이어가 여러 장이어도 안쪽 선은 다른 레이어에 덮이고 바깥 테두리만 남는다 */
PS_OUT PS_OUTLINE(PS_IN In)
{
    PS_OUT Out;

    if (Sample_Alpha(In.vTexcoord, In.vUVRect) > 0.5f)
        discard;

    uint iWidth, iHeight;
    g_Texture.GetDimensions(iWidth, iHeight);
    const float2 vTexel = float2(1.f / iWidth, 1.f / iHeight);

    float fNear = 0.f;

    const int iRadius = g_iOutlineWidth;

    [loop]
    for (int y = -iRadius; y <= iRadius; ++y)
    {
        [loop]
        for (int x = -iRadius; x <= iRadius; ++x)
        {
            /* 사각형이 아니라 원 모양 범위 (모서리가 각지지 않게) */
            if (x * x + y * y <= iRadius * iRadius + 1)
                fNear = max(fNear, Sample_Alpha(In.vTexcoord + float2(x, y) * vTexel, In.vUVRect));
        }
    }

    clip(fNear - 0.5f);

    Out.vColor = In.vColor;

    return Out;
}

/* 실루엣 (SPRITE_PASS::SILHOUETTE): 그림 모양대로 정점 색 한 가지로 칠한다 */
PS_OUT PS_SILHOUETTE(PS_IN In)
{
    PS_OUT Out;

    clip(Sample_Alpha(In.vTexcoord, In.vUVRect) - 0.5f);

    Out.vColor = In.vColor;

    return Out;
}

technique11 DefaultTechnique
{
    pass SpritePass
    {
        SetRasterizerState(RS_CullNone);
        SetDepthStencilState(DSS_ZNone, 0);
        SetBlendState(BS_AlphaBlend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN();
    }

    /* BLEND::ADD */
    pass AdditivePass
    {
        SetRasterizerState(RS_CullNone);
        SetDepthStencilState(DSS_ZNone, 0);
        SetBlendState(BS_Additive, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN();
    }

    /* BLEND::OUTLINE */
    pass OutlinePass
    {
        SetRasterizerState(RS_CullNone);
        SetDepthStencilState(DSS_ZNone, 0);
        SetBlendState(BS_AlphaBlend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_OUTLINE();
    }

    /* SPRITE_PASS::SILHOUETTE */
    pass SilhouettePass
    {
        SetRasterizerState(RS_CullNone);
        SetDepthStencilState(DSS_ZNone, 0);
        SetBlendState(BS_AlphaBlend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_SILHOUETTE();
    }
}
