#ifndef Camera2D_h__
#define Camera2D_h__

#include "Engine_Typedef.h"

namespace Engine
{
	/* 가로 스크롤 2D 카메라. 위치 = 화면 왼쪽 위가 보는 월드 좌표. 배율(fZoom) > 1이면 확대 (화면에 담기는 월드 폭 = 화면 폭 / 배율).
	   데드존: 대상이 화면 [fDeadLeft, fDeadRight] 비율 안에 있으면 카메라는 가만히 있고,
	   밖으로 나가면 대상이 그 경계에 붙어 있도록 카메라가 따라간다 (왼쪽으로 가면 왼쪽 경계, 오른쪽이면 오른쪽 경계).
	   맵 [fMapLeft, fMapRight] 밖은 보이지 않게 막고, 맵이 화면보다 좁으면 가운데에 둔다.
	   세로는 쓰는 쪽이 정한다 (지금은 맵 높이 = 화면이라 고정). */
	typedef struct tagCamera2D
	{
		float2_t vPos = {};
		f32_t fScreenWidth = { 1280.f };	/* 화면(백 버퍼) 픽셀 */
		f32_t fScreenHeight = { 720.f };
		f32_t fZoom = { 1.f };
		f32_t fDeadLeft = { 0.3f };
		f32_t fDeadRight = { 0.7f };
		f32_t fMapLeft = {};
		f32_t fMapRight = { 1280.f };

		/* 흔들림: 남은 시간 동안 세기가 줄어들며 좌우·위아래로 떤다. 그리는 위치에만 더하고 따라가기(vPos)는 건드리지 않는다 */
		f32_t fShakeStrength = {};
		f32_t fShakeDuration = {};
		f32_t fShakeTime = {};
		float2_t vShakeOffset = {};

		/* 더 센 흔들림이 오면 덮어쓴다 (약한 것이 센 것을 끊지 않게) */
		void Shake(f32_t fStrength, f32_t fDuration)
		{
			const f32_t fNow = fShakeDuration > 0.f ? fShakeStrength * (fShakeTime / fShakeDuration) : 0.f;
			if (fStrength < fNow || fDuration <= 0.f)
				return;
			fShakeStrength = fStrength;
			fShakeDuration = fShakeTime = fDuration;
		}

		void Update_Shake(f32_t fTimeDelta)
		{
			if (fShakeTime <= 0.f)
			{
				vShakeOffset = {};
				return;
			}

			fShakeTime = fShakeTime > fTimeDelta ? fShakeTime - fTimeDelta : 0.f;
			const f32_t fElapsed = fShakeDuration - fShakeTime;
			const f32_t fAmount = fShakeStrength * (fShakeTime / fShakeDuration);
			/* 좌우로만 떤다: 맵 높이 = 화면 높이라 위아래로 움직이면 맵 밖(검은 띠)이 보인다.
			   두 주기를 섞어 규칙적인 왕복처럼 보이지 않게 한다 */
			vShakeOffset = float2_t(fAmount * (0.7f * sinf(fElapsed * 113.f) + 0.3f * sinf(fElapsed * 71.f)), 0.f);
		}

		/* 대상 x가 데드존을 벗어난 만큼만 옮기고 맵 범위로 막는다 */
		/* 화면에 담기는 월드 크기 (정수 픽셀: 이 크기의 렌더 타깃에 1배로 그린 뒤 화면으로 확대한다) */
		f32_t Get_ViewWidth() const { return roundf(fScreenWidth / fZoom); }
		f32_t Get_ViewHeight() const { return roundf(fScreenHeight / fZoom); }

		/* 실제 확대 비율 (보이는 크기를 반올림했으므로 fZoom과 아주 조금 다를 수 있다) */
		f32_t Get_ScaleX() const { return fScreenWidth / Get_ViewWidth(); }
		f32_t Get_ScaleY() const { return fScreenHeight / Get_ViewHeight(); }

		void Follow(f32_t fTargetX)
		{
			const f32_t fViewWidth = Get_ViewWidth();
			const f32_t fLeft = vPos.x + fViewWidth * fDeadLeft;
			const f32_t fRight = vPos.x + fViewWidth * fDeadRight;

			if (fTargetX < fLeft)
				vPos.x += fTargetX - fLeft;
			else if (fTargetX > fRight)
				vPos.x += fTargetX - fRight;

			Clamp();
		}

		/* 처음 위치: 대상이 화면 가운데에 오게 놓고 맵 범위로 막는다 (레벨 시작·순간 이동) */
		void Snap(f32_t fTargetX)
		{
			vPos.x = fTargetX - Get_ViewWidth() * 0.5f;
			Clamp();
		}

		void Clamp()
		{
			const f32_t fViewWidth = Get_ViewWidth();
			const f32_t fMapWidth = fMapRight - fMapLeft;
			if (fMapWidth <= fViewWidth)
			{
				vPos.x = fMapLeft - (fViewWidth - fMapWidth) * 0.5f;
				return;
			}

			if (vPos.x < fMapLeft)
				vPos.x = fMapLeft;
			if (vPos.x > fMapRight - fViewWidth)
				vPos.x = fMapRight - fViewWidth;
		}

		/* 그릴 때 쓰는 위치: 월드 정수 픽셀 (1배 렌더 타깃에서 스프라이트 픽셀이 텍셀에 딱 맞게) */
		float2_t Get_SnappedPos() const
		{
			/* 흔들려도 맵 밖은 보이지 않게: 맵 끝을 넘는 만큼 안쪽으로 반사한다 (잘라내면 끝에서 흔들림이 절반으로 줄어듦) */
			f32_t fX = vPos.x + vShakeOffset.x;
			const f32_t fViewWidth = Get_ViewWidth();
			if (fMapRight - fMapLeft > fViewWidth)
			{
				const f32_t fMaxX = fMapRight - fViewWidth;
				if (fX < fMapLeft)		fX = fMapLeft + (fMapLeft - fX);
				else if (fX > fMaxX)	fX = fMaxX - (fX - fMaxX);
			}
			return float2_t(roundf(fX), roundf(vPos.y + vShakeOffset.y));
		}

		/* 월드 → 화면 픽셀 (디버그 그리기 등 뷰·투영 행렬을 거치지 않는 곳에서 사용) */
		float2_t To_Screen(f32_t fWorldX, f32_t fWorldY) const
		{
			const float2_t vSnapped = Get_SnappedPos();
			return float2_t((fWorldX - vSnapped.x) * Get_ScaleX(), (fWorldY - vSnapped.y) * Get_ScaleY());
		}
	} CAMERA2D;
}

#endif // Camera2D_h__
