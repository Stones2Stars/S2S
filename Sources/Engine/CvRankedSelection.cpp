#include "CvGameCoreDLL.h"
#include "Engine/CvRankedSelection.h"
#include "Engine/CvCity.h"
#include "Engine/CvPlot.h"
#include "Engine/CvGameCoreUtils.h"   // plotDistance
#include "Infos/CvModEntry.h"         // modSegmentCached -- the metric's interned id
#include <algorithm>

namespace
{
	int rs_citySizeSegment()
	{
		static int iCache = -1;
		return modSegmentCached("CITY_SIZE", iCache);
	}

	int rs_distanceSegment()
	{
		static int iCache = -1;
		return modSegmentCached("DISTANCE", iCache);
	}

	// CITY_SIZE is the engine's own population rank within the owner's cities (1 = largest, no two equal), negated so
	// a higher score is a larger city.
	int rs_score(const CvCity& city, int iMetricSegment, const CvPlot* pOrigin)
	{
		if (iMetricSegment == rs_citySizeSegment())
		{
			return -city.findPopulationRank();
		}
		if (pOrigin != NULL)
		{
			return plotDistance(pOrigin->getX(), pOrigin->getY(), city.getX(), city.getY());
		}
		return 0;
	}

	bool rs_lowerFirst(const std::pair<int, int>& left, const std::pair<int, int>& right)
	{
		return left.first < right.first;
	}

	bool rs_higherFirst(const std::pair<int, int>& left, const std::pair<int, int>& right)
	{
		return right.first < left.first;
	}
}

bool CvRankedSelection::hasMetric(int iMetricSegment)
{
	return iMetricSegment >= 0 && (iMetricSegment == rs_citySizeSegment() || iMetricSegment == rs_distanceSegment());
}

void CvRankedSelection::orderAndCut(std::vector<CvCity*>& cities, int iMetricSegment, bool bDescending, const CvPlot* pOrigin, int iCount)
{
	// the cities nearest a place are the ones around it: the city standing on it is not among them
	if (iMetricSegment == rs_distanceSegment() && pOrigin != NULL)
	{
		std::vector<CvCity*> around;
		around.reserve(cities.size());
		for (size_t i = 0; i < cities.size(); ++i)
		{
			if (cities[i]->plot() != pOrigin)
			{
				around.push_back(cities[i]);
			}
		}
		cities.swap(around);
	}
	if (hasMetric(iMetricSegment))
	{
		std::vector<std::pair<int, int> > scored;
		scored.reserve(cities.size());
		for (size_t i = 0; i < cities.size(); ++i)
		{
			scored.push_back(std::make_pair(rs_score(*cities[i], iMetricSegment, pOrigin), (int)i));
		}
		std::stable_sort(scored.begin(), scored.end(), bDescending ? rs_higherFirst : rs_lowerFirst);
		std::vector<CvCity*> ordered;
		ordered.reserve(cities.size());
		for (size_t i = 0; i < scored.size(); ++i)
		{
			ordered.push_back(cities[scored[i].second]);
		}
		cities.swap(ordered);
	}
	if (iCount >= 0 && (int)cities.size() > iCount)
	{
		cities.resize(iCount);
	}
}
