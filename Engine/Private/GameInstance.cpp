#include "GameInstance.h"

#include "Graphic_Device.h"
#include "Input_Device.h"
#include "Timer_Manager.h"
#include "Level_Manager.h"
#include "Prototype_Manager.h"
#include "Object_Manager.h"
#include "Renderer.h"
#include "PipeLine.h"
#include "NetClient.h"
#include "Sound_Manager.h"

CGameInstance::CGameInstance()
{
}

CGameInstance::~CGameInstance()
{
}

f32_t CGameInstance::Random(f32_t fMin, f32_t fMax)
{
	if (fMax <= fMin)
		return fMin;
	return uniform_real_distribution<f32_t>(fMin, fMax)(m_Random);
}

int32_t CGameInstance::Random_Int(int32_t iMin, int32_t iMax)
{
	if (iMax <= iMin)
		return iMin;
	return uniform_int_distribution<int32_t>(iMin, iMax)(m_Random);
}

HRESULT CGameInstance::Initialize_Engine(const ENGINE_DESC& EngineDesc, ComPtr<ID3D11Device>& pOutDevice, ComPtr<ID3D11DeviceContext>& pOutContext)
{
	m_vViewportDesc = float2_t(static_cast<f32_t>(EngineDesc.iWinSizeX), static_cast<f32_t>(EngineDesc.iWinSizeY));

	m_pGraphic_Device = CGraphic_Device::Create(EngineDesc.hWnd, EngineDesc.eWinMode, EngineDesc.iWinSizeX, EngineDesc.iWinSizeY, pOutDevice, pOutContext);
	if (!m_pGraphic_Device)
		return E_FAIL;

	m_pInput_Device = CInput_Device::Create(EngineDesc.hInst, EngineDesc.hWnd);
	if (!m_pInput_Device)
		return E_FAIL;

	m_pRenderer = CRenderer::Create(pOutDevice, pOutContext);
	if (!m_pRenderer)
		return E_FAIL;

	m_pTimer_Manager = CTimer_Manager::Create();
	if (!m_pTimer_Manager)
		return E_FAIL;

	m_pPrototype_Manager = CPrototype_Manager::Create(EngineDesc.iNumLevels);
	if (!m_pPrototype_Manager)
		return E_FAIL;

	m_pObject_Manager = CObject_Manager::Create(EngineDesc.iNumLevels);
	if (!m_pObject_Manager)
		return E_FAIL;

	m_pLevel_Manager = CLevel_Manager::Create();
	if (!m_pLevel_Manager)
		return E_FAIL;

	m_pPipeLine = CPipeLine::Create();
	if (!m_pPipeLine)
		return E_FAIL;

	/* 만들기만 하고 접속은 Client가 Net_Connect로 (서버가 없어도 게임은 오프라인으로 돈다) */
	m_pNetClient = CNetClient::Create();
	if (!m_pNetClient)
		return E_FAIL;

	m_pSound_Manager = CSound_Manager::Create();
	if (!m_pSound_Manager)
		return E_FAIL;

	return S_OK;
}

void CGameInstance::Update_Engine(f32_t fTimeDelta)
{
	m_pInput_Device->Update();

	m_pObject_Manager->Priority_Update(fTimeDelta);

	m_pPipeLine->Update();

	m_pObject_Manager->Update(fTimeDelta);
	m_pObject_Manager->Late_Update(fTimeDelta);

	m_pLevel_Manager->Update(fTimeDelta);

	/* 이번 프레임에 요청된 소리·배경음 페이드를 FMOD에 반영 */
	m_pSound_Manager->Update(fTimeDelta);
}

HRESULT CGameInstance::Render_Begin(const float4_t* pClearColor)
{
	if (FAILED(m_pGraphic_Device->Clear_BackBuffer_View(pClearColor)))
		return E_FAIL;

	if (FAILED(m_pGraphic_Device->Clear_DepthStencil_View()))
		return E_FAIL;

	return S_OK;
}

HRESULT CGameInstance::Render()
{
	if (FAILED(m_pRenderer->Draw()))
		return E_FAIL;

	if (FAILED(m_pLevel_Manager->Render()))
		return E_FAIL;

	return S_OK;
}

HRESULT CGameInstance::Render_End()
{
	return m_pGraphic_Device->Present();
}

HRESULT CGameInstance::Clear_Resources(uint32_t iClearLevelID)
{
	if (FAILED(m_pObject_Manager->Clear(iClearLevelID)))
		return E_FAIL;

	if (FAILED(m_pPrototype_Manager->Clear(iClearLevelID)))
		return E_FAIL;

	return S_OK;
}

int8_t CGameInstance::Get_DIKeyState(uint8_t byKeyID)
{
	return m_pInput_Device->Get_DIKeyState(byKeyID);
}

bool_t CGameInstance::Key_Pressing(uint8_t byKeyID)
{
	return m_pInput_Device->Key_Pressing(byKeyID);
}

bool_t CGameInstance::Key_Down(uint8_t byKeyID)
{
	return m_pInput_Device->Key_Down(byKeyID);
}

bool_t CGameInstance::Key_Up(uint8_t byKeyID)
{
	return m_pInput_Device->Key_Up(byKeyID);
}

int8_t CGameInstance::Get_DIMouseState(DIM eMouse)
{
	return m_pInput_Device->Get_DIMouseState(eMouse);
}

int32_t CGameInstance::Get_DIMouseMove(DIMM eMouseState)
{
	return m_pInput_Device->Get_DIMouseMove(eMouseState);
}

bool_t CGameInstance::Mouse_Pressing(DIM eMouse)
{
	return m_pInput_Device->Mouse_Pressing(eMouse);
}

bool_t CGameInstance::Mouse_Down(DIM eMouse)
{
	return m_pInput_Device->Mouse_Down(eMouse);
}

bool_t CGameInstance::Mouse_Up(DIM eMouse)
{
	return m_pInput_Device->Mouse_Up(eMouse);
}

float2_t CGameInstance::Get_MousePos()
{
	return m_pInput_Device->Get_MousePos();
}

void CGameInstance::Get_ClientSize(int32_t& iOutWidth, int32_t& iOutHeight)
{
	m_pInput_Device->Get_ClientSize(iOutWidth, iOutHeight);
}

void CGameInstance::Set_InputCapture(bool_t isKeyboardCaptured, bool_t isMouseCaptured)
{
	m_pInput_Device->Set_InputCapture(isKeyboardCaptured, isMouseCaptured);
}

HWND CGameInstance::Get_hWnd() const
{
	return m_pInput_Device ? m_pInput_Device->Get_hWnd() : nullptr;
}

f32_t CGameInstance::Get_TimeDelta(const wstring_t& strTimerTag)
{
	return m_pTimer_Manager->Get_TimeDelta(strTimerTag);
}

HRESULT CGameInstance::Add_Timer(const wstring_t& strTimerTag)
{
	return m_pTimer_Manager->Add_Timer(strTimerTag);
}

void CGameInstance::Update_TimeDelta(const wstring_t& strTimerTag)
{
	m_pTimer_Manager->Update_TimeDelta(strTimerTag);
}

HRESULT CGameInstance::Change_Level(uint32_t iCurrentLevelID, unique_ptr<class CLevel> pNewLevel)
{
	return m_pLevel_Manager->Change_Level(iCurrentLevelID, move(pNewLevel));
}

HRESULT CGameInstance::Add_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, unique_ptr<class CPrototype> pPrototype)
{
	return m_pPrototype_Manager->Add_Prototype(iLevelIndex, strPrototypeTag, move(pPrototype));
}

bool_t CGameInstance::Has_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag)
{
	return m_pPrototype_Manager->Has_Prototype(iLevelIndex, strPrototypeTag);
}

shared_ptr<CPrototype> CGameInstance::Clone_Prototype(uint32_t iLevelIndex, const wstring_t& strPrototypeTag, void* pArg)
{
	return m_pPrototype_Manager->Clone_Prototype(iLevelIndex, strPrototypeTag, pArg);
}

shared_ptr<CComponent> CGameInstance::Get_Component(uint32_t iLevelIndex, const wstring_t& strLayerTag, const wstring_t& strComponentTag, uint32_t iIndex)
{
	return m_pObject_Manager->Get_Component(iLevelIndex, strLayerTag, strComponentTag, iIndex);
}

const list<shared_ptr<CGameObject>>& CGameInstance::Get_GameObjects_in_Layer(uint32_t iLevelIndex, const wstring_t& strLayerTag)
{
	return m_pObject_Manager->Get_GameObjects_in_Layer(iLevelIndex, strLayerTag);
}

HRESULT CGameInstance::Add_GameObject_to_Layer(uint32_t iPrototypeLevelIndex, const wstring_t& strPrototypeTag, uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, void* pArg, shared_ptr<CGameObject>* ppOut)
{
	return m_pObject_Manager->Add_GameObject_to_Layer(iPrototypeLevelIndex, strPrototypeTag, iLayerLevelIndex, strLayerTag, pArg, ppOut);
}

HRESULT CGameInstance::Remove_GameObject_from_Layer(uint32_t iLayerLevelIndex, const wstring_t& strLayerTag, const shared_ptr<CGameObject>& pGameObject)
{
	return m_pObject_Manager->Remove_GameObject_from_Layer(iLayerLevelIndex, strLayerTag, pGameObject);
}

HRESULT CGameInstance::Add_RenderObject(RENDERGROUP eRenderGroupID, shared_ptr<class CGameObject> pRenderObject)
{
	return m_pRenderer->Add_RenderObject(eRenderGroupID, pRenderObject);
}

void CGameInstance::Add_Sprite(const SPRITE_DESC& SpriteDesc)
{
	m_pRenderer->Add_Sprite(SpriteDesc);
}

uint32_t CGameInstance::Get_NumSprites()
{
	return m_pRenderer->Get_NumSprites();
}

uint32_t CGameInstance::Get_NumSpriteDrawCalls()
{
	return m_pRenderer->Get_NumSpriteDrawCalls();
}

HRESULT CGameInstance::Set_PixelScreen(uint32_t iWidth, uint32_t iHeight)
{
	return m_pRenderer->Set_PixelScreen(iWidth, iHeight);
}

float2_t CGameInstance::Get_PixelScreenSize()
{
	uint32_t iWidth = {}, iHeight = {};
	if (!m_pRenderer->Get_PixelScreen(iWidth, iHeight))
		return m_vViewportDesc;
	return float2_t(static_cast<f32_t>(iWidth), static_cast<f32_t>(iHeight));
}

#ifdef _DEBUG
HRESULT CGameInstance::Add_DebugComponent(shared_ptr<class CComponent> pDebugComponent)
{
	return m_pRenderer->Add_DebugComponent(pDebugComponent);
}
#endif

void CGameInstance::Set_Transform(D3DTS eType, fmatrix_t TransformMatrix)
{
	m_pPipeLine->Set_Transform(eType, TransformMatrix);
}

const float4_t* CGameInstance::Get_CamPosition()
{
	return m_pPipeLine->Get_CamPosition();
}

const float4x4_t* CGameInstance::Get_Transform(D3DTS eType)
{
	return m_pPipeLine->Get_Transform(eType);
}

const float4x4_t* CGameInstance::Get_InverseTransform(D3DTS eType)
{
	return m_pPipeLine->Get_InverseTransform(eType);
}

bool_t CGameInstance::World_To_Screen(const float3_t& vWorldPos, float2_t& vOutScreenPos)
{
	return m_pPipeLine->World_To_Screen(vWorldPos, m_vViewportDesc, vOutScreenPos);
}

HRESULT CGameInstance::Bind_Transform(shared_ptr<class CShader> pShader, const char_t* pConstantName, D3DTS eType)
{
	return m_pPipeLine->Bind_Transform(pShader, pConstantName, eType);
}

HRESULT CGameInstance::Net_Connect(const string& strIP, uint16_t iPort)
{
	return m_pNetClient->Connect(strIP, iPort);
}

void CGameInstance::Net_Disconnect()
{
	m_pNetClient->Disconnect();
}

bool_t CGameInstance::Net_Send(const void* pPacket, uint32_t iSize)
{
	return m_pNetClient->Send(pPacket, iSize);
}

void CGameInstance::Net_PopPackets(vector<NET_PACKET>& Out)
{
	m_pNetClient->Pop_Packets(Out);
}

NET_STATE CGameInstance::Get_NetState() const
{
	return m_pNetClient ? m_pNetClient->Get_State() : NET_STATE::IDLE;
}

HRESULT CGameInstance::Load_SoundBank(const wstring_t& strJsonPath, const string& strFolder)
{
	return m_pSound_Manager->Load_SoundBank(strJsonPath, strFolder);
}

bool_t CGameInstance::Has_Sound(const string& strTag) const
{
	return m_pSound_Manager->Has_Sound(strTag);
}

void CGameInstance::Play_Sound(const string& strTag, f32_t fVolume, f32_t fPan)
{
	m_pSound_Manager->Play_Sound(strTag, fVolume, fPan);
}

void CGameInstance::Play_Sound_At(const string& strTag, f32_t fWorldX, f32_t fVolume)
{
	/* 카메라 위치 = 보이는 화면 왼쪽 끝 (VIEW = 평행이동 -x) */
	constexpr f32_t MAX_PAN = 0.7f;			/* 끝까지 한쪽으로 몰면 어색해서 조금 남긴다 */
	const f32_t fHalf = max(1.f, Get_PixelScreenSize().x * 0.5f);
	const f32_t fOffset = (fWorldX - (Get_CamPosition()->x + fHalf)) / fHalf;	/* 화면 끝 = ±1 */
	const f32_t fOutside = max(0.f, fabsf(fOffset) - 1.f);					/* 화면 밖으로 나간 정도 */
	m_pSound_Manager->Play_Sound(strTag, fVolume * max(0.3f, 1.f - fOutside), clamp(fOffset, -1.f, 1.f) * MAX_PAN);
}

void CGameInstance::Stop_Sound(const string& strTag)
{
	m_pSound_Manager->Stop_Sound(strTag);
}

void CGameInstance::Play_BGM(const string& strTag, f32_t fFadeTime)
{
	m_pSound_Manager->Play_BGM(strTag, fFadeTime);
}

void CGameInstance::Stop_BGM(f32_t fFadeTime)
{
	m_pSound_Manager->Stop_BGM(fFadeTime);
}

void CGameInstance::Stop_All_Sounds()
{
	m_pSound_Manager->Stop_All_Sounds();
}

void CGameInstance::Set_SoundVolume(SOUND_GROUP eGroup, f32_t fVolume)
{
	m_pSound_Manager->Set_Volume(eGroup, fVolume);
}

f32_t CGameInstance::Get_SoundVolume(SOUND_GROUP eGroup) const
{
	return m_pSound_Manager->Get_Volume(eGroup);
}

uint32_t CGameInstance::Get_NumPlayingSounds() const
{
	return m_pSound_Manager->Get_NumPlaying();
}

void CGameInstance::Release_Engine()
{
	/* 네트워크 먼저: 수신 스레드를 끝내고(join) 나서 나머지를 정리한다 */
	m_pNetClient.reset();
	m_pSound_Manager.reset();
	m_pPipeLine.reset();
	m_pRenderer.reset();
	m_pObject_Manager.reset();
	m_pPrototype_Manager.reset();
	m_pLevel_Manager.reset();
	m_pTimer_Manager.reset();
	m_pInput_Device.reset();
	m_pGraphic_Device.reset();
}
