#ifndef Box3_h__
#define Box3_h__

#include "Engine_Typedef.h"

namespace Engine
{
	/* 축 정렬 3D 박스 (AABB). 세 축의 [min, max] 구간이 "모두" 겹치면 두 박스가 겹친 것이다.
	   축이 무엇을 뜻하는지는 쓰는 쪽이 정한다 (던파 모작: x 좌우, y 깊이, z 높이).
	   회전이 없는 2.5D 판정이라 AABB로 충분하다. */
	typedef struct tagBox3
	{
		float3_t vMin = {};
		float3_t vMax = {};

		/* 부피가 있는 박스인가. 폭이 0인 박스는 아무것과도 겹치지 않는다 (비활성 박스 표현에 쓸 수 있음) */
		bool_t Is_Valid() const
		{
			return vMin.x < vMax.x && vMin.y < vMax.y && vMin.z < vMax.z;
		}

		/* 한 축이라도 떨어져 있으면 안 겹친다. 경계가 딱 닿기만 한 경우도 안 겹친 것으로 본다 (< 비교).
		   부피가 없는 박스는 상대 박스 안쪽에 있어도 < 비교를 통과하므로 따로 걸러 낸다 */
		bool_t Intersects(const tagBox3& Other) const
		{
			if (!Is_Valid() || !Other.Is_Valid())
				return false;

			return vMin.x < Other.vMax.x && Other.vMin.x < vMax.x
				&& vMin.y < Other.vMax.y && Other.vMin.y < vMax.y
				&& vMin.z < Other.vMax.z && Other.vMin.z < vMax.z;
		}
	} BOX3;
}

#endif // Box3_h__
