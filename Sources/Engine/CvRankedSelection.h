#pragma once

#ifndef CV_RANKED_SELECTION_H
#define CV_RANKED_SELECTION_H

#include <vector>

class CvCity;
class CvPlot;

///<summary>The one ordering step (json §3.3): the full candidate set in, the set ordered by a metric and cut out.
/// It knows neither what produced the set nor who consumes it. A metric is keyed by its interned segment id.</summary>
class CvRankedSelection
{
public:
	///<summary>Whether the metric is one the step can score: `CITY_SIZE` (the engine's population rank,
	/// CvCity::findPopulationRank) or `DISTANCE` (plot distance from the origin).</summary>
	static bool hasMetric(int iMetricSegment);

	///<summary>Orders the cities by the metric, ascending or descending, measured from pOrigin for a distance, and
	/// keeps the first iCount of them (all of them when iCount is negative). Equal scores keep the set's order. A
	/// distance ranks the cities around the origin, so the city standing on it is left out.</summary>
	static void orderAndCut(std::vector<CvCity*>& cities, int iMetricSegment, bool bDescending, const CvPlot* pOrigin, int iCount);
};

#endif // CV_RANKED_SELECTION_H
