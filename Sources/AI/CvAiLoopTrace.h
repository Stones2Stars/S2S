#pragma once

#ifndef CV_AI_LOOP_TRACE_H
#define CV_AI_LOOP_TRACE_H

#include "BetterBTSAI.h"   // gPerfLogLevel

///<summary>
/// One run of an AI function that loops, announced as an [AILOOP/run] spine event when the function returns:
/// what ran, who called it, for whom, how many times its loops went round, and what it cost (AiLoops.log).
/// On at perf log level 2, independent of the AI log level. A count per turn is read off the log.
///</summary>
class CvAiLoopTrace
{
public:
	CvAiLoopTrace(const char* szFunction, int iOwner, int iId)
		: m_szFunction(szFunction)
		, m_iOwner(iOwner)
		, m_iId(iId)
		, m_iPasses(0)
		, m_bActive(false)
	{
		if (gPerfLogLevel >= 2)
		{
			begin();
		}
	}
	~CvAiLoopTrace()
	{
		if (m_bActive)
		{
			end();
		}
	}

	///<summary>One pass of one of the function's loops.</summary>
	void pass() { ++m_iPasses; }

	///<summary>Credits a path search to the innermost running AI function.</summary>
	static void countPathSearch();
	///<summary>Credits a reachable-plot set to the innermost running AI function.</summary>
	static void countReachableSet();

private:
	void begin();
	void end();

	const char* m_szFunction;
	int m_iOwner;                // -1 = a function with no player of its own: it takes its caller's
	int m_iId;                   // the unit, city, group or team the function runs for; -1 = none
	int m_iPasses;
	int m_iPathSearches;
	int m_iReachableSets;
	bool m_bActive;
	CvAiLoopTrace* m_pCaller;
	__int64 m_iStartTicks;
	__int64 m_iCalledTicks;      // spent in the traced AI functions this one called
	__int64 m_iTracingTicks;     // spent writing their events, which is no part of the AI's cost

	CvAiLoopTrace(const CvAiLoopTrace&);
	CvAiLoopTrace& operator=(const CvAiLoopTrace&);
};

#define AI_LOOP_TRACE(iOwner, iId) CvAiLoopTrace aiLoopTrace(__FUNCTION__, (int)(iOwner), (int)(iId))

#endif
