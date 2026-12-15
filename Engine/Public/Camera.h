#pragma once

#include "GameObject.h"
#include "Camera2D.h"

NS_BEGIN(Engine)

/* 2D 카메라 오브젝트 (프레임워크 CCamera의 2D판).
   계산은 CAMERA2D(데드존 따라가기·맵 끝 막기·흔들림·배율)가 하고, 이 클래스는 그 결과를 파이프라인에 넣는다:
   - 뷰 = 월드 정수 픽셀로 반올림한 카메라 위치, 투영 = 보이는 월드 크기의 직교 투영
   - 렌더러 픽셀 화면 = 보이는 월드 크기 (이 크기 렌더 타깃에 1배로 그린 뒤 화면으로 확대)
   다른 객체는 카메라 객체를 몰라도 된다: 카메라 위치는 GameInstance::Get_CamPosition, 보이는 크기는 Get_PixelScreenSize.
   무엇을 따라갈지는 파생 클래스가 정하고(Client: 로컬 플레이어), 매 프레임 마지막에 Update_PipeLine을 부른다 */
class ENGINE_DLL CCamera abstract : public CGameObject
{
public:
	typedef struct tagCameraDesc : public CGameObject::GAMEOBJECT_DESC
	{
		float2_t vScreenSize = {};		/* 백 버퍼 픽셀 */
		f32_t fZoom = { 1.f };
		f32_t fMapLeft = {}, fMapRight = {};
	} CAMERA_DESC;

protected:
	CCamera(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	CCamera(const CCamera& Prototype);

public:
	virtual ~CCamera();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual HRESULT Render() override { return S_OK; }

public:
	/* 더 센 흔들림이 오면 덮어쓴다 */
	void Shake(f32_t fStrength, f32_t fDuration) { m_tCamera.Shake(fStrength, fDuration); }
	/* 처음 위치·순간 이동: 대상이 가운데 오게 놓고 바로 파이프라인에 반영 */
	void Snap(f32_t fTargetX);
	/* 디버그 그리기·에디터 (배율·데드존·맵 폭 조정) */
	CAMERA2D& Get_Camera() { return m_tCamera; }
	const CAMERA2D& Get_Camera() const { return m_tCamera; }

protected:
	CAMERA2D m_tCamera;

protected:
	void Update_PipeLine();
};

NS_END
