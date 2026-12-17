#pragma once
#ifndef CV_EVENT_INFO_H
#define CV_EVENT_INFO_H

#include "CvInfo.h"       // JSON-info base (mapFrom); on /I -> bare include
#include "CvTriggers.h"   // CvTriggers
#include "CvGate.h"       // CvGate -- the entity-level enabled / disabled

///<summary>
/// An event (triggers.md § An event): an ordinary entity in Assets/Data/events/ whose payload is its `triggers`.
/// The base mapFrom dispatch parses them into the one trigger plane; the trigger engine reads them from there.
///</summary>
class CvEventInfo : public CvInfo
{
public:
	virtual const CvTriggers* getTriggers() const { return &m_triggers; }
	virtual const CvGate* getGate() const { return &m_gate; }
	///<summary>The loops the event is a candidate of (json §8): an event carrying one is never a random candidate.</summary>
	virtual const CvClassificationBlock* getEventCategories() const { return &m_categories; }

protected:
	virtual CvTriggers* mutTriggers() { return &m_triggers; }
	virtual CvGate* mutGate() { return &m_gate; }
	virtual CvClassificationBlock* mutEventCategories() { return &m_categories; }

private:
	CvTriggers m_triggers;
	CvGate m_gate;
	CvClassificationBlock m_categories;
};

#endif // CV_EVENT_INFO_H
