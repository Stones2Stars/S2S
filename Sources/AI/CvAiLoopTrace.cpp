#include "CvGameCoreDLL.h"
#include "CvAiLoopTrace.h"
#include "Spine/CvEventSpine.h"

namespace
{
	enum AiLoopEvent
	{
		AILOOP_RUN = 1
	};
	enum AiLoopField
	{
		AILOOPF_function = 1, AILOOPF_caller, AILOOPF_owner, AILOOPF_id, AILOOPF_passes,
		AILOOPF_pathSearches, AILOOPF_reachableSets, AILOOPF_selfMs, AILOOPF_totalMs
	};

	const char* aiLoopLinePrefix(int iEventId)
	{
		switch (iEventId)
		{
		case AILOOP_RUN: return "[AILOOP/run]";
		default:         return NULL;
		}
	}

	const char* aiLoopFieldInfo(int iFieldTag, SpineFieldType* peType)
	{
		*peType = SFT_INT;
		switch (iFieldTag)
		{
		case AILOOPF_function:      *peType = SFT_STR; return "function";
		case AILOOPF_caller:        *peType = SFT_STR; return "caller";
		case AILOOPF_owner:         return "owner";
		case AILOOPF_id:            return "id";
		case AILOOPF_passes:        return "passes";
		case AILOOPF_pathSearches:  return "pathSearches";
		case AILOOPF_reachableSets: return "reachableSets";
		case AILOOPF_selfMs:        *peType = SFT_FLOAT; return "selfMs";
		case AILOOPF_totalMs:       *peType = SFT_FLOAT; return "totalMs";
		default:                    return NULL;
		}
	}

	struct AiLoopLogRegistrar
	{
		AiLoopLogRegistrar()
		{
			spineRegisterDomain(SD_AI_LOOP, &aiLoopLinePrefix, "AiLoops.log", &aiLoopFieldInfo);
		}
	};
	AiLoopLogRegistrar s_aiLoopLogRegistrar; // static-init registration

	CvAiLoopTrace* s_pInnermostRun = NULL;

	__int64 aiLoopTicks()
	{
		LARGE_INTEGER kCounter;
		QueryPerformanceCounter(&kCounter);
		return kCounter.QuadPart;
	}

	float aiLoopMilliseconds(__int64 iTicks)
	{
		static __int64 s_iTicksPerSecond = 0;
		if (s_iTicksPerSecond == 0)
		{
			LARGE_INTEGER kFrequency;
			QueryPerformanceFrequency(&kFrequency);
			s_iTicksPerSecond = kFrequency.QuadPart;
		}
		return (float)(1000.0 * (double)iTicks / (double)s_iTicksPerSecond);
	}
}

void CvAiLoopTrace::begin()
{
	m_bActive = true;
	m_pCaller = s_pInnermostRun;
	if (m_iOwner < 0 && m_pCaller != NULL)
	{
		m_iOwner = m_pCaller->m_iOwner;
		m_iId = m_pCaller->m_iId;
	}
	m_iPathSearches = 0;
	m_iReachableSets = 0;
	m_iCalledTicks = 0;
	m_iTracingTicks = 0;
	s_pInnermostRun = this;
	m_iStartTicks = aiLoopTicks();
}

void CvAiLoopTrace::end()
{
	const __int64 iEndTicks = aiLoopTicks();
	const __int64 iTotalTicks = iEndTicks - m_iStartTicks - m_iTracingTicks;

	// Level 0: the perf log level is this domain's gate, so the AI log level must not gate it a second time.
	eventSpine().emit(CvSpineEvent(EVENTKIND_DIAGNOSTIC, SD_AI_LOOP, AILOOP_RUN, 0)
		.addStr(AILOOPF_function, m_szFunction)
		.addStr(AILOOPF_caller, m_pCaller != NULL ? m_pCaller->m_szFunction : "-")
		.addI(AILOOPF_owner, m_iOwner)
		.addI(AILOOPF_id, m_iId)
		.addI(AILOOPF_passes, m_iPasses)
		.addI(AILOOPF_pathSearches, m_iPathSearches)
		.addI(AILOOPF_reachableSets, m_iReachableSets)
		.addF(AILOOPF_selfMs, aiLoopMilliseconds(iTotalTicks - m_iCalledTicks))
		.addF(AILOOPF_totalMs, aiLoopMilliseconds(iTotalTicks)));

	s_pInnermostRun = m_pCaller;
	if (m_pCaller != NULL)
	{
		m_pCaller->m_iCalledTicks += iTotalTicks;
		m_pCaller->m_iTracingTicks += m_iTracingTicks + aiLoopTicks() - iEndTicks;
	}
}

void CvAiLoopTrace::countPathSearch()
{
	if (s_pInnermostRun != NULL)
	{
		++s_pInnermostRun->m_iPathSearches;
	}
}

void CvAiLoopTrace::countReachableSet()
{
	if (s_pInnermostRun != NULL)
	{
		++s_pInnermostRun->m_iReachableSets;
	}
}
