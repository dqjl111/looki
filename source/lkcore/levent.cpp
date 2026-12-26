#include "levent.h"
LK_NAMESPACE_BEGIN

LEvent::LEvent(Type _t, bool lazy) :m_type(_t), m_posted(false), m_spont(false), m_accept(true), m_isLazy(lazy)
{
}

LEvent::~LEvent()
{

}


LK_NAMESPACE_END
