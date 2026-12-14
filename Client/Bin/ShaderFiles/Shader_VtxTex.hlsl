
#include "Engine_Shader_Defines.hlsli"

float4x4 g_WorldMatrix, g_ViewMatrix, g_ProjMatrix;
Texture2D g_Texture;

uint g_iCurFrame, g_iNumCols, g_iNumRows;
float g_fAlpha;
float2 g_vUVOffset = float2(0.f, 0.f);
float2 g_vUVScale = float2(1.f, 1.f);
float g_fFillRatio = 1.f;

struct VS_IN
{
    float3 vPosition : POSITION;
    float2 vTexcoord : TEXCOORD0;
};

struct VS_OUT
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
    float4 vWordlPos : TEXCOORD1;
};

VS_OUT VS_MAIN(VS_IN In)
{
    VS_OUT Out;
    
    
    matrix matWV, matWVP;
    
    matWV = mul(g_WorldMatrix, g_ViewMatrix);
    matWVP = mul(matWV, g_ProjMatrix);
    
    Out.vPosition = mul(vector(In.vPosition, 1.f), matWVP);
    Out.vTexcoord = In.vTexcoord;
    Out.vWordlPos = mul(vector(In.vPosition, 1.f), g_WorldMatrix);
    
    return Out;
}

struct PS_IN
{
    float4 vPosition : SV_POSITION;
    float2 vTexcoord : TEXCOORD0;
    float4 vWordlPos : TEXCOORD1;
};

struct PS_OUT
{
    float4 vColor : SV_TARGET0;
};

PS_OUT PS_MAIN(PS_IN In)
{
    PS_OUT Out;

    Out.vColor = g_Texture.Sample(LinearSampler, In.vTexcoord);

    return Out;
}

PS_OUT PS_MAIN_Sequence(PS_IN In)
{
    PS_OUT Out;

    uint iCol = g_iCurFrame % g_iNumCols;
    uint iRow = g_iCurFrame / g_iNumCols;

    float2 vFrameSize = float2(1.f / g_iNumCols, 1.f / g_iNumRows);
    float2 vTexcoord = (In.vTexcoord + float2(iCol, iRow)) * vFrameSize;

    Out.vColor = g_Texture.Sample(LinearSampler, vTexcoord);

    return Out;
}

PS_OUT PS_MAIN_Alpha(PS_IN In)
{
    PS_OUT Out;

    float2 vTexcoord = In.vTexcoord * g_vUVScale + g_vUVOffset;

    Out.vColor = g_Texture.Sample(LinearSampler, vTexcoord);
    Out.vColor.a *= g_fAlpha;

    return Out;
}

PS_OUT PS_MAIN_Gauge(PS_IN In)
{
    PS_OUT Out;

    clip(g_fFillRatio - In.vTexcoord.x);

    float2 vTexcoord = In.vTexcoord * g_vUVScale + g_vUVOffset;

    Out.vColor = g_Texture.Sample(LinearSampler, vTexcoord);
    Out.vColor.a *= g_fAlpha;

    return Out;
}

technique11 DefaultTechnique
{
    pass DefaultPass
    {
        SetRasterizerState(RS_Default);
        SetDepthStencilState(DSS_Default, 0);
        SetBlendState(BS_Default, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN();
    }

    pass SequenceFramePass
    {
        SetRasterizerState(RS_Default);
        SetDepthStencilState(DSS_Default, 0);
        SetBlendState(BS_Default, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN_Sequence();
    }

    pass AlphaPass
    {
        SetRasterizerState(RS_Default);
        SetDepthStencilState(DSS_Default, 0);
        SetBlendState(BS_AlphaBlend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN_Alpha();
    }

    pass GaugePass
    {
        SetRasterizerState(RS_Default);
        SetDepthStencilState(DSS_Default, 0);
        SetBlendState(BS_AlphaBlend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN_Gauge();
    }

    pass AdditivePass
    {
        SetRasterizerState(RS_Default);
        SetDepthStencilState(DSS_Default, 0);
        SetBlendState(BS_Blend, float4(0.f, 0.f, 0.f, 0.f), 0xffffffff);
        VertexShader = compile vs_5_0 VS_MAIN();
        GeometryShader = NULL;
        PixelShader = compile ps_5_0 PS_MAIN_Alpha();
    }
}
