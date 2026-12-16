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
struct CvTriggerSpread;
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
	int counterpartPlayer;               // the counterpart empire; NO_PLAYER = none
	const CvCascadeEvalCtx* evalCtx;     // the evaluation a verb's own condition is asked in
	bool spawnToCity;                    // the engine sends every spawn to the city (the teleport-awards option)
	CvPlayer* unitReceiver;              // who a spawned or granted unit belongs to; NULL = the player
	CvPlot* selfFeature;                 // the plot whose feature is the action's own carrier (`destroy: self`)
	int eventId;                         // the event whose action this is, which the store a value is left in records; -1 = none
	CvActionContext() : player(NULL), city(NULL), plot(NULL), unit(NULL), counterpartTeam(-1), counterpartPlayer(-1), evalCtx(NULL),
		spawnToCity(false), unitReceiver(NULL), selfFeature(NULL), eventId(-1) {}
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
	int occupationReduced;
	int happinessTurns;
	int happinessSize;                           // the size of the happiness status it added
	int healed;                                  // units set to full health
	bool terraformed;
	bool founded;
	bool destroyedSelf;
	int destroyed;                               // things a `destroy` removed: buildings, plot things, units
	int collateralHit;                           // units `collateral` damaged
	int relations;                               // wars declared and peaces made
	int spread;                                  // cities a religion or corporation spread into
	int deposited;                               // values the action left in a store (json §5)
	int granted;                                 // civics, resources and specialists a grant handed over, and policies set
	int timers;                                  // timers a duration ran: a city's, or the empire's anarchy
	int unapplied;
	///<summary>The city `destroy: self` names when the city is the object the action happens on. It is not
	/// destroyed here: the caller disbands it once nothing it still does reads the city.</summary>
	CvCity* selfCity;
	CvActionReport() : buildings(0), occupationReduced(0), happinessTurns(0), happinessSize(0), healed(0), terraformed(false),
		founded(false), destroyedSelf(false), destroyed(0), collateralHit(0), relations(0), spread(0), deposited(0),
		granted(0), timers(0), unapplied(0), selfCity(NULL) {}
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

	///<summary>`research`: points into eTech, or into the tech the player is researching when eTech is NO_TECH.
	/// False when there is no tech to put them into, so nothing landed.</summary>
	static bool research(CvPlayer& player, int iPoints, TechTypes eTech);

	///<summary>`spawns` and a granted unit: created on the plot through the one creation step, with the given AI
	/// (-1 = its default), an exile moved off the plot it surfaced on, and its turn spent. Nothing about the unit
	/// is checked: whether it appears is the trigger's question, never the spawn's. NULL when creation failed.</summary>
	static CvUnit* spawn(CvPlayer& receiver, int eUnit, int eUnitAI, const CvPlot& plot);

	///<summary>`heal: "full"`: up to N damaged units of the city's team on its plot, picked at random off the
	/// synchronized stream, set to full health. Answers how many were healed.</summary>
	static int healFull(CvCity& city, int iCount);

	///<summary>`promote`: the unit takes the promotion when it does not hold it and the promotion system allows it
	/// (canAcquirePromotion, Promote | ForFree). False when it did not take it.</summary>
	static bool promote(CvUnit& unit, int ePromotion);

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
	static bool canPlaceBonus(const CvPlot& plot, int eBonus, int eAsTerrain = -1, int eAsFeature = -1,
		bool bAsNoBonus = false, bool bAsNoFeature = false);
	///<summary>The feature's rule, optionally asked of the plot as the action leaves it before placing: terraformed to
	/// eAsTerrain (-1 = not), and its bonus or improvement destroyed. A feature already on the plot
	/// does not stand in the way: placing replaces it.</summary>
	static bool canPlaceFeature(const CvPlot& plot, int eFeature, int eAsTerrain = -1, bool bAsNoBonus = false,
		bool bAsNoImprovement = false);
	static bool canPlaceImprovement(const CvPlot& plot, int eImprovement);

	///<summary>`destroy` on a plot: its improvement, bonus, feature or route (eKind, a CvTriggerDestroyKind) -- iId,
	/// or whatever is there when -1. False when the plot holds none.</summary>
	static bool destroyOnPlot(CvPlot& plot, int eKind, int iId);
	///<summary>`destroy` of a city's buildings: eBuilding, or with -1 between iMin and iMax of the ones it may lose
	/// -- any it holds that is neither a wonder nor placed by the engine -- picked off the synchronized stream.
	/// Answers how many it lost.</summary>
	static int destroyBuildings(CvCity& city, int eBuilding, int iMin, int iMax);
	///<summary>The buildings a `random` building destroy picks among: any the city holds that is neither a wonder
	/// nor placed by the engine (a band's effect building, an autoBuild).</summary>
	static void destroyableBuildings(const CvCity& city, std::vector<BuildingTypes>& out);
	///<summary>`collateral` as a one-shot: iDamage percent of their health to the units on the plot, never past
	/// iLimit percent, at most iMaxUnits of them (0 = all) picked off the synchronized stream. Answers how many it
	/// hit.</summary>
	static int collateral(CvPlot& plot, int iDamage, int iLimit, int iMaxUnits);

	///<summary>`war`: the player's team declares war on the counterpart team, where that declaration is allowed.
	/// False when it is not, or there is no counterpart.</summary>
	static bool declareWar(const CvPlayer& player, int eCounterpartTeam);
	///<summary>`forcePeace`: the player's team and the counterpart team make peace, where they are at war and may.
	/// False when they are not, or there is no counterpart.</summary>
	static bool forcePeace(const CvPlayer& player, int eCounterpartTeam);
	static bool canDeclareWar(const CvPlayer& player, int eCounterpartTeam);
	static bool canForcePeace(const CvPlayer& player, int eCounterpartTeam);

	///<summary>`spread`: a founded religion (or corporation) into the city, as a missionary spreads it -- certain at
	/// strength 100, else that percent off the synchronized stream. False when the city already has it, it is not
	/// founded, or the roll misses.</summary>
	static bool spreadInto(CvCity& city, bool bCorporation, int iId, int iStrength);

	///<summary>
	/// `purge` -- the inquisition, for a religion or a corporation (json §5): at the inquisition's odds, which a holy
	/// city (a headquarters) lowers, the city loses every religion but eActor's state religion -- or every
	/// corporation but the one it is the headquarters of -- or the one iId names, with the buildings that require
	/// them; a removed holy city moves to the player with most of that religion. Players who see it and hold a
	/// removed faith remember it. Answers whether the roll succeeded; iCompensationGold gains what was removed is
	/// worth, which the caller hands out or not.
	///</summary>
	static bool purge(CvCity& city, PlayerTypes eActor, bool bCorporation, int iId, int& iCompensationGold);
	///<summary>A great person's discovery research for a team: iBase plus iMultiplier per citizen of the team,
	/// scaled by game speed, and no more than eTech has left (NO_TECH = no cap). The one formula the great person's
	/// mission and the `discover` verb both read.</summary>
	static int discoverResearch(TeamTypes eTeam, int iBase, int iMultiplier, TechTypes eTech);
	///<summary>`discover` (json §5, as a great person authors it): that research into the tech the engine picks
	/// for the player (getDiscoveryTech). Answers the research handed over; 0 when there is no tech to pick.</summary>
	static int discover(CvPlayer& player, int iBase, int iMultiplier);

	///<summary>Whether a purge finds something to take from the city.</summary>
	static bool canPurge(const CvCity& city, PlayerTypes eActor, bool bCorporation, int iId);

	///<summary>`places`: a bonus, a feature or an improvement onto the plot, where the plot can hold it (json §8).
	/// The id's kind is the info it names. False when the plot cannot hold it, so nothing was placed.</summary>
	static bool placeBonus(CvPlot& plot, int eBonus);
	static bool placeFeature(CvPlot& plot, int eFeature);
	static bool placeImprovement(CvPlot& plot, int eImprovement);

	///<summary>A granted building placed in one city, where its own `requires.build` and the entry's condition hold
	/// for that receiving city (the one placement gate). Answers 1 when it was placed.</summary>
	static int placeGrantedBuilding(CvCity* pCity, int eBuilding, const CvCondition* pEnabled, const CvCascadeEvalFlags& kFlags);

	///<summary>The building a combination of tags describes that can stand in that city (json §5): the first whose own
	/// requirements and the entry's condition hold there, so `IS_SHRINE` in a holy city is that religion's shrine.
	/// -1 when none can, or there is no city.</summary>
	static int pickBuilding(const CvCity* pCity, const CvCondition* pTags, const CvCondition* pEnabled, const CvCascadeEvalFlags& kFlags);

	///<summary>How many a grant entry hands over: its count entries summed at their expected value
	/// (`{ "value": 8, "per": "WORLD_SIZE_MULTIPLIER" }`), else iCount when it authors none.</summary>
	static int grantedCount(const std::vector<CvModEntry*>* pEntries, int iCount, const CvActionContext& context);

	///<summary>How many cities a plural `spread` reaches at most: its `max` as authored, or what its token or entry
	/// counts in that evaluation (`DEFAULT_PLAYER_COUNT`, json §3.1); 0 = every city.</summary>
	static int spreadMaxCities(const CvTriggerSpread& kSpread, const CvCascadeEvalCtx& ec);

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
	/// The human amount grant entry i hands over to this player and city: a `flat` as authored; a `percent` as that
	/// percent of what its channel holds -- the cost of the research in progress for research, or of the tech a
	/// `techs` key names, the city's stored food for food, the city's population for population (json §8).
	/// bExpected takes a range's middle with no draw, for a text. False when the entry has nothing to hand over
	/// here: a named tech the team holds, any other named target, or a percent whose channel holds nothing here.
	///</summary>
	static bool grantedAmount(const CvGrants& grant, size_t i, const CvPlayer& player, const CvCity* pCity,
		const CvCascadeEvalCtx& ec, bool bExpected, int& iAmount);

	///<summary>
	/// The cities a plural `cities` entry reaches (json §3.3, §5): the player's cities its `enabled` admits, each
	/// asked in its own evaluation, then ordered by its metric -- a distance measured from pOrigin's plot -- and cut
	/// to its reach: `max`, or a count drawn within `min` and `max` off the synchronized stream. bExpected takes the
	/// middle of that range with no draw, for a valuation.
	///</summary>
	static void reachedCities(const CvModEntry& entry, const CvPlayer& player, const CvCity* pOrigin, bool bExpected,
		std::vector<CvCity*>& out);

	///<summary>
	/// A grant's amounts (json §5), handed over once. Each channel lands on its receiver: food, production,
	/// culture and population on the city; gold and research on the player, research into the tech a `techs` key
	/// names when it names one; experience on the unit in context;
	/// espionage as points against the counterpart team; the commerce yield split by the player's sliders. Every amount landed is appended to
	/// `applied` as (channel key, human amount). Answers how many entries could not land here -- a target, a
	/// percent with nothing to take it of, a channel with no receiver -- so the caller reports them.
	///</summary>
	static int handOver(const CvGrants& grant, CvPlayer& player, CvCity* pCity, CvUnit* pUnit, int eCounterpartTeam,
		const CvCascadeEvalCtx& ec, std::vector<std::pair<int, int> >& applied);

private:
	CvVerbs();                              // never instantiated
	CvVerbs(const CvVerbs&);
	CvVerbs& operator=(const CvVerbs&);
};

#endif // CV_VERBS_H
