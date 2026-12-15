#include "PipeLine.h"

#include "GameInstance.h"

CPipeLine::CPipeLine()
{
}

CPipeLine::~CPipeLine()
{
}

void CPipeLine::Set_Transform(D3DTS eType, fmatrix_t TransformMatrix)
{
    XMStoreFloat4x4(&m_TransformMatrices[ETOUI(eType)], TransformMatrix);

    /* 역행렬·카메라 위치도 바로 맞춘다: 카메라가 프레임 중간(Late_Update)에 바꿔도
       같은 프레임에 Get_CamPosition·Get_InverseTransform을 읽는 쪽이 이전 값을 보지 않게 (Update는 절두체만 다시 만듦) */
    XMStoreFloat4x4(&m_TransformInverseMatrices[ETOUI(eType)], XMMatrixInverse(nullptr, TransformMatrix));
    if (D3DTS::VIEW == eType)
        memcpy(&m_vCamPosition, &m_TransformInverseMatrices[ETOUI(D3DTS::VIEW)]._41, sizeof(float4_t));
}

const float4_t* CPipeLine::Get_CamPosition()
{
    return &m_vCamPosition;
}

const float4x4_t* CPipeLine::Get_Transform(D3DTS eType)
{
    return &m_TransformMatrices[ETOUI(eType)];
}

const float4x4_t* CPipeLine::Get_InverseTransform(D3DTS eType)
{
    return &m_TransformInverseMatrices[ETOUI(eType)];
}

bool_t CPipeLine::World_To_Screen(const float3_t& vWorldPos, const float2_t& vViewportSize, float2_t& vOutScreenPos)
{
    vector_t vPos = XMVectorSet(vWorldPos.x, vWorldPos.y, vWorldPos.z, 1.f);

    matrix_t matVP = XMLoadFloat4x4(&m_TransformMatrices[ETOUI(D3DTS::VIEW)]) * XMLoadFloat4x4(&m_TransformMatrices[ETOUI(D3DTS::PROJ)]);

    vector_t vClip = XMVector4Transform(vPos, matVP);

    f32_t fW = XMVectorGetW(vClip);
    if (fW <= 0.0001f)
        return false;

    f32_t fNdcX = XMVectorGetX(vClip) / fW;
    f32_t fNdcY = XMVectorGetY(vClip) / fW;

    vOutScreenPos.x = (fNdcX * 0.5f + 0.5f) * vViewportSize.x;
    vOutScreenPos.y = (1.f - (fNdcY * 0.5f + 0.5f)) * vViewportSize.y;

    return true;
}

HRESULT CPipeLine::Bind_CamPosition(shared_ptr<class CShader> pShader, const char_t* pConstantName)
{
    return pShader->Bind_RawValue(pConstantName, &m_vCamPosition, sizeof(float4_t));
}

HRESULT CPipeLine::Bind_Transform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
    return pShader->Bind_Matrix(pConstantName, &m_TransformMatrices[ETOUI(eType)]);
}

HRESULT CPipeLine::Bind_InverseTransform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
    return pShader->Bind_Matrix(pConstantName, &m_TransformInverseMatrices[ETOUI(eType)]);
}

void CPipeLine::Update()
{
    for (size_t i = 0; i < ETOUI(D3DTS::END); ++i)
    {
        XMStoreFloat4x4(&m_TransformInverseMatrices[i],
            XMMatrixInverse(nullptr, XMLoadFloat4x4(&m_TransformMatrices[i])));
    }

    memcpy(&m_vCamPosition, &m_TransformInverseMatrices[ETOUI(D3DTS::VIEW)]._41, sizeof(float4_t));

    /* Build a view-space frustum from the projection, then transform it to world space by the camera world matrix (inverse view). */
    BoundingFrustum viewFrustum;
    BoundingFrustum::CreateFromMatrix(viewFrustum, XMLoadFloat4x4(&m_TransformMatrices[ETOUI(D3DTS::PROJ)]));
    viewFrustum.Transform(m_Frustum, XMLoadFloat4x4(&m_TransformInverseMatrices[ETOUI(D3DTS::VIEW)]));
}

bool_t CPipeLine::isIn_Frustum_World(const float3_t& vWorldPos, f32_t fRadius)
{
    BoundingSphere Sphere(vWorldPos, fRadius);
    return DISJOINT != m_Frustum.Contains(Sphere);
}

unique_ptr<CPipeLine> CPipeLine::Create()
{
    return unique_ptr<CPipeLine>(new CPipeLine);
}