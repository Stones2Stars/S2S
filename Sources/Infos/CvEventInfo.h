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
	virtual void mapFrom(const picojson::value& entity);
	virtual const CvTriggers* getTriggers() const { return &m_triggers; }
	virtual const CvGate* getGate() const { return &m_gate; }

	///<summary>The picture the event's popup shows above its text (`ui.art.image`); empty when it has none.</summary>
	const char* getImage() const { return m_szImage.c_str(); }

protected:
	virtual CvTriggers* mutTriggers() { return &m_triggers; }
	virtual CvGate* mutGate() { return &m_gate; }

private:
	CvTriggers m_triggers;
	CvGate m_gate;
	std::string m_szImage;
};

#endif // CV_EVENT_INFO_H
