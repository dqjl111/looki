#include "lwindowsguieventdispatcher.h"
#include "lkgui/lwindowsysteminterface.h"

LK_NAMESPACE_BEGIN


LWindowsGuiEventDispatcher::LWindowsGuiEventDispatcher()
{
}

void LWindowsGuiEventDispatcher::sendPostedEvents(LFlags<LProcessEvents> flags)
{
    bool expected = false;
    if (!m_inSendPostedEvents.compare_exchange_strong(expected, true))
        return;   // 正在分发中，新入队事件留到下一轮
    struct Guard {
        std::atomic<bool> &f;
        ~Guard() { f.store(false); }
    } guard{ m_inSendPostedEvents };

    LEventDispatcherWin::sendPostedEvents(flags);
    LWindowSystemInterface::sendWinSysEvents(flags);
}


LK_NAMESPACE_END
