#pragma once

#include "GameObject.h"

NS_BEGIN(Engine)

/* 짧게 떠 있다 사라지는 것들(데미지 숫자, 피격 이펙트 등)을 오브젝트 하나가 목록으로 들고 그린다.
   생길 때마다 게임 오브젝트를 새로 만들지 않으므로 레이어 추가·삭제·shared_ptr 할당이 없다.
   - T: 항목 하나. f32_t fTime 멤버가 있어야 한다 (생기고 나서 지난 시간)
   - 자식은 수명(Get_Lifetime)과 항목 하나 그리기(Render_Item)만 정하고, 넣을 때 Push
   - 항목이 있을 때만 렌더 목록에 올라간다
   템플릿이라 헤더 전용 (DLL 경계를 넘지 않고 자식 쪽에서 만들어진다) */
template<typename T>
class CTimedBatch abstract : public CGameObject
{
protected:
	CTimedBatch(ComPtr<ID3D11Device> pDevice, ComPtr<ID3D11DeviceContext> pContext, RENDERGROUP eRenderGroup)
		: CGameObject { pDevice, pContext }, m_eRenderGroup { eRenderGroup } {}
	CTimedBatch(const CTimedBatch& Prototype) = default;

public:
	virtual ~CTimedBatch() = default;

public:
	virtual void Update(f32_t fTimeDelta) override
	{
		for (auto& Item : m_Items)
			Item.fTime += fTimeDelta;

		m_Items.erase(remove_if(m_Items.begin(), m_Items.end(),
			[this](const T& Item) { return Item.fTime >= Get_Lifetime(Item); }), m_Items.end());
	}

	virtual void Late_Update(f32_t fTimeDelta) override
	{
		if (!m_Items.empty())
			CGameInstance::Get().Add_RenderObject(m_eRenderGroup, static_pointer_cast<CGameObject>(shared_from_this()));
	}

	virtual HRESULT Render() override
	{
		for (auto& Item : m_Items)
			Render_Item(Item);
		return S_OK;
	}

public:
	size_t Get_Count() const { return m_Items.size(); }
	void Clear() { m_Items.clear(); }

protected:
	void Push(T&& Item) { m_Items.push_back(std::move(Item)); }

	virtual f32_t Get_Lifetime(const T& Item) const PURE;
	virtual void Render_Item(const T& Item) PURE;

private:
	vector<T> m_Items;
	RENDERGROUP m_eRenderGroup;
};

NS_END
