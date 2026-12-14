#include "MainApp.h"
#include "GameInstance.h"

#include "Level_Loading.h"
#include "NetSync.h"

#ifdef USE_IMGUI
#undef new
#include "imgui.h"
#include "imgui_impl_dx11.h"
#include "imgui_impl_win32.h"
#ifdef _DEBUG
#define new DBG_NEW
#endif
#endif

Client::CMainApp::CMainApp()
{
}

Client::CMainApp::~CMainApp()
{
    Free();
}

HRESULT CMainApp::Initiailize()
{
    ENGINE_DESC EngineDesc{};
    EngineDesc.hInst = g_hInst;
    EngineDesc.hWnd = g_hWnd;
    EngineDesc.eWinMode = WINMODE::WIN;
    EngineDesc.iNumLevels = ETOUI(LEVEL::END);
    EngineDesc.iWinSizeX = g_iWinSizeX;
    EngineDesc.iWinSizeY = g_iWinSizeY;

    if (FAILED(CGameInstance::Get().Initialize_Engine(EngineDesc, m_pDevice, m_pContext)))
        return E_FAIL;

#ifdef USE_IMGUI
    if (FAILED(Ready_ImGui()))
        return E_FAIL;
#endif

    /* 서버 접속 시작 (바로 돌아옴. 서버가 없으면 몇 초 뒤 오프라인으로 계속) */
    CNetSync::Get().Initialize();

    if (FAILED(Start_Level(LEVEL::SERIA)))
        return E_FAIL;

    return S_OK;
}

void CMainApp::Update(f32_t fTimeDelta)
{
    /* 프레임 시작에 받은 패킷을 먼저 처리 → 이번 프레임 게임 Update가 최신 정보를 본다 */
    CNetSync::Get().Update();

    CGameInstance::Get().Update_Engine(fTimeDelta);
}

HRESULT CMainApp::Render()
{
    float4_t vClearColor = { 0.f, 0.f, 0.f, 1.f };

    if (FAILED(CGameInstance::Get().Render_Begin(&vClearColor)))
        return E_FAIL;

#ifdef USE_IMGUI
    /* 레벨 Render() 안에서 ImGui 창을 띄울 수 있도록 프레임을 먼저 연다. */
    ImGui_ImplDX11_NewFrame();
    ImGui_ImplWin32_NewFrame();
    ImGui::NewFrame();
#endif

    if (FAILED(CGameInstance::Get().Render()))
        return E_FAIL;

#ifdef USE_IMGUI
    CNetSync::Get().Render_ImGui();

    ImGui::Render();
    ImGui_ImplDX11_RenderDrawData(ImGui::GetDrawData());

    /* ImGui 창 위에 마우스가 있거나 입력칸에 타이핑 중이면 다음 프레임부터 게임 입력을 비운다.
       게임 코드(캐릭터·UI)는 ImGui를 몰라도 된다 */
    const ImGuiIO& IO = ImGui::GetIO();
    CGameInstance::Get().Set_InputCapture(IO.WantCaptureKeyboard, IO.WantCaptureMouse);
#endif

    if (FAILED(CGameInstance::Get().Render_End()))
        return E_FAIL;

    return S_OK;
}

#ifdef USE_IMGUI
HRESULT CMainApp::Ready_ImGui()
{
    ImGui::CreateContext();

    /* 한글 글꼴(맑은 고딕): 기본 글꼴에는 한글이 없어 ? 로 나온다. 파일이 없으면 기본 글꼴 그대로 */
    ImGuiIO& IO = ImGui::GetIO();
    const char* pFontPath = "C:/Windows/Fonts/malgun.ttf";
    if (GetFileAttributesA(pFontPath) != INVALID_FILE_ATTRIBUTES)
        IO.Fonts->AddFontFromFileTTF(pFontPath, 16.f, nullptr, IO.Fonts->GetGlyphRangesKorean());

    if (!ImGui_ImplWin32_Init(g_hWnd))
        return E_FAIL;

    if (!ImGui_ImplDX11_Init(m_pDevice.Get(), m_pContext.Get()))
        return E_FAIL;

    return S_OK;
}
#endif

HRESULT CMainApp::Start_Level(LEVEL eStartLevelID)
{
    if (FAILED(CGameInstance::Get().Change_Level(ETOUI(LEVEL::LOADING),
        CLevel_Loading::Create(m_pDevice, m_pContext, eStartLevelID))))
        return E_FAIL;

    return S_OK;
}

unique_ptr<CMainApp> CMainApp::Create()
{
    auto pInstance = unique_ptr<CMainApp>(new CMainApp());

    if (FAILED(pInstance->Initiailize()))
    {
        MSG_BOX("Failed to Created : CMainApp");
        return nullptr;
    }

    return pInstance;
}

void CMainApp::Free()
{
    CNetSync::Get().Disconnect();

#ifdef USE_IMGUI
    ImGui_ImplDX11_Shutdown();
    ImGui_ImplWin32_Shutdown();
    ImGui::DestroyContext();
#endif

    CGameInstance::Get().Release_Engine();
}
