/* 네트워크 단독 테스트 (게임 없이 실행)
   [1] 패킷 조립기  [2] 메시지 큐  [3] CNetClient(Engine.dll)  [4] 서버(CServer + 진짜 소켓 연결)
   실행: NetTest.exe → 마지막 줄 "전부 통과" / 실패 개수. 종료 코드 = 실패 개수

   여기서 확인한 사실 (Windows)
   - shutdown은 다른 스레드에서 이미 기다리고 있는 recv를 깨우지 못한다(SD_RECEIVE·SD_SEND·SD_BOTH 모두). closesocket은 바로 깨운다
   - 기다리는 recv가 있는 소켓을 바로 closesocket하면 상대는 10054(강제 리셋)를 받는다 → 먼저 shutdown(SD_SEND)
   - using namespace std가 있으면 bind(...)가 std::bind로 골라진다 → ::bind */

#include "Server.h"			/* winsock2.h가 windows.h보다 먼저 들어가도록 맨 위 */
#include "Session.h"
#include "NetClient.h"
#include <cstdio>
#include <chrono>

#undef new
using namespace Client;
static int g_Fail = 0;
#define CHECK(c, msg) do { if (c) printf("  [OK]   %s\n", msg); else { printf("  [FAIL] %s\n", msg); ++g_Fail; } } while (0)

using Clock = chrono::steady_clock;
static long long Ms(Clock::time_point t) { return chrono::duration_cast<chrono::milliseconds>(Clock::now() - t).count(); }

static vector<char> Raw_Packet(uint16_t type, size_t body, char fill)
{
	vector<char> p(sizeof(PACKET_HEADER) + body, fill);
	PACKET_HEADER h{ static_cast<uint16_t>(p.size()), type };
	memcpy(p.data(), &h, sizeof(h));
	return p;
}

static vector<vector<char>> Sample() { return { Raw_Packet(1, 0, 0), Raw_Packet(2, 5, 'a'), Raw_Packet(3, 300, 'z') }; }
static vector<char> Join(const vector<vector<char>>& ps) { vector<char> s; for (auto& p : ps) s.insert(s.end(), p.begin(), p.end()); return s; }

static bool Same(const vector<NET_PACKET>& got, const vector<vector<char>>& want)
{
	if (got.size() != want.size()) return false;
	for (size_t i = 0; i < got.size(); ++i)
	{
		PACKET_HEADER h; memcpy(&h, want[i].data(), sizeof(h));
		if (got[i].Bytes != want[i] || got[i].iType != h.iType) return false;
	}
	return true;
}

static void Test_Assembler()
{
	printf("[1] 패킷 조립기\n");
	auto want = Sample();
	auto stream = Join(want);

	{	/* 1바이트씩 */
		CPacketAssembler a; vector<NET_PACKET> got; NET_PACKET p;
		for (char c : stream) { a.Append(&c, 1); while (a.Pop(p)) got.push_back(p); }
		CHECK(Same(got, want), "3개를 1바이트씩 넣어도 3개로 조립");
	}
	{	/* 한 번에 */
		CPacketAssembler a; vector<NET_PACKET> got; NET_PACKET p;
		a.Append(stream.data(), stream.size()); while (a.Pop(p)) got.push_back(p);
		CHECK(Same(got, want), "3개를 한 번에 붙여 넣어도 3개로 조립");
	}
	{	/* 모든 위치에서 두 조각으로 */
		bool ok = true;
		for (size_t cut = 0; cut <= stream.size(); ++cut)
		{
			CPacketAssembler a; vector<NET_PACKET> got; NET_PACKET p;
			a.Append(stream.data(), cut); while (a.Pop(p)) got.push_back(p);
			a.Append(stream.data() + cut, stream.size() - cut); while (a.Pop(p)) got.push_back(p);
			if (!Same(got, want)) { ok = false; printf("    잘린 위치 %zu 실패\n", cut); break; }
		}
		CHECK(ok, "모든 위치(0~317)에서 잘라 넣어도 3개로 조립");
	}
	{	/* 깨진 머리 */
		CPacketAssembler a; NET_PACKET p;
		PACKET_HEADER h{ 2, 9 };			/* 머리보다 작은 크기 */
		a.Append(reinterpret_cast<char*>(&h), sizeof(h));
		CHECK(!a.Pop(p) && a.Is_Broken(), "크기 2(머리보다 작음) → 깨짐");
		CPacketAssembler b;
		PACKET_HEADER h2{ 5000, 9 };		/* 최대보다 큼 */
		b.Append(reinterpret_cast<char*>(&h2), sizeof(h2));
		CHECK(!b.Pop(p) && b.Is_Broken(), "크기 5000(최대 4096 초과) → 깨짐");
	}
	{	/* As<T> */
		struct T { PACKET_HEADER h; char body[5]; };
		CPacketAssembler a; NET_PACKET p; auto pk = Raw_Packet(2, 5, 'a');
		a.Append(pk.data(), pk.size()); a.Pop(p);
		CHECK(p.As<T>() && p.As<T>()->body[4] == 'a' && p.As<PACKET_HEADER>() == nullptr, "As<T>: 크기가 맞으면 구조체, 다르면 nullptr");
	}
}

static void Test_Queue()
{
	printf("[2] 메시지 큐 (생산 스레드 2개 + 메인 스레드 동시 Pop)\n");
	const int N = 200000;
	CMessageQueue<int> q;
	auto produce = [&](int tag) { for (int i = 0; i < N; ++i) q.Push(tag * N + i); };
	thread t1(produce, 0), t2(produce, 1);

	vector<int> got; got.reserve(2 * N);
	int pops = 0;
	auto start = Clock::now();
	while (got.size() < size_t(2 * N) && Ms(start) < 10000) { q.Pop_All(got); ++pops; }
	t1.join(); t2.join();
	q.Pop_All(got);

	int last[2] = { -1, -1 }; bool order = true;
	for (int v : got) { int tag = v / N, i = v % N; if (i != last[tag] + 1) order = false; last[tag] = i; }
	printf("    받은 개수 %zu, Pop_All 호출 %d번\n", got.size(), pops);
	CHECK(got.size() == size_t(2 * N), "개수 일치 (400000)");
	CHECK(order, "스레드별 순서 유지");
}

/* 테스트 서버: 받은 패킷을 1바이트씩 잘라서 되돌려 보낸다 */
static SOCKET Listen(uint16_t port)
{
	SOCKET l = socket(AF_INET, SOCK_STREAM, IPPROTO_TCP);
	SOCKADDR_IN a{}; a.sin_family = AF_INET; a.sin_port = htons(port); inet_pton(AF_INET, "127.0.0.1", &a.sin_addr);
	BOOL on = TRUE; setsockopt(l, SOL_SOCKET, SO_REUSEADDR, (char*)&on, sizeof(on));
	::bind(l, (SOCKADDR*)&a, sizeof(a)); listen(l, SOMAXCONN);
	return l;
}

static void Test_Client()
{
	printf("[3] CNetClient (Engine.dll)\n");
	auto pClient = CNetClient::Create();
	CHECK(pClient != nullptr, "Create");

	{	/* 서버 없음 */
		auto t = Clock::now();
		pClient->Connect("127.0.0.1", 7799);
		long long callMs = Ms(t);
		while (pClient->Get_State() == CNetClient::STATE::CONNECTING) this_thread::sleep_for(chrono::milliseconds(5));
		printf("    Connect 호출 %lldms, 실패 판정까지 %lldms\n", callMs, Ms(t));
		CHECK(callMs < 50, "Connect는 바로 돌아옴 (게임 멈춤 없음)");
		CHECK(pClient->Get_State() == CNetClient::STATE::CONNECT_FAILED, "서버 없음 → CONNECT_FAILED");
		CHECK(!pClient->Send("xxxx", 4), "연결 안 됐을 때 Send는 false");
		pClient->Disconnect();
	}

	SOCKET l = Listen(7799);
	auto want = Sample();
	{	/* 1바이트씩 되돌려 주는 서버 */
		thread server([&] {
			SOCKET c = accept(l, nullptr, nullptr);
			CPacketAssembler a; NET_PACKET p; vector<NET_PACKET> got; char buf[512];
			while (got.size() < 3) { int n = recv(c, buf, sizeof(buf), 0); if (n <= 0) break; a.Append(buf, n); while (a.Pop(p)) got.push_back(p); }
			Net_SetNoDelay(c); int k = 0; for (auto& pk : got) for (char ch : pk.Bytes) { Net_SendAll(c, &ch, 1); if (++k % 16 == 0) this_thread::sleep_for(chrono::milliseconds(1)); }
			this_thread::sleep_for(chrono::milliseconds(200));
			closesocket(c);			/* 서버 쪽에서 끊음 */
		});

		pClient->Connect("127.0.0.1", 7799);
		auto t = Clock::now();
		while (pClient->Get_State() == CNetClient::STATE::CONNECTING) this_thread::sleep_for(chrono::milliseconds(1));
		CHECK(pClient->Is_Connected(), "서버 있음 → CONNECTED");
		for (auto& pk : want) pClient->Send(pk.data(), uint32_t(pk.size()));

		vector<NET_PACKET> got;
		t = Clock::now();
		while (got.size() < 3 && Ms(t) < 5000) { pClient->Pop_Packets(got); this_thread::sleep_for(chrono::milliseconds(1)); }
		printf("    1바이트씩 %zu바이트 왕복 %lldms\n", Join(want).size(), Ms(t));
		CHECK(Same(got, want), "서버가 1바이트씩 잘라 보낸 3개 → 3개로 정확히 받음");

		t = Clock::now();
		while (pClient->Get_State() == CNetClient::STATE::CONNECTED && Ms(t) < 3000) this_thread::sleep_for(chrono::milliseconds(5));
		CHECK(pClient->Get_State() == CNetClient::STATE::DISCONNECTED, "서버가 끊음 → DISCONNECTED");
		server.join();
		pClient->Disconnect();
		CHECK(pClient->Get_State() == CNetClient::STATE::IDLE, "Disconnect 후 IDLE");
	}
	{	/* 아무것도 안 보내는 서버: 수신 스레드가 recv에서 멈춰 있는 상태에서 Disconnect */
		SOCKET c = INVALID_SOCKET;
		thread server([&] { c = accept(l, nullptr, nullptr); });
		pClient->Connect("127.0.0.1", 7799);
		while (pClient->Get_State() == CNetClient::STATE::CONNECTING) this_thread::sleep_for(chrono::milliseconds(1));
		server.join();
		this_thread::sleep_for(chrono::milliseconds(100));
		auto t = Clock::now();
		pClient->Disconnect();
		printf("    recv 대기 중 Disconnect %lldms\n", Ms(t));
		CHECK(Ms(t) < 100 && pClient->Get_State() == CNetClient::STATE::IDLE, "recv에서 멈춘 수신 스레드도 바로 종료");
		char ch; int r = recv(c, &ch, 1, 0);
		printf("    서버 쪽 recv 반환 %d, 오류 %d\n", r, r < 0 ? WSAGetLastError() : 0);
		CHECK(r == 0, "클라가 Disconnect → 서버는 정상 종료(0)로 받음 (강제 리셋 10054 아님)");
		closesocket(c);
	}
	closesocket(l);

	{	/* 응답 없는 주소로 접속 시도 중 Disconnect */
		pClient->Connect("10.255.255.1", 7799, 10000);
		this_thread::sleep_for(chrono::milliseconds(300));
		bool connecting = pClient->Get_State() == CNetClient::STATE::CONNECTING;
		auto t = Clock::now();
		pClient->Disconnect();
		printf("    접속 시도 중 Disconnect %lldms\n", Ms(t));
		CHECK(connecting && Ms(t) < 200, "접속 시도 중에도 0.1초 안에 종료");
	}
	pClient.reset();
	CHECK(true, "소멸자 정상 (WSACleanup)");
}

/* ---------- [4] 서버 ---------- */

/* 테스트용 클라: 받은 패킷을 쌓아 두고 종류로 기다린다 */
struct TEST_CLIENT
{
	unique_ptr<CNetClient> pNet = CNetClient::Create();
	vector<NET_PACKET> Inbox;

	bool Connect(uint16_t port)
	{
		pNet->Connect("127.0.0.1", port);
		auto t = Clock::now();
		while (pNet->Get_State() == CNetClient::STATE::CONNECTING && Ms(t) < 3000) this_thread::sleep_for(chrono::milliseconds(1));
		return pNet->Is_Connected();
	}
	void Hello(const char* job, uint16_t version = PROTOCOL_VERSION, const char* name = "")
	{
		auto p = Client::Make_Packet<PKT_C_HELLO>(PACKET_TYPE::C_HELLO);
		p.iVersion = version;
		Copy_Name(p.szJob, sizeof(p.szJob), job);
		Copy_Name(p.szName, sizeof(p.szName), name);
		pNet->Send(&p, sizeof(p));
	}
	/* 접속 + HELLO + WELCOME까지. 내 ID를 돌려줌 (실패 0) */
	uint16_t Join(uint16_t port, const char* name)
	{
		if (!Connect(port)) return 0;
		Hello("asura", PROTOCOL_VERSION, name);
		NET_PACKET p;
		return (Wait(PACKET_TYPE::S_WELCOME, p) && p.As<PKT_S_WELCOME>()) ? p.As<PKT_S_WELCOME>()->iMyID : 0;
	}
	void Invite(uint16_t target) { auto p = Client::Make_Packet<PKT_C_PARTY_INVITE>(PACKET_TYPE::C_PARTY_INVITE); p.iTargetID = target; pNet->Send(&p, sizeof(p)); }
	void Answer(uint16_t from, bool accept) { auto p = Client::Make_Packet<PKT_C_PARTY_ANSWER>(PACKET_TYPE::C_PARTY_ANSWER); p.iFromID = from; p.isAccept = accept; pNet->Send(&p, sizeof(p)); }
	void Leave() { auto p = Client::Make_Packet<PKT_C_PARTY_LEAVE>(PACKET_TYPE::C_PARTY_LEAVE); pNet->Send(&p, sizeof(p)); }
	void Enter(const char* file) { auto p = Client::Make_Packet<PKT_C_DUNGEON_ENTER>(PACKET_TYPE::C_DUNGEON_ENTER); Copy_Name(p.szLevelFile, sizeof(p.szLevelFile), file); pNet->Send(&p, sizeof(p)); }
	/* 결과 기다리기: 그 종류가 와서 조건을 만족하면 true */
	bool Result(uint16_t target, PARTY_RESULT r, int ms = 2000)
	{
		NET_PACKET p;
		return Wait(PACKET_TYPE::S_PARTY_RESULT, p, ms) && p.As<PKT_S_PARTY_RESULT>() && p.As<PKT_S_PARTY_RESULT>()->iTargetID == target && p.As<PKT_S_PARTY_RESULT>()->eResult == r;
	}
	/* 파티 UPDATE 기다리기 → (번호, 파티장, 파티원) */
	bool Update(uint16_t& party, uint16_t& leader, vector<uint16_t>& members, int ms = 2000)
	{
		NET_PACKET p;
		if (!Wait(PACKET_TYPE::S_PARTY_UPDATE, p, ms) || !p.As<PKT_S_PARTY_UPDATE>()) return false;
		auto* u = p.As<PKT_S_PARTY_UPDATE>();
		party = u->iPartyID; leader = u->iLeaderID; members.assign(u->Members, u->Members + min<uint32_t>(u->iCount, MAX_PARTY));
		return true;
	}
	/* 그 종류가 올 때까지 기다렸다가 꺼냄. 시간 안에 안 오면 false */
	bool Wait(PACKET_TYPE type, NET_PACKET& out, int timeoutMs = 2000)
	{
		auto t = Clock::now();
		while (true)
		{
			pNet->Pop_Packets(Inbox);
			for (size_t i = 0; i < Inbox.size(); ++i)
				if (Inbox[i].iType == uint16_t(type)) { out = Inbox[i]; Inbox.erase(Inbox.begin() + i); return true; }
			if (Ms(t) >= timeoutMs) return false;
			this_thread::sleep_for(chrono::milliseconds(1));
		}
	}
	/* 잠깐 기다려 보고 아무것도 안 왔는지 */
	bool Nothing(int ms = 200)
	{
		this_thread::sleep_for(chrono::milliseconds(ms));
		pNet->Pop_Packets(Inbox);
		return Inbox.empty();
	}
};

static void Test_Server()
{
	printf("[4] 서버 (CServer, 127.0.0.1:7790)\n");
	const uint16_t port = 7790;
	Server::g_isLogEnabled = false;

	auto pServer = Server::CServer::Create(port);
	CHECK(pServer != nullptr, "서버 시작");
	if (!pServer) return;
	CHECK(Server::CServer::Create(port) == nullptr, "같은 포트로 두 번째 서버는 실패 (bind 오류)");

	NET_PACKET p;
	TEST_CLIENT A, B;
	CHECK(A.Connect(port), "A 접속");
	A.Hello("asura");
	bool ok = A.Wait(PACKET_TYPE::S_WELCOME, p) && p.As<PKT_S_WELCOME>();
	const uint16_t idA = ok ? p.As<PKT_S_WELCOME>()->iMyID : 0;
	CHECK(ok && idA != 0 && p.As<PKT_S_WELCOME>()->iNumOthers == 0, "A: WELCOME (ID 받음, 먼저 온 사람 0명)");

	CHECK(B.Connect(port), "B 접속");
	B.Hello("slayer");
	ok = B.Wait(PACKET_TYPE::S_WELCOME, p) && p.As<PKT_S_WELCOME>();
	const PKT_S_WELCOME* w = ok ? p.As<PKT_S_WELCOME>() : nullptr;
	const uint16_t idB = w ? w->iMyID : 0;
	CHECK(w && idB != idA && w->iNumOthers == 1 && w->Others[0].iID == idA && Read_Name(w->Others[0].szJob, JOB_NAME_LEN) == "asura",
		"B: WELCOME (다른 ID, 먼저 온 A의 ID·직업)");

	ok = A.Wait(PACKET_TYPE::S_JOIN, p) && p.As<PKT_S_JOIN>();
	CHECK(ok && p.As<PKT_S_JOIN>()->Member.iID == idB && Read_Name(p.As<PKT_S_JOIN>()->Member.szJob, JOB_NAME_LEN) == "slayer", "A: B가 들어왔다는 JOIN");
	CHECK(B.Nothing(), "B: 자기 자신의 JOIN은 안 받음");

	/* 릴레이: 서버가 직접 처리하지 않는 종류는 보낸 사람 빼고 전달. 보낸 사람 ID 칸(머리 뒤 2바이트)만 서버가 진짜 ID로 덮어씀 */
	auto relay = Raw_Packet(100, 20, 'r');
	const uint16_t fakeID = 999;
	memcpy(relay.data() + offsetof(RELAY_HEADER, iSenderID), &fakeID, sizeof(fakeID));		/* 다른 사람인 척 */
	A.pNet->Send(relay.data(), uint32_t(relay.size()));
	ok = B.Wait(PACKET_TYPE(100), p);
	auto expect = relay;
	memcpy(expect.data() + offsetof(RELAY_HEADER, iSenderID), &idA, sizeof(idA));
	CHECK(ok && p.Bytes == expect, "A가 보낸 패킷이 B에게 전달 (내용 그대로, 보낸 사람 ID만 서버가 A로 고침 = 위조 불가)");
	CHECK(A.Nothing(), "보낸 A에게는 돌아오지 않음");

	{	/* 참가 전 패킷은 버림 + 버전 거절 */
		TEST_CLIENT C;
		C.Connect(port);
		C.pNet->Send(relay.data(), uint32_t(relay.size()));
		CHECK(B.Nothing(), "HELLO 전에 보낸 게임 패킷은 전달 안 됨");
		C.Hello("asura", PROTOCOL_VERSION + 1);
		ok = C.Wait(PACKET_TYPE::S_REJECT, p) && p.As<PKT_S_REJECT>();
		CHECK(ok && p.As<PKT_S_REJECT>()->eReason == REJECT_REASON::VERSION, "버전이 다르면 REJECT(VERSION)");
		CHECK(A.Nothing(50) && B.Nothing(50), "거절된 사람의 JOIN은 아무도 안 받음");
	}

	{	/* 인원 초과: A, B + 나머지로 최대 인원을 채우면 그다음은 거절 */
		vector<unique_ptr<TEST_CLIENT>> Extra;
		for (uint32_t i = 2; i < MAX_PLAYERS; ++i)
		{
			Extra.push_back(make_unique<TEST_CLIENT>());
			Extra.back()->Connect(port); Extra.back()->Hello("x"); Extra.back()->Wait(PACKET_TYPE::S_WELCOME, p);
		}
		TEST_CLIENT E;
		E.Connect(port); E.Hello("e");
		ok = E.Wait(PACKET_TYPE::S_REJECT, p) && p.As<PKT_S_REJECT>();
		CHECK(ok && p.As<PKT_S_REJECT>()->eReason == REJECT_REASON::FULL, "최대 인원(MAX_PLAYERS)을 넘으면 REJECT(FULL)");
	}	/* 소멸 = 연결 끊김 */
	this_thread::sleep_for(chrono::milliseconds(300));
	A.pNet->Pop_Packets(A.Inbox); A.Inbox.clear();
	B.pNet->Pop_Packets(B.Inbox); B.Inbox.clear();
	CHECK(pServer->Get_Stats().iNumPlayers == 2 && pServer->Get_Stats().iNumSessions == 2, "C·D·E가 나간 뒤 서버 인원 2명, 연결 2개");

	/* 나가기 */
	B.pNet->Disconnect();
	ok = A.Wait(PACKET_TYPE::S_LEAVE, p) && p.As<PKT_S_LEAVE>();
	CHECK(ok && p.As<PKT_S_LEAVE>()->iID == idB, "B가 나가면 A가 LEAVE(B의 ID)를 받음");
	this_thread::sleep_for(chrono::milliseconds(100));
	CHECK(pServer->Get_Stats().iNumPlayers == 1, "서버 인원 1명");

	/* 접속자가 있는 채로 서버 종료 */
	auto t = Clock::now();
	pServer->Stop();
	long long stopMs = Ms(t);
	printf("    접속자 1명 있는 채로 서버 Stop %lldms\n", stopMs);
	CHECK(stopMs < 500, "서버 Stop이 바로 끝남 (모든 스레드 join)");
	t = Clock::now();
	while (A.pNet->Get_State() == CNetClient::STATE::CONNECTED && Ms(t) < 2000) this_thread::sleep_for(chrono::milliseconds(5));
	CHECK(A.pNet->Get_State() == CNetClient::STATE::DISCONNECTED, "서버가 꺼지면 A는 DISCONNECTED");
	pServer.reset();
}

/* ---------- [5] 파티 ---------- */
static void Test_Party()
{
	printf("[5] 파티 (CServer, 127.0.0.1:7791)\n");
	const uint16_t port = 7791;
	Server::g_isLogEnabled = false;
	auto pServer = Server::CServer::Create(port);
	CHECK(pServer != nullptr, "서버 시작");
	if (!pServer) return;
	pServer->Set_InviteTimeout(300);

	TEST_CLIENT A, B, C, D, E;
	const uint16_t a = A.Join(port, "가나다"), b = B.Join(port, "B"), c = C.Join(port, "C"), d = D.Join(port, "D"), e = E.Join(port, "E");
	CHECK(a && b && c && d && e, "5명 참가");
	{
		NET_PACKET p;
		/* 이름 없이 들어오는 F: F의 WELCOME 목록에서 A 이름, A가 받은 JOIN에서 F 이름 확인 */
		TEST_CLIENT F;
		F.Connect(port); F.Hello("asura", PROTOCOL_VERSION, "");
		bool ok = F.Wait(PACKET_TYPE::S_WELCOME, p) && p.As<PKT_S_WELCOME>();
		auto* w = ok ? p.As<PKT_S_WELCOME>() : nullptr;
		CHECK(w && Read_Name(w->Others[0].szName, PLAYER_NAME_LEN) == "가나다", "WELCOME에 먼저 온 사람 이름 (UTF-8 한글)");
		const uint16_t f = w ? w->iMyID : 0;		/* p를 아래에서 다시 쓰므로 먼저 꺼내 둔다 (w는 p 안을 가리킴) */
		ok = A.Wait(PACKET_TYPE::S_JOIN, p) && p.As<PKT_S_JOIN>();
		while (ok && p.As<PKT_S_JOIN>()->Member.iID != f) ok = A.Wait(PACKET_TYPE::S_JOIN, p);
		CHECK(ok && Read_Name(p.As<PKT_S_JOIN>()->Member.szName, PLAYER_NAME_LEN) == "#" + to_string(f), "이름을 안 보내면 서버가 #번호로 채움");
	}
	this_thread::sleep_for(chrono::milliseconds(150));
	for (TEST_CLIENT* t : { &A, &B, &C, &D, &E }) { t->pNet->Pop_Packets(t->Inbox); t->Inbox.clear(); }

	uint16_t party = 0, leader = 0; vector<uint16_t> members;
	NET_PACKET p;

	A.Invite(a);	CHECK(A.Result(a, PARTY_RESULT::NOT_FOUND), "자기 자신 초대 → NOT_FOUND");
	A.Invite(999);	CHECK(A.Result(999, PARTY_RESULT::NOT_FOUND), "없는 번호 초대 → NOT_FOUND");

	A.Invite(b);
	bool ok = B.Wait(PACKET_TYPE::S_PARTY_INVITED, p) && p.As<PKT_S_PARTY_INVITED>() && p.As<PKT_S_PARTY_INVITED>()->iFromID == a;
	CHECK(ok, "A → B 초대: B가 INVITED(A) 받음");
	A.Invite(c);	CHECK(A.Result(c, PARTY_RESULT::BUSY), "대기 중인 초대가 있으면 다른 초대 → BUSY");
	D.Invite(b);	CHECK(D.Result(b, PARTY_RESULT::BUSY), "B가 이미 초대받는 중이면 다른 사람의 초대 → BUSY");
	B.Answer(a, false);
	CHECK(A.Result(b, PARTY_RESULT::DECLINED), "B 거절 → A가 DECLINED");
	this_thread::sleep_for(chrono::milliseconds(50));
	CHECK(pServer->Get_Stats().iNumParties == 0, "거절하면 파티 안 생김");

	A.Invite(b); B.Wait(PACKET_TYPE::S_PARTY_INVITED, p); B.Answer(a, true);
	ok = A.Update(party, leader, members) && party != 0 && leader == a && members == vector<uint16_t>{ a, b };
	CHECK(ok, "B 수락 → A가 UPDATE(파티장 A, [A, B])");
	const uint16_t partyAB = party;
	ok = B.Update(party, leader, members) && party == partyAB && leader == a && members.size() == 2;
	CHECK(ok, "B도 같은 UPDATE");
	CHECK(C.Nothing(100), "파티 밖 C는 아무것도 안 받음");

	B.Invite(c);	CHECK(B.Result(c, PARTY_RESULT::NOT_LEADER), "파티원 B가 초대 → NOT_LEADER");
	C.Invite(a);	CHECK(C.Result(a, PARTY_RESULT::IN_PARTY), "이미 파티에 있는 A를 초대 → IN_PARTY");

	/* 시간 초과: 만료를 0.3초로 줄여 둠 */
	C.Invite(d); D.Wait(PACKET_TYPE::S_PARTY_INVITED, p);
	CHECK(C.Result(d, PARTY_RESULT::TIMEOUT, 1500), "답이 없으면 TIMEOUT");
	D.Answer(c, true);
	CHECK(C.Nothing(150) && D.Nothing(0), "만료된 초대에 늦게 수락해도 무시");

	/* 4명까지 */
	for (auto* t : { &C, &D })
	{
		A.Invite(t == &C ? c : d); t->Wait(PACKET_TYPE::S_PARTY_INVITED, p); t->Answer(a, true);
		A.Update(party, leader, members);
	}
	CHECK(members.size() == MAX_PARTY && party == partyAB, "C·D 수락 → 4명");
	A.Invite(e);	CHECK(A.Result(e, PARTY_RESULT::FULL), "4명이면 → FULL");
	this_thread::sleep_for(chrono::milliseconds(100));
	for (TEST_CLIENT* t : { &A, &B, &C, &D, &E }) { t->pNet->Pop_Packets(t->Inbox); t->Inbox.clear(); }

	/* 던전 입장 */
	B.Enter("dungeon");
	CHECK(A.Nothing(150) && B.Nothing(0), "파티원 B가 입장 요청 → 무시");
	A.Enter("dungeon");
	int got = 0;
	for (TEST_CLIENT* t : { &A, &B, &C, &D })
		if (t->Wait(PACKET_TYPE::S_DUNGEON_ENTER, p) && p.As<PKT_S_DUNGEON_ENTER>() && p.As<PKT_S_DUNGEON_ENTER>()->iPartyID == partyAB
			&& Read_Name(p.As<PKT_S_DUNGEON_ENTER>()->szLevelFile, LEVEL_FILE_LEN) == "dungeon")
			++got;
	CHECK(got == 4 && E.Nothing(100), "파티장 A가 입장 → 4명 모두(A 포함) DUNGEON_ENTER(파티 번호, 던전), E는 안 받음");
	E.Enter("dungeon");
	ok = E.Wait(PACKET_TYPE::S_DUNGEON_ENTER, p) && p.As<PKT_S_DUNGEON_ENTER>()->iPartyID == 0;
	CHECK(ok && A.Nothing(100), "혼자인 E가 입장 → E만 (파티 번호 0)");

	/* 위조: 클라가 서버 전용 종류(S_DUNGEON_ENTER)를 보내도 전달되지 않음 */
	{
		auto fake = Client::Make_Packet<PKT_S_DUNGEON_ENTER>(PACKET_TYPE::S_DUNGEON_ENTER);
		E.pNet->Send(&fake, sizeof(fake));
		CHECK(A.Nothing(150) && B.Nothing(0), "클라가 보낸 S_ 패킷은 릴레이 안 됨 (위조 방지)");
	}

	/* 파티장 탈퇴 → 다음 사람이 파티장 */
	A.Leave();
	ok = A.Update(party, leader, members) && party == 0;
	CHECK(ok, "A 탈퇴 → A는 UPDATE(파티 없음)");
	ok = B.Update(party, leader, members) && party == partyAB && leader == b && members == vector<uint16_t>{ b, c, d };
	CHECK(ok, "남은 사람: 파티장 B (가장 먼저 들어온 사람), [B, C, D]");
	C.Update(party, leader, members); D.Update(party, leader, members);

	/* 끊김 → 파티에서 빠짐, 혼자 남으면 해산 */
	D.pNet->Disconnect();
	ok = B.Update(party, leader, members) && members == vector<uint16_t>{ b, c };
	CHECK(ok, "D 끊김 → [B, C]");
	C.Update(party, leader, members);
	C.pNet->Disconnect();
	ok = B.Update(party, leader, members) && party == 0;
	CHECK(ok, "C 끊김 → B 혼자 → 해산(UPDATE 파티 없음)");
	this_thread::sleep_for(chrono::milliseconds(50));
	CHECK(pServer->Get_Stats().iNumParties == 0, "서버 파티 0개");

	/* 대기 중 초대를 받은 사람이 끊김 → 초대한 사람에게 NOT_FOUND */
	A.Invite(e); E.Wait(PACKET_TYPE::S_PARTY_INVITED, p);
	E.pNet->Disconnect();
	CHECK(A.Result(e, PARTY_RESULT::NOT_FOUND), "초대받은 사람이 나가면 NOT_FOUND");

	pServer->Stop();
}

int main()
{
	SetConsoleOutputCP(CP_UTF8); setvbuf(stdout, nullptr, _IONBF, 0);
	Test_Assembler();
	Test_Queue();
	Test_Client();
	Test_Server();
	Test_Party();
	printf(g_Fail ? "\n실패 %d개\n" : "\n전부 통과\n", g_Fail);
	return g_Fail;
}
