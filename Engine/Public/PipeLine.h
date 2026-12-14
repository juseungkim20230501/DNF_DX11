#pragma once

#include "Engine_Defines.h"

NS_BEGIN(Engine)

class CPipeLine final
{
private:
	CPipeLine();

public:
	~CPipeLine();

public:
	void Set_Transform(D3DTS eType, fmatrix_t TransformMatrix);
	const float4_t* Get_CamPosition();
	const float4x4_t* Get_Transform(D3DTS eType);
	const float4x4_t* Get_InverseTransform(D3DTS eType);
	bool_t World_To_Screen(const float3_t& vWorldPos, const float2_t& vViewportSize, float2_t& vOutScreenPos);
	bool_t isIn_Frustum_World(const float3_t& vWorldPos, f32_t fRadius);

public:
	HRESULT Bind_CamPosition(shared_ptr<class CShader> pShader, const char_t* pConstantName);
	HRESULT Bind_Transform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType);
	HRESULT Bind_InverseTransform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType);

public:
	void Update();

private:
	float4x4_t m_TransformMatrices[ETOUI(D3DTS::END)] = {};
	float4x4_t m_TransformInverseMatrices[ETOUI(D3DTS::END)] = {};
	float4_t m_vCamPosition = {};
	BoundingFrustum m_Frustum = {};		/* world-space frustum, rebuilt each frame */

public:
	static unique_ptr<CPipeLine> Create();
};

NS_END