//
//	CvStatusConsumer -- ticks the status stores on the steps of a player's turn (see the header).
//

#include "CvGameCoreDLL.h"
#include "Engine/CvStatusConsumer.h"
#include "Engine/CvStatus.h"
#include "Spine/CvEventSpine.h"
#include "AI/CvPlayerAI.h"   // GET_PLAYER
#include "Engine/CvCity.h"
#include "Engine/CvUnit.h"

namespace
{
	//	What the player held when its own step began, for the status that reduces only if held then.
	bool s_abHeldAtStepStart[MAX_PLAYERS][NUM_PLAYER_STATUSES];
	//	Whether the player's own step is running, and which of its city-step ticks have run in it: a player's
	//	statuses reduce once a turn, never again on the other maps' passes.
	bool s_abInOwnStep[MAX_PLAYERS];
	bool s_abTicked[MAX_PLAYERS][2];

	void sc_tickPlayer(int iPlayer, PlayerStatusTick eStep)
	{
		if (!s_abInOwnStep[iPlayer] || s_abTicked[iPlayer][eStep])
		{
			return;
		}
		s_abTicked[iPlayer][eStep] = true;
		GET_PLAYER((PlayerTypes)iPlayer).doStatusTurn(eStep, s_abHeldAtStepStart[iPlayer]);
	}

	//	The fan (state.md): each city status mirroring a player status holds while its owner holds that status.
	void sc_landMirrors(CvCity& city, const CvPlayer& owner)
	{
		for (int iStatus = 0; iStatus < NUM_CITY_STATUSES; ++iStatus)
		{
			if (CITY_STATUS_MIRRORS[iStatus] >= 0)
			{
				city.setStatus((CityStatus)iStatus, owner.getStatus((PlayerStatus)CITY_STATUS_MIRRORS[iStatus]));
			}
		}
	}

	void sc_onEvent(const CvSpineEvent& kEvent)
	{
		const int iPlayer = kEvent.iC;
		if (iPlayer < 0 || iPlayer >= MAX_PLAYERS)
		{
			return;
		}
		CvPlayer& player = GET_PLAYER((PlayerTypes)iPlayer);
		switch (kEvent.iEventId)
		{
		case SEVT_EMPIRE_TURN_STARTED:
			s_abInOwnStep[iPlayer] = true;
			s_abTicked[iPlayer][PLAYERSTATUS_TICK_CITIES_STARTED] = false;
			s_abTicked[iPlayer][PLAYERSTATUS_TICK_CITIES_ENDED] = false;
			for (int iStatus = 0; iStatus < NUM_PLAYER_STATUSES; ++iStatus)
			{
				s_abHeldAtStepStart[iPlayer][iStatus] = player.hasStatus((PlayerStatus)iStatus);
			}
			break;
		case SEVT_EMPIRE_TURN_ENDED:
			s_abInOwnStep[iPlayer] = false;
			break;
		case SEVT_CITIES_TURN_STARTED:
			// before anything in a city's turn re-applies a status
			foreach_(CvCity* pCity, player.cities_safe())
			{
				pCity->doStatusTurn(CITYSTATUS_TICK_CITIES_STARTED);
			}
			sc_tickPlayer(iPlayer, PLAYERSTATUS_TICK_CITIES_STARTED);
			break;
		case SEVT_CITIES_TURN_ENDED:
			// once the cities' deposits are done
			foreach_(CvCity* pCity, player.cities_safe())
			{
				pCity->doStatusTurn(CITYSTATUS_TICK_CITIES_ENDED);
			}
			sc_tickPlayer(iPlayer, PLAYERSTATUS_TICK_CITIES_ENDED);
			break;
		case SEVT_EMPIRE_STATUS_ADDED:
		case SEVT_EMPIRE_STATUS_REMOVED:
		{
			// the player's status starting or ending, landed on each of its cities, on every map
			std::vector<CvCity*> cities;
			player.getCitiesOnEveryMap(cities);
			for (size_t iCity = 0; iCity < cities.size(); ++iCity)
			{
				sc_landMirrors(*cities[iCity], player);
			}
			break;
		}
		case SEVT_CITY_OWNER_ADDED:
		{
			// a city founded, acquired or loaded takes its owner's statuses
			CvCity* pCity = player.getCity(kEvent.iSrcLoc);
			if (pCity != NULL)
			{
				sc_landMirrors(*pCity, player);
			}
			break;
		}
		case SEVT_UNITS_TURN_STARTED:
			// the units step runs the units standing on the map
			foreach_(CvUnit* pUnit, player.units_safe())
			{
				if (pUnit->plot() != NULL)
				{
					pUnit->doStatusTurn();
				}
			}
			break;
		default:
			break;
		}
	}

	class StatusSpineConsumer : public IEventConsumer
	{
	public:
		int wantedKinds() const { return (1 << EVENTKIND_DOMAIN); }
		void onEvent(const CvSpineEvent& kEvent) { sc_onEvent(kEvent); }
	};

	StatusSpineConsumer s_statusConsumer;
	bool s_bStatusRegistered = false;
}

void statusRegisterConsumer()
{
	if (s_bStatusRegistered)
	{
		return;
	}
	s_bStatusRegistered = true;
	eventSpine().registerConsumer(&s_statusConsumer);
}
