#pragma once
#ifndef CV_EVENT_INFO_H
#define CV_EVENT_INFO_H

#include "CvInfo.h"       // JSON-info base (mapFrom); on /I -> bare include
#include "CvTriggers.h"   // CvTriggers

///<summary>
/// An event (triggers.md § An event): an ordinary entity in Assets/Data/events/ whose payload is its `triggers`.
/// The base mapFrom dispatch parses them into the one trigger plane; the trigger engine reads them from there.
///</summary>
class CvEventInfo : public CvInfo
{
public:
	virtual const CvTriggers* getTriggers() const { return &m_triggers; }

protected:
	virtual CvTriggers* mutTriggers() { return &m_triggers; }

private:
	CvTriggers m_triggers;
};

#endif // CV_EVENT_INFO_H
