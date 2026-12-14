#include "Input_Device.h"

CInput_Device::CInput_Device()
{
	ZeroMemory(m_byKeyState, sizeof(m_byKeyState));
}

CInput_Device::~CInput_Device()
{
}

HRESULT CInput_Device::Initialize(HINSTANCE hInst, HWND hWnd)
{
	m_hWnd = hWnd;

	if (FAILED(DirectInput8Create(hInst,
		DIRECTINPUT_VERSION,
		IID_IDirectInput8,
		(void**)&m_pInputSDK,
		NULL)))
		return E_FAIL;

	if (FAILED(m_pInputSDK->CreateDevice(GUID_SysKeyboard, &m_pKeyBoard, nullptr)))
		return E_FAIL;

	m_pKeyBoard->SetDataFormat(&c_dfDIKeyboard);

	m_pKeyBoard->SetCooperativeLevel(hWnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE);

	m_pKeyBoard->Acquire();


	if (FAILED(m_pInputSDK->CreateDevice(GUID_SysMouse, &m_pMouse, nullptr)))
		return E_FAIL;


	m_pMouse->SetDataFormat(&c_dfDIMouse);

	m_pMouse->SetCooperativeLevel(hWnd, DISCL_BACKGROUND | DISCL_NONEXCLUSIVE);

	m_pMouse->Acquire();


	return S_OK;
}

void CInput_Device::Update()
{
	memcpy(m_byPrevKeyState, m_byKeyState, sizeof(m_byKeyState));
	m_tPrevMouseState = m_tMouseState;

	/* BACKGROUND 모드라 창이 비활성이어도 입력이 들어온다.
	   창을 두 개 띄우는 경우(네트워크 테스트)를 위해 포커스가 없으면 입력을 비운다. */
	if (GetForegroundWindow() != m_hWnd)
	{
		ZeroMemory(m_byKeyState, sizeof(m_byKeyState));
		ZeroMemory(&m_tMouseState, sizeof(m_tMouseState));
		return;
	}

	m_pKeyBoard->GetDeviceState(256, m_byKeyState);
	m_pMouse->GetDeviceState(sizeof(m_tMouseState), &m_tMouseState);

	::POINT ptCursor{};
	GetCursorPos(&ptCursor);
	ScreenToClient(m_hWnd, &ptCursor);
	m_vMousePos = float2_t(static_cast<f32_t>(ptCursor.x), static_cast<f32_t>(ptCursor.y));

	/* 도구가 잡고 있는 입력은 게임에 주지 않는다 (이전 상태는 위에서 복사했으므로 누르던 키는 "뗌"으로 보인다) */
	if (m_isKeyboardCaptured)
		ZeroMemory(m_byKeyState, sizeof(m_byKeyState));
	if (m_isMouseCaptured)
	{
		ZeroMemory(&m_tMouseState, sizeof(m_tMouseState));
		m_vMousePos = float2_t(-1.f, -1.f);
	}
}

void CInput_Device::Get_ClientSize(int32_t& iOutWidth, int32_t& iOutHeight) const
{
	RECT rcClient{};
	GetClientRect(m_hWnd, &rcClient);
	iOutWidth = rcClient.right - rcClient.left;
	iOutHeight = rcClient.bottom - rcClient.top;
}

void CInput_Device::Set_CursorLock(bool_t isLocked)
{
	m_isCursorLocked = isLocked;

	ShowCursor(!isLocked);

	if (false == isLocked)
	{
		ClipCursor(nullptr);
		return;
	}

	RECT rcClient;
	GetClientRect(m_hWnd, &rcClient);

	::POINT ptCenter = { (rcClient.right - rcClient.left) / 2, (rcClient.bottom - rcClient.top) / 2 };
	ClientToScreen(m_hWnd, &ptCenter);

	RECT rcClip = { ptCenter.x, ptCenter.y, ptCenter.x, ptCenter.y };
	ClipCursor(&rcClip);
}

unique_ptr<CInput_Device> CInput_Device::Create(HINSTANCE hInst, HWND hWnd)
{
	auto pInstance = unique_ptr<CInput_Device>(new CInput_Device());

	if (FAILED(pInstance->Initialize(hInst, hWnd)))
	{
		MSG_BOX("Failed to Created: CInput_Device");
		return nullptr;
	}

	return pInstance;
}