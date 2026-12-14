#ifndef MessageQueue_h__
#define MessageQueue_h__

/* 스레드 안전 메시지 큐 (헤더 전용, DirectX 의존 없음 → 서버도 include만 해서 씀)

   왜 필요한가:
   - 네트워크 수신 스레드는 패킷이 올 때마다 Push하고, 게임(메인) 스레드는 프레임 시작에 꺼내 간다.
   - 두 스레드가 같은 deque를 동시에 고치면(한쪽은 push_back, 한쪽은 swap) 내부 포인터가 깨진다(데이터 레이스).
     → mutex로 "한 번에 한 스레드만" deque를 만지게 한다.

   락을 짧게 잡는 방법:
   - Pop_All은 락 안에서 swap 한 번만 하고 바로 푼다. 꺼낸 패킷을 게임에 적용하는 긴 작업은 락 밖에서 한다.
     → 메인 스레드가 패킷을 처리하는 동안에도 수신 스레드는 막히지 않고 계속 Push할 수 있다.
   - 이 큐의 락은 다른 락과 겹쳐 잡지 않는다(락 안에서 다른 함수를 부르지 않음) → 데드락이 생길 수 없다. */

#include <mutex>
#include <condition_variable>
#include <chrono>
#include <cstdint>
#include <deque>
#include <vector>
#include <utility>

namespace Engine
{
	template<typename T>
	class CMessageQueue final
	{
	public:
		CMessageQueue() = default;
		CMessageQueue(const CMessageQueue&) = delete;
		CMessageQueue& operator=(const CMessageQueue&) = delete;

	public:
		/* 생산자(수신 스레드) */
		void Push(T&& Item)
		{
			{
				std::lock_guard<std::mutex> Lock(m_Mutex);
				m_Items.push_back(std::move(Item));
			}
			m_Cond.notify_one();		/* Wait_Pop_All로 잠든 소비자가 있으면 깨운다 (락을 푼 뒤에 알려야 깨어난 쪽이 바로 락을 잡음) */
		}

		/* 소비자(메인 스레드): 지금까지 쌓인 것을 전부 Out 뒤에 붙인다. 들어온 순서 유지 */
		void Pop_All(std::vector<T>& Out)
		{
			std::deque<T> Taken;
			{
				std::lock_guard<std::mutex> Lock(m_Mutex);
				Taken.swap(m_Items);		/* 포인터 교환뿐이라 아주 짧다 */
			}
			for (auto& Item : Taken)
				Out.push_back(std::move(Item));
		}

		/* 소비자: 비어 있으면 최대 iTimeoutMs 동안 잠들어 기다렸다가 꺼낸다. 꺼낸 게 있으면 true.
		   게임 클라는 매 프레임 Pop_All만 쓰면 되지만, 서버 로직 스레드는 할 일이 없을 때 CPU를 쓰지 않고 쉬어야 한다.
		   condition_variable: "큐가 비어 있지 않다"는 조건이 될 때까지 락을 풀고 잠들고, Push가 깨워 준다.
		   (잠든 채 기다리는 동안 락을 놓으므로 생산자가 Push할 수 있다. 깨어날 때 다시 락을 잡는다) */
		bool Wait_Pop_All(std::vector<T>& Out, uint32_t iTimeoutMs)
		{
			std::deque<T> Taken;
			{
				std::unique_lock<std::mutex> Lock(m_Mutex);
				/* 조건을 함수로 주면 "가짜로 깨어남(spurious wakeup)"이 있어도 조건을 다시 확인한다 */
				m_Cond.wait_for(Lock, std::chrono::milliseconds(iTimeoutMs), [this] { return !m_Items.empty(); });
				Taken.swap(m_Items);
			}
			for (auto& Item : Taken)
				Out.push_back(std::move(Item));
			return !Taken.empty();
		}

		void Clear()
		{
			std::lock_guard<std::mutex> Lock(m_Mutex);
			m_Items.clear();
		}

	private:
		std::mutex					m_Mutex;
		std::condition_variable		m_Cond;
		std::deque<T>				m_Items;
	};
}

#endif // MessageQueue_h__
