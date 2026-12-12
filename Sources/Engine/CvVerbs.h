#pragma once

#ifndef CV_VERBS_H
#define CV_VERBS_H

#include <utility>
#include <vector>

class CvCity;
class CvGrants;
class CvModEntry;
class CvPlayer;
class CvPlot;
class CvUnit;
struct CvCascadeEvalCtx;

//
//	CvVerbs -- the action verbs' appliers (docs/specs/json/01-the-big-picture.md: each verb has ONE applier, and every
//	plane that authors it -- a unit's outcome, a trigger, an event's choice -- calls that applier). A verb whose effect
//	is one mutator of the object it lands on (`food` is CvCity::changeFood, `gold` CvPlayer::changeGold) has that
//	mutator as its applier; the verbs here are the ones with more to them than one call.
//
//	Purely-organizational static-methods class: no data members, never instantiated (docs/reference/engine.md).
//
class CvVerbs
{
public:
	///<summary>`research`: points into the tech the player is researching. False when nothing is being
	/// researched, so nothing landed.</summary>
	static bool research(CvPlayer& player, int iPoints);

	///<summary>`spawns`: the unit is created on the plot through the one creation step, and has had its turn.
	/// NULL when it could not be created.</summary>
	static CvUnit* spawn(CvPlayer& player, int eUnit, const CvPlot& plot);

	///<summary>`revolution` (shorter unrest): the city's occupation timer runs down by up to N turns, never past
	/// zero. Answers how many turns it ran down.</summary>
	static int reduceOccupation(CvCity& city, int iTurns);

	///<summary>`greatPeople`: great-person points in the city, and towards one great person when it is
	/// named.</summary>
	static void greatPeople(CvCity& city, int iPoints, int eGreatPerson);

	///<summary>`places`: a bonus, a feature or an improvement onto the plot, where the plot can hold it (json §8).
	/// The id's kind is the info it names. False when the plot cannot hold it, so nothing was placed.</summary>
	static bool placeBonus(CvPlot& plot, int eBonus);
	static bool placeFeature(CvPlot& plot, int eFeature);
	static bool placeImprovement(CvPlot& plot, int eImprovement);

	///<summary>The amount one compiled grant entry hands over in this context, ×100: 0 while its gate is closed or
	/// its audience is not the asking player's, scaled by its `per`, a range drawn off the synchronized
	/// stream.</summary>
	static int entryAmount(const CvModEntry& entry, const CvCascadeEvalCtx& ec);
	///<summary>The same with no draw -- a range's middle -- for a valuation or a text.</summary>
	static int expectedAmount(const CvModEntry& entry, const CvCascadeEvalCtx& ec);

	///<summary>
	/// A grant's amounts (json §5), handed over once. Each channel lands on its receiver: food, production,
	/// culture and population on the city; gold and research on the player; espionage as points against the
	/// counterpart team; the commerce yield split by the player's sliders. Every amount landed is appended to
	/// `applied` as (channel key, human amount). Answers how many entries could not land here -- a target, a
	/// percent, a channel with no receiver -- so the caller reports them.
	///</summary>
	static int handOver(const CvGrants& grant, CvPlayer& player, CvCity* pCity, int eCounterpartTeam,
		const CvCascadeEvalCtx& ec, std::vector<std::pair<int, int> >& applied);

private:
	CvVerbs();                              // never instantiated
	CvVerbs(const CvVerbs&);
	CvVerbs& operator=(const CvVerbs&);
};

#endif // CV_VERBS_H
