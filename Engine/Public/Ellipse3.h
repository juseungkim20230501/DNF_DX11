#ifndef Ellipse3_h__
#define Ellipse3_h__

#include "Box3.h"

namespace Engine
{
	/* 타원 기둥: 바닥 평면(x, y)에서는 타원, 높이(z)는 [fMinZ, fMaxZ] 구간.
	   2.5D에서 바닥에 퍼지는 원(충격파 등)은 깊이(y)가 눌려 보이므로 타원이 된다. 판정도 보이는 모양 그대로 하려고 쓴다.
	   축의 의미는 BOX3와 같이 쓰는 쪽이 정한다 (던파 모작: x 좌우, y 깊이, z 높이) */
	typedef struct tagEllipse3
	{
		float2_t vCenter = {};		/* 바닥 평면 중심 (x, y) */
		float2_t vRadius = {};		/* 반지름 (x, y) */
		f32_t fMinZ = {};
		f32_t fMaxZ = {};

		bool_t Is_Valid() const
		{
			return vRadius.x > 0.f && vRadius.y > 0.f && fMinZ < fMaxZ;
		}

		/* 박스에 꼭 맞게 들어가는 타원 기둥 (데이터는 박스 크기로 적고 모양만 타원으로 바꿀 때) */
		static tagEllipse3 Inscribed(const BOX3& Box)
		{
			tagEllipse3 Ellipse{};
			Ellipse.vCenter = float2_t((Box.vMin.x + Box.vMax.x) * 0.5f, (Box.vMin.y + Box.vMax.y) * 0.5f);
			Ellipse.vRadius = float2_t((Box.vMax.x - Box.vMin.x) * 0.5f, (Box.vMax.y - Box.vMin.y) * 0.5f);
			Ellipse.fMinZ = Box.vMin.z;
			Ellipse.fMaxZ = Box.vMax.z;
			return Ellipse;
		}

		/* 박스(AABB)와 겹치는가.
		   1) 높이: z 구간이 겹쳐야 한다 (BOX3와 같이 경계만 닿으면 안 겹침)
		   2) 바닥: x는 반지름 x로, y는 반지름 y로 나눠 공간을 늘리면 타원은 단위 원이 되고 박스는 여전히 축 정렬 사각형이다.
		      → "원 vs 사각형": 사각형 안에서 원 중심에 가장 가까운 점(축마다 clamp)까지의 거리가 1보다 작으면 겹친다.
		      축마다 따로 늘리는 변환이라 clamp를 늘린 뒤에 하나 늘리기 전에 하나 같은 점이 나온다 → 근사가 아니라 정확한 판정 */
		bool_t Intersects(const BOX3& Box) const
		{
			if (!Is_Valid() || !Box.Is_Valid())
				return false;

			if (!(fMinZ < Box.vMax.z && Box.vMin.z < fMaxZ))
				return false;

			const f32_t fNearX = vCenter.x < Box.vMin.x ? Box.vMin.x : (vCenter.x > Box.vMax.x ? Box.vMax.x : vCenter.x);
			const f32_t fNearY = vCenter.y < Box.vMin.y ? Box.vMin.y : (vCenter.y > Box.vMax.y ? Box.vMax.y : vCenter.y);

			const f32_t fDx = (fNearX - vCenter.x) / vRadius.x;
			const f32_t fDy = (fNearY - vCenter.y) / vRadius.y;
			return fDx * fDx + fDy * fDy < 1.f;
		}
	} ELLIPSE3;
}

#endif // Ellipse3_h__
