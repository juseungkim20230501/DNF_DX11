#pragma once

#include "Prototype_Manager.h"

NS_BEGIN(Engine)

/* 받은 패킷 (정의는 PacketAssembler.h). 함수 인자로만 쓰므로 선언만 */
typedef struct tagNetPacket NET_PACKET;

class ENGINE_DLL CGameInstance final
{
	DECLARE_SINGLETON(CGameInstance)

public:
	CGameInstance();

private:
	~CGameInstance();

public:
	float2_t Get_ViewportSize() { return m_vViewportDesc; }

	/* 난수 (메인 스레드 전용, 엔진이 생성기 하나를 들고 있다)
	   Random: [최소, 최대) 실수 / Random_Int: [최소, 최대] 정수 / Random_Chance: 확률 p로 true */
	f32_t Random(f32_t fMin = 0.f, f32_t fMax = 1.f);
	f32_t Random(const f32_t (&Range)[2]) { return Random(Range[0], max(Range[0], Range[1])); }
	int32_t Random_Int(int32_t iMin, int32_t iMax);
	bool_t Random_Chance(f32_t fProbability) { return Random() < fProbability; }

public:
	HRESULT Initialize_Engine(const ENGINE_DESC& EngineDesc, ComPtr<ID3D11Device>& pOutDevice, ComPtr<ID3D11DeviceContext>& pOutContext);
	void Update_Engine(f32_t fTimeDelta);
	HRESULT Render_Begin(const float4_t* pClearColor);
	HRESULT Render();
	HRESULT Render_End();
	HRESULT Clear_Resources(uint32_t iClearLevelID);

public: /* For.Input_Device */
	int8_t Get_DIKeyState(uint8_t byKeyID);
	bool_t Key_Pressing(uint8_t byKeyID);
	bool_t Key_Down(uint8_t byKeyID);
	bool_t Key_Up(uint8_t byKeyID);
	int8_t Get_DIMouseState(DIM eMouse);
	int32_t Get_DIMouseMove(DIMM eMouseState);
	bool_t Mouse_Pressing(DIM eMouse);
	bool_t Mouse_Down(DIM eMouse);
	bool_t Mouse_Up(DIM eMouse);
	float2_t Get_MousePos();		/* 창 클라이언트 좌표 (픽셀) */
	void Get_ClientSize(int32_t& iOutWidth, int32_t& iOutHeight);
	void Set_InputCapture(bool_t isKeyboardCaptured, bool_t isMouseCaptured);
	HWND Get_hWnd() const;

public: /* For. Timer_Manager */
	f32_t Get_TimeDelta(const wstring_t& strTimerTag);
	HRESULT Add_Timer(const wstring_t& strTimerTag);
	void Update_TimeDelta(const wstring_t& strTimerTag);

public: /* For. Level_Manager */
	HRESULT Change_Level(uint32_t iCurrentLevelID, unique_ptr<class CLevel> pNewLevel);

public: /* For. Prototype_Manager (Add는 로더 스레드, Clone은 메인 스레드에서 동시에 불러도 된다) */
	HRESULT Add_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, unique_ptr<class CPrototype> pPrototype);
	bool_t Has_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag);
	shared_ptr<CPrototype> Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg = nullptr);

public: /* For. Object_Mananger */
	shared_ptr<CComponent> Get_Component(uint32_t iLevelIndex, const wstring_t& strLayerTag, const wstring_t& strComponentTag, uint32_t iIndex);
	const list<shared_ptr<class CGameObject>>& Get_GameObjects_in_Layer(uint32_t iLevelIndex, const wstring_t& strLayerTag);
	HRESULT Add_GameObject_to_Layer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, void* pArg = nullptr, shared_ptr<class CGameObject>* ppOut = nullptr);
	HRESULT Remove_GameObject_from_Layer(uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, const shared_ptr<CGameObject>& pGameObject);

public: /* For. Renderer */
	HRESULT Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<class CGameObject> pRenderObject);
	void Add_Sprite(const SPRITE_DESC& SpriteDesc);
	uint32_t Get_NumSprites();
	uint32_t Get_NumSpriteDrawCalls();
	HRESULT Set_PixelScreen(uint32_t iWidth, uint32_t iHeight);
	/* 그려지는 화면 크기 = 월드가 1배로 그려지는 렌더 타깃 (2D에서는 보이는 월드 크기 = UI 픽셀 크기). 픽셀 화면이 꺼져 있으면 창 크기 */
	float2_t Get_PixelScreenSize();
#ifdef _DEBUG
	HRESULT Add_DebugComponent(shared_ptr<class CComponent> pDebugComponent);
#endif

public: /* For. Network (메인 스레드 전용. 수신은 CNetClient 내부 스레드가 하고 여기서는 큐에서 꺼내기만 함) */
	HRESULT Net_Connect(const string& strIP, uint16_t iPort);
	void Net_Disconnect();
	bool_t Net_Send(const void* pPacket, uint32_t iSize);
	void Net_PopPackets(vector<NET_PACKET>& Out);
	NET_STATE Get_NetState() const;

public: /* For. Sound_Manager (Load_SoundBank는 로더 스레드에서도 된다. 나머지는 메인 스레드) */
	HRESULT Load_SoundBank(const wstring_t& strJsonPath, const string& strFolder);
	bool_t Has_Sound(const string& strTag) const;
	void Play_Sound(const string& strTag, f32_t fVolume = 1.f, f32_t fPan = 0.f);
	/* 월드 x에서 나는 소리: 화면 가운데 기준 좌우 팬, 화면 밖이면 작게 (2D 횡스크롤용 "3D" 사운드) */
	void Play_Sound_At(const string& strTag, f32_t fWorldX, f32_t fVolume = 1.f);
	void Stop_Sound(const string& strTag);
	void Play_BGM(const string& strTag, f32_t fFadeTime = 1.f);
	void Stop_BGM(f32_t fFadeTime = 1.f);
	void Stop_All_Sounds();
	void Set_SoundVolume(SOUND_GROUP eGroup, f32_t fVolume);
	f32_t Get_SoundVolume(SOUND_GROUP eGroup) const;
	uint32_t Get_NumPlayingSounds() const;

public: /* For. PipeLine */
	void Set_Transform(D3DTS eType, fmatrix_t TransformMatrix);
	const float4_t* Get_CamPosition();
	const float4x4_t* Get_Transform(D3DTS eType);
	const float4x4_t* Get_InverseTransform(D3DTS eType);
	bool_t World_To_Screen(const float3_t& vWorldPos, float2_t& vOutScreenPos);
	HRESULT Bind_Transform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType);

private:
	unique_ptr<class CTimer_Manager> m_pTimer_Manager = { nullptr };
	unique_ptr<class CGraphic_Device> m_pGraphic_Device = { nullptr };
	unique_ptr<class CInput_Device> m_pInput_Device = { nullptr };
	unique_ptr<class CLevel_Manager> m_pLevel_Manager = { nullptr };
	unique_ptr<class CPrototype_Manager> m_pPrototype_Manager = { nullptr };
	unique_ptr<class CObject_Manager> m_pObject_Manager = { nullptr };
	unique_ptr<class CRenderer> m_pRenderer = { nullptr };
	unique_ptr<class CPipeLine> m_pPipeLine = { nullptr };
	unique_ptr<class CNetClient> m_pNetClient = { nullptr };
	unique_ptr<class CSound_Manager> m_pSound_Manager = { nullptr };

private:
	float2_t m_vViewportDesc = {};
	mt19937 m_Random{ random_device{}() };

public:
	void Release_Engine();
};

NS_END
