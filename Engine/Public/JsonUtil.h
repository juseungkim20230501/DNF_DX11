#pragma once

/* JSON 읽기·쓰기 도우미 (nlohmann/json 3.11.3).
   - nlohmann 헤더는 이 파일에서만 포함한다: 디버그 빌드의 `#define new DBG_NEW`(메모리 누수 추적)가
     nlohmann 안의 placement new를 망가뜨리므로 포함하는 동안만 풀었다가 다시 건다
   - 파일 열기 → 파싱 → 실패 검사를 한 함수로 (파일이 없거나 깨지면 false, 예외 없음)
   - 배열 → float2·float4·[최소, 최대] 변환 (데이터 파일마다 같은 모양을 쓴다) */

#include "Engine_Defines.h"

#undef new
#include "nlohmann/json.hpp"
#ifdef _DEBUG
#define new DBG_NEW
#endif

NS_BEGIN(Engine)

using json_t = nlohmann::json;
using ordered_json_t = nlohmann::ordered_json;		/* 저장할 때 키 순서를 지키고 싶으면 (에디터가 다시 쓰는 파일) */

/* 파일을 읽어 Out에 넣는다. isObjectOnly면 최상위가 객체({ })일 때만 성공 */
template<typename JSON = json_t>
bool_t Json_Load(const wstring_t& strFilePath, JSON& Out, bool_t isObjectOnly = true)
{
	ifstream File(strFilePath);
	if (!File.is_open())
		return false;

	JSON Json = JSON::parse(File, nullptr, false);
	if (Json.is_discarded() || (isObjectOnly && !Json.is_object()))
		return false;

	Out = move(Json);
	return true;
}

/* 경로를 UTF-8 문자열로 주는 판 */
template<typename JSON = json_t>
bool_t Json_Load(const string& strFilePath, JSON& Out, bool_t isObjectOnly = true)
{
	return Json_Load(To_Wide(strFilePath), Out, isObjectOnly);
}

/* 들여쓰기 iIndent칸으로 저장 */
template<typename JSON>
HRESULT Json_Save(const wstring_t& strFilePath, const JSON& Json, int32_t iIndent = 2)
{
	ofstream File(strFilePath);
	if (!File.is_open())
		return E_FAIL;

	File << Json.dump(iIndent);
	return File.good() ? S_OK : E_FAIL;
}

template<typename JSON>
HRESULT Json_Save(const string& strFilePath, const JSON& Json, int32_t iIndent = 2)
{
	return Json_Save(To_Wide(strFilePath), Json, iIndent);
}

/* Json[pKey]가 길이 N 이상인 숫자 배열이면 Out에 넣고 true. 아니면 Out을 그대로 두고 false (기본값 유지) */
template<typename JSON>
bool_t Json_ReadArray(const JSON& Json, const char* pKey, f32_t* pOut, size_t iCount)
{
	auto iter = Json.find(pKey);
	if (iter == Json.end() || !iter->is_array() || iter->size() < iCount)
		return false;

	for (size_t i = 0; i < iCount; ++i)
	{
		if (!(*iter)[i].is_number())
			return false;
	}
	for (size_t i = 0; i < iCount; ++i)
		pOut[i] = (*iter)[i].template get<f32_t>();
	return true;
}

/* [최소, 최대] 같은 두 칸 배열 */
template<typename JSON>
bool_t Json_ReadRange(const JSON& Json, const char* pKey, f32_t (&Out)[2])
{
	return Json_ReadArray(Json, pKey, Out, 2);
}

template<typename JSON>
bool_t Json_ReadFloat2(const JSON& Json, const char* pKey, float2_t& Out)
{
	f32_t fValues[2] = { Out.x, Out.y };
	if (!Json_ReadArray(Json, pKey, fValues, 2))
		return false;
	Out = float2_t(fValues[0], fValues[1]);
	return true;
}

template<typename JSON>
bool_t Json_ReadFloat3(const JSON& Json, const char* pKey, float3_t& Out)
{
	f32_t fValues[3] = { Out.x, Out.y, Out.z };
	if (!Json_ReadArray(Json, pKey, fValues, 3))
		return false;
	Out = float3_t(fValues[0], fValues[1], fValues[2]);
	return true;
}

template<typename JSON>
bool_t Json_ReadFloat4(const JSON& Json, const char* pKey, float4_t& Out)
{
	f32_t fValues[4] = { Out.x, Out.y, Out.z, Out.w };
	if (!Json_ReadArray(Json, pKey, fValues, 4))
		return false;
	Out = float4_t(fValues[0], fValues[1], fValues[2], fValues[3]);
	return true;
}

NS_END
