#pragma once

#include "Engine_Defines.h"

NS_BEGIN(Engine)

class CInput_Device final
{
private:
	CInput_Device();

public:
	~CInput_Device();

public:
	int8_t Get_DIKeyState(uint8_t byKeyID)
	{
		return m_byKeyState[byKeyID];
	}

	/* 누르고 있는 중 / 이번 프레임에 눌림 / 이번 프레임에 뗌 */
	bool_t Key_Pressing(uint8_t byKeyID) const { return (m_byKeyState[byKeyID] & 0x80) != 0; }
	bool_t Key_Down(uint8_t byKeyID) const { return (m_byKeyState[byKeyID] & 0x80) && !(m_byPrevKeyState[byKeyID] & 0x80); }
	bool_t Key_Up(uint8_t byKeyID) const { return !(m_byKeyState[byKeyID] & 0x80) && (m_byPrevKeyState[byKeyID] & 0x80); }

	int8_t Get_DIMouseState(DIM eMouse)
	{
		return m_tMouseState.rgbButtons[ETOUI(eMouse)];
	}

	/* 마우스 버튼: 누르고 있는 중 / 이번 프레임에 눌림 / 이번 프레임에 뗌 */
	bool_t Mouse_Pressing(DIM eMouse) const { return (m_tMouseState.rgbButtons[ETOUI(eMouse)] & 0x80) != 0; }
	bool_t Mouse_Down(DIM eMouse) const { return (m_tMouseState.rgbButtons[ETOUI(eMouse)] & 0x80) && !(m_tPrevMouseState.rgbButtons[ETOUI(eMouse)] & 0x80); }
	bool_t Mouse_Up(DIM eMouse) const { return !(m_tMouseState.rgbButtons[ETOUI(eMouse)] & 0x80) && (m_tPrevMouseState.rgbButtons[ETOUI(eMouse)] & 0x80); }
	/* 커서 위치 (창 클라이언트 좌표, 픽셀). DirectInput 마우스는 이동량만 주므로 위치는 Win32 커서에서 읽는다 */
	float2_t Get_MousePos() const { return m_vMousePos; }
	void Get_ClientSize(int32_t& iOutWidth, int32_t& iOutHeight) const;

	HWND Get_hWnd() const { return m_hWnd; }

	int32_t Get_DIMouseMove(DIMM eMouseState)
	{
		return *((reinterpret_cast<int32_t*>(&m_tMouseState)) + ETOUI(eMouseState));
	}

	bool_t Is_CursorLocked() const
	{
		return m_isCursorLocked;
	}

public:
	HRESULT Initialize(HINSTANCE hInst, HWND hWnd);
	void Update();
	void Set_CursorLock(bool_t isLocked);
	/* 다른 입력 소비자(디버그 도구 창 등)가 키보드/마우스를 쓰는 중이면 게임에는 입력을 비워서 준다.
	   다음 Update부터 적용 (도구는 렌더 중에 판단하므로 한 프레임 뒤가 자연스럽다) */
	void Set_InputCapture(bool_t isKeyboardCaptured, bool_t isMouseCaptured)
	{
		m_isKeyboardCaptured = isKeyboardCaptured;
		m_isMouseCaptured = isMouseCaptured;
	}

private:
	ComPtr<IDirectInput8>			m_pInputSDK = { nullptr };

private:
	ComPtr<IDirectInputDevice8>		m_pKeyBoard = { nullptr };
	ComPtr<IDirectInputDevice8>		m_pMouse = { nullptr };

private:
	HWND					m_hWnd = { nullptr };
	int8_t					m_byKeyState[256] = {};
	int8_t					m_byPrevKeyState[256] = {};
	DIMOUSESTATE			m_tMouseState = {};
	DIMOUSESTATE			m_tPrevMouseState = {};
	float2_t				m_vMousePos = {};
	bool_t					m_isKeyboardCaptured = { false };
	bool_t					m_isMouseCaptured = { false };
	bool_t					m_isCursorLocked = { true };

public:
	static unique_ptr<CInput_Device> Create(HINSTANCE hInst, HWND hWnd);
};

NS_END