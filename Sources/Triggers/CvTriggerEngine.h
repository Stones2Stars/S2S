#pragma once
#ifndef CV_TRIGGER_ENGINE_H
#define CV_TRIGGER_ENGINE_H

#include "Spine/CvEventSpine.h"

//
//	CvTriggerEngine -- the #430 PAYLOAD plane, and the ONE machine that applies it. An IEventConsumer on the event
//	spine: a DOMAIN state-change arrives, the source entity's payload is resolved off its CvJson<X>Info in the
//	InfoRepo, and the appliers hand it over.
//
//	⚖ TRIGGER IS THE TOP-LEVEL CONCEPT; A GRANT IS A TRIGGER WITH A NULL CONDITION (owner) -- which is why ONE
//	machine and ONE spine domain (SD_TRIGGERS, the [TRIGGERS/*] tags) serve both. A `triggers` entry is the general
//	form (a happening, odds, an action); a `grants` block is its degenerate case, where the happening is implicit
//	(the source's own considered action), there is no condition and no roll, so the action simply applies.
//	`grants` stays a first-class AUTHORING shape (json.md §5) -- the split is about how a modder writes it, never
//	about two runtime mechanisms.
//
//	⛔ Being on the spine is the point, not an implementation detail: every evaluation ANNOUNCES itself, so a
//	payload that fires -- or fails to -- is visible. An off-loop path that rolls dice in silence is invisible on
//	both axes at once, unexercised AND uninstrumented, which is what makes that class the worst legacy to leave
//	standing. Anything the plane cannot land reports through the ONE load census (jsonNoteUnconsumed).
//
class CvTriggerEngine : public IEventConsumer
{
public:
	int wantedKinds() const { return (1 << EVENTKIND_DOMAIN); }
	void onEvent(const CvSpineEvent& kEvent);
};

//	Register the trigger consumer + its [TRIGGERS] spine domain (idempotent). Called from spineRegisterConsumers.
void triggerRegisterConsumer();

//	The choice popup's reads of a fired event's record: the text the player reads, and each choice's line and whether
//	it is offered there. The popup only shows them; the pick goes back as a message and the engine applies it.
struct EventTriggeredData;
class CvTriggerAction;
struct CvCascadeEvalCtx;
class CvCity;
class CvPlot;
CvWString triggerEventText(const EventTriggeredData& kRecord);
///<summary>The picture the record's popup shows: its carrier's art (`ui.art.image`) -- an event's, or a building's
/// whose trigger offers choices; empty when it has none.</summary>
const char* triggerEventImage(const EventTriggeredData& kRecord);
///<summary>The city the record's event happened at -- its target, whoever's it is -- or NULL when it involved none
/// or the city is gone.</summary>
CvCity* triggerEventCity(const EventTriggeredData& kRecord);
int triggerEventChoiceCount(const EventTriggeredData& kRecord);
CvWString triggerEventChoiceText(const EventTriggeredData& kRecord, int iChoice);
bool triggerEventChoiceOffered(const EventTriggeredData& kRecord, int iChoice);
///<summary>A choice's action and the context the event fired in -- its city, its plot and the evaluation there --
/// for the choice's help text. False when the record names no such choice, or its city or plot is gone.</summary>
bool triggerEventChoiceAction(const EventTriggeredData& kRecord, int iChoice, const CvTriggerAction*& pAction,
	CvCascadeEvalCtx& ec, CvCity*& pCity, const CvPlot*& pPlot);

///<summary>The action an event applies when it fires with no choice: its first entry's; NULL when the event has
/// none or offers choices. For the help text of an event another one fires.</summary>
const CvTriggerAction* triggerEventAction(int iEvent);

#endif // CV_TRIGGER_ENGINE_H
