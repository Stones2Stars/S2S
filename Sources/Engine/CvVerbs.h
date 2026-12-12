#pragma once

#ifndef CV_VERBS_H
#define CV_VERBS_H

#include <utility>
#include <vector>

class CvCity;
class CvCondition;
class CvGrants;
class CvModEntry;
class CvPlayer;
class CvPlot;
class CvTriggerAction;
class CvUnit;
struct CvCascadeEvalCtx;
struct CvCascadeEvalFlags;

///<summary>Where an action lands: the player it acts for, the city and the plot of its context, the unit that acts
/// (an outcome's; NULL elsewhere), the counterpart team, and the evaluation its conditions are asked in.</summary>
struct CvActionContext
{
	CvPlayer* player;
	CvCity* city;                        // the city a city verb lands on; NULL = none in hand
	CvPlot* plot;                        // the plot a plot verb lands on; NULL = none in hand
	CvUnit* unit;                        // the acting unit; NULL = none
	int counterpartTeam;                 // NO_TEAM = none
	const CvCascadeEvalCtx* evalCtx;     // the evaluation a verb's own condition is asked in
	bool spawnToCity;                    // the engine sends every spawn to the city (the teleport-awards option)
	CvActionContext() : player(NULL), city(NULL), plot(NULL), unit(NULL), counterpartTeam(-1), evalCtx(NULL),
		spawnToCity(false) {}
};

///<summary>What an action did where it landed, for its caller's message and its diagnostic line. `unapplied`
/// counts every verb the action authors that did not land here, so a line can never claim more than happened.</summary>
struct CvActionReport
{
	std::vector<std::pair<int, int> > amounts;   // (grant channel key, human amount) handed over
	std::vector<int> placedBonuses;
	std::vector<int> placedFeatures;
	std::vector<int> placedImprovements;
	std::vector<std::pair<CvUnit*, bool> > spawned;   // each spawned unit, and whether it arrived in the city
	std::vector<int> promoted;                   // the promotions the acting unit took
	int buildings;
	int units;
	int occupationReduced;
	int happinessTurns;
	bool terraformed;
	bool founded;
	int unapplied;
	CvActionReport() : buildings(0), units(0), occupationReduced(0), happinessTurns(0), terraformed(false),
		founded(false), unapplied(0) {}
};

//
//	CvVerbs -- the action verbs' appliers (docs/specs/json/01-the-big-picture.md: each verb has ONE applier, and every
//	plane that authors it -- a unit's outcome, a trigger, an event's choice -- calls that applier), and `apply`, the
//	one dispatch of an action's verbs onto them.
//
//	Purely-organizational static-methods class: no data members, never instantiated (docs/reference/engine.md).
//
class CvVerbs
{
public:
	///<summary>
	/// THE action dispatch: every verb the action authors, applied in its context through the appliers below. A verb
	/// this context cannot land counts as unapplied. `fires` and `consumes` are the caller's -- a fire sets the next
	/// trigger off through the trigger engine, and the acting unit is spent only after its caller is done with it.
	///</summary>
	static void apply(const CvTriggerAction& action, const CvActionContext& context, CvActionReport& report);

	///<summary>`research`: points into the tech the player is researching. False when nothing is being
	/// researched, so nothing landed.</summary>
	static bool research(CvPlayer& player, int iPoints);

	///<summary>`spawns`: the unit is created on the plot through the one creation step, and has had its turn.
	/// NULL when it could not be created.</summary>
	static CvUnit* spawn(CvPlayer& player, int eUnit, const CvPlot& plot);

	///<summary>`revolution` (shorter unrest): the city's occupation timer runs down by up to N turns, never past
	/// zero. Answers how many turns it ran down.</summary>
	static int reduceOccupation(CvCity& city, int iTurns);

	///<summary>
	/// Whether the action can land in this context: every verb with a rule about where it lands -- a placed bonus,
	/// feature or improvement, a granted building in the city -- asked through the same query its applier uses.
	/// The engine picks only such a context, and offers only such a choice (triggers.md).
	///</summary>
	static bool canLand(const CvTriggerAction& action, const CvActionContext& context);

	///<summary>Whether the plot can hold this bonus, feature or improvement -- the ONE home of the rule its placer
	/// obeys.</summary>
	static bool canPlaceBonus(const CvPlot& plot, int eBonus);
	static bool canPlaceFeature(const CvPlot& plot, int eFeature);
	static bool canPlaceImprovement(const CvPlot& plot, int eImprovement);

	///<summary>`places`: a bonus, a feature or an improvement onto the plot, where the plot can hold it (json §8).
	/// The id's kind is the info it names. False when the plot cannot hold it, so nothing was placed.</summary>
	static bool placeBonus(CvPlot& plot, int eBonus);
	static bool placeFeature(CvPlot& plot, int eFeature);
	static bool placeImprovement(CvPlot& plot, int eImprovement);

	///<summary>A granted building placed in one city, where its own `requires.build` and the entry's condition hold
	/// for that receiving city (the one placement gate). Answers 1 when it was placed.</summary>
	static int placeGrantedBuilding(CvCity* pCity, int eBuilding, const CvCondition* pEnabled, const CvCascadeEvalFlags& kFlags);

	///<summary>A uniformly random map plot on which the condition holds for this player (and acting unit), or NULL
	/// when none does. One draw on the synchronized stream, taken only when there is a choice.</summary>
	static CvPlot* randomPlotWhere(const CvCondition* pCondition, const CvPlayer& player, const CvUnit* pUnit);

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
