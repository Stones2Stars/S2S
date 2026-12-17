#pragma once
#ifndef CV_EVENT_CHOICE_AI_H
#define CV_EVENT_CHOICE_AI_H

class CvTriggerAction;
struct CvActionContext;

///<summary>
/// The AI's valuation of an event's choice (triggers.md, what a choice offers): what its action does, in gold, so the
/// choices of one event compare on one scale. A building or a unit is worth twice its production cost, a value left
/// on a city counts each turn over a 20-turn horizon, and a follow-up event by its odds. A verb with no worth in gold
/// adds nothing and is counted, so the pick's line says how much of the action went unvalued.
///</summary>
class CvEventChoiceAI
{
public:
	///<summary>What the action is worth to the player in context, in gold. iUnvalued counts the verbs it carries
	/// that add nothing because they have no worth in gold; iDepth bounds the follow-up events it looks into.</summary>
	static int actionValue(const CvTriggerAction& action, const CvActionContext& context, int iDepth, int& iUnvalued);
};

#endif // CV_EVENT_CHOICE_AI_H
