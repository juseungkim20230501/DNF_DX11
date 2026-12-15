#pragma once

#include "Client_Defines.h"
#include "GameObject.h"
#include "FieldData.h"

NS_BEGIN(Engine)
class CSpriteSheet;
NS_END

NS_BEGIN(Client)

/* 레벨 데이터의 배경 레이어(MAP_LAYER)와 맵 오브젝트(MAP_OBJECT)를 그린다.
   - 레이어: 뒤 → 앞 순서, 가로는 카메라(뷰 행렬)를 따라 움직이고 레이어마다 시차 비율만큼 덜 움직인다
   - 오브젝트: BACK = 레이어 다음(캐릭터 뒤), SORT = 캐릭터와 깊이 정렬, FRONT = 항상 캐릭터 앞 */
class CBackGround final : public CGameObject
{
public:
	/* 맵 시트는 레벨마다 다르다: 그 레벨에 로드된 Prototype_Component_SpriteSheet_Map_<시트> 를 쓴다 */
	typedef struct tagBackGroundDesc : public CGameObject::GAMEOBJECT_DESC
	{
		uint32_t iLevel = {};
		const FIELD_DATA* pData = { nullptr };
	} BACKGROUND_DESC;

private:
	CBackGround(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);

public:
	virtual ~CBackGround();

public:
	virtual HRESULT Initialize_Prototype() override;
	virtual HRESULT Initialize(void* pArg) override;
	virtual void Update(f32_t fTimeDelta) override;
	virtual void Late_Update(f32_t fTimeDelta) override;
	virtual HRESULT Render() override;

public:
	/* 맵 편집 창이 바로 고친다. 시트는 로드된 것(레이어·오브젝트·팔레트) 중에서만 고를 수 있다 */
	vector<MAP_LAYER>& Get_Layers() { return m_Layers; }
	vector<MAP_OBJECT>& Get_Objects() { return m_Objects; }
	f32_t& Get_MapWidth() { return m_fMapWidth; }
	bool_t Has_Sheet(const string& strSheet) const { return m_Sheets.end() != m_Sheets.find(strSheet); }

	/* 던전 방을 옮길 때: 지금 방의 폭·레이어·오브젝트로 바꾼다 (시트는 모든 방 것을 처음에 다 가지고 있다) */
	void Set_Map(const FIELD_DATA& Data);
	/* 방 게이트 닫힘 (closed_frame이 있는 오브젝트에 쇠창살을 겹쳐 그림). 방을 깨면 연다 */
	void Set_GateClosed(bool_t isClosed) { m_isGateClosed = isClosed; }

	/* 오브젝트가 차지하는 월드 사각형 (기본 프레임과 애니메이션 첫 프레임을 합친 범위). 없으면 false */
	bool_t Get_ObjectRect(uint32_t iIndex, float4_t& vOutRect) const;	/* (left, top, right, bottom) */
	/* 그 점을 덮는 오브젝트 중 가장 앞에 그려지는 것 (-1 = 없음) */
	int32_t Pick_Object(f32_t fWorldX, f32_t fWorldY) const;

private:
	vector<MAP_LAYER> m_Layers;
	vector<MAP_OBJECT> m_Objects;
	map<string, shared_ptr<CSpriteSheet>> m_Sheets;	/* 시트 이름 → 컴포넌트 */
	f32_t m_fMapWidth = { 1280.f };
	f32_t m_fTime = {};								/* 오브젝트 애니메이션 시간 */
	bool_t m_isGateClosed = { true };
	f32_t m_fGateOpenTime = {};						/* 열린 뒤 시간 (깜빡임 위상) */

private:
	const CSpriteSheet* Find_Sheet(const string& strSheet) const;
	void Draw_Layer(const MAP_LAYER& Layer, const CSpriteSheet& Sheet, f32_t fCameraX) const;
	void Draw_Object(const MAP_OBJECT& Object, const CSpriteSheet& Sheet) const;
	f32_t Get_SortY(const MAP_OBJECT& Object, const CSpriteSheet& Sheet) const;

public:
	static unique_ptr<CBackGround> Create(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext);
	virtual shared_ptr<CPrototype> Clone(void* pArg) override;
};

NS_END
