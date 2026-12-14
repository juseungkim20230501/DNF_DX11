#pragma once

#include <Windows.h>
#include <stdint.h>
#include <process.h>

#include "Client_Enum.h"

extern HINSTANCE g_hInst;
extern HWND g_hWnd;

namespace Client
{
	static const uint32_t g_iWinSizeX = { 1280 };
	static const uint32_t g_iWinSizeY = { 720 };

	/* 기본 화면 배율 1.2: 보이는 월드 = 1067 x 600 = 원작 와이드 화면 해상도, 맵 높이 600이 화면 세로에 꽉 찬다.
	   월드는 1067 x 600 렌더 타깃에 1배로 그리고 화면으로 확대한다 (Map 창에서 바꿔 볼 수 있음) */
	static const float g_fDefaultZoom = { 1.2f };

	/* 지금 레벨에서 캐릭터 발이 다닐 수 있는 바닥 범위. 필드 레벨이 시작할 때 레벨 데이터로 정한다 (메인 스레드에서만 읽고 씀) */
	inline float g_fFloorLeft = { 30.f };
	inline float g_fFloorRight = { 1250.f };
	inline float g_fFloorTop = { 420.f };
	inline float g_fFloorBottom = { 590.f };
}

using namespace std;
using namespace Client;