#ifndef Engine_Function_h__
#define Engine_Function_h__

#include "Engine_Typedef.h"

namespace Engine
{
	// 템플릿은 기능의 정해져있으나 자료형은 정해져있지 않은 것
	// 기능을 인스턴스화 하기 위하여 만들어두는 틀

	template<typename T>
	void	Safe_Delete(T& Pointer)
	{
		if (nullptr != Pointer)
		{
			delete Pointer;
			Pointer = nullptr;
		}
	}

	template<typename T>
	void	Safe_Delete_Array(T& Pointer)
	{
		if (nullptr != Pointer)
		{
			delete [] Pointer;
			Pointer = nullptr;
		}
	}

	template<typename T>
	uint32_t Safe_AddRef(T& Instance)
	{
		uint32_t iRefCnt = 0;

		if (nullptr != Instance)
			iRefCnt = Instance->AddRef();

		return iRefCnt;
	}

	template<typename T>
	uint32_t Safe_Release(T& Instance)
	{
		uint32_t		iRefCnt = 0;

		if (nullptr != Instance)
			iRefCnt = Instance->Release();

		return iRefCnt;
	}

	template<typename T>
	void Safe_Reset(T& Instance)
	{
		if (nullptr != Instance)
		{
			Instance.reset();
			Instance = nullptr;
		}
	}

	/* UTF-8 문자열(데이터 파일·패킷) → wide 문자열(Windows 경로·프로토타입 이름).
	   wstring(str.begin(), str.end())는 한 바이트씩 옮기므로 한글 같은 다바이트 문자가 깨진다 */
	inline wstring_t To_Wide(const string& strUTF8)
	{
		if (strUTF8.empty())
			return wstring_t();

		const int32_t iLength = MultiByteToWideChar(CP_UTF8, 0, strUTF8.data(), static_cast<int32_t>(strUTF8.size()), nullptr, 0);
		wstring_t strOut(static_cast<size_t>(iLength), L'\0');
		MultiByteToWideChar(CP_UTF8, 0, strUTF8.data(), static_cast<int32_t>(strUTF8.size()), strOut.data(), iLength);
		return strOut;
	}

	/* wide 문자열 → UTF-8 */
	inline string To_UTF8(const wstring_t& strWide)
	{
		if (strWide.empty())
			return string();

		const int32_t iLength = WideCharToMultiByte(CP_UTF8, 0, strWide.data(), static_cast<int32_t>(strWide.size()), nullptr, 0, nullptr, nullptr);
		string strOut(static_cast<size_t>(iLength), '\0');
		WideCharToMultiByte(CP_UTF8, 0, strWide.data(), static_cast<int32_t>(strWide.size()), strOut.data(), iLength, nullptr, nullptr);
		return strOut;
	}

	/* 점이 사각형 [왼쪽, 위, 오른쪽, 아래] 안인가 (경계 포함). 데이터 파일의 영역 배열(포탈·게이트 등)을 그대로 쓴다 */
	inline bool Is_InRect(const float (&Rect)[4], float fX, float fY)
	{
		return fX >= Rect[0] && fY >= Rect[1] && fX <= Rect[2] && fY <= Rect[3];
	}
}

#endif // Engine_Function_h__
