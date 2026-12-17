//------------------------------------------------------------------------------------------------
//  FILE:    BuildsRepo.cpp
//------------------------------------------------------------------------------------------------
#include "CvGameCoreDLL.h"
#include "BuildsRepo.h"
#include "Defines/CvGlobals.h"
#include "CvImprovementInfo.h"
#include "CvInfos.h"

BuildsRepo& BuildsRepo::get()
{
	static BuildsRepo s_instance;
	return s_instance;
}

BuildsRepo::BuildsRepo()
{
}

BuildsRepo::~BuildsRepo()
{
}

void BuildsRepo::rebuild()
{
	PROFILE_EXTRA_FUNC();

	m_improvementBuilds.clear();
	m_routeBuilds.clear();
	m_cultureBuilds.clear();
	m_militaryImprovements.clear();
	m_garrisonedImprovements.clear();

	const int iNumBuilds = GC.getNumBuildInfos();
	for (int iI = 0; iI < iNumBuilds; ++iI)
	{
		const CvBuildInfo& kBuild = GC.getBuildInfo((BuildTypes)iI);
		const ImprovementTypes eImprovement = (ImprovementTypes)kBuild.getImprovement();
		if (eImprovement != NO_IMPROVEMENT)
		{
			m_improvementBuilds.push_back((BuildTypes)iI);
			if (GC.getImprovementInfo(eImprovement).getFlatCommerce(COMMERCE_CULTURE, CASC_SCOPE_PLOT) > 0)
			{
				m_cultureBuilds.push_back((BuildTypes)iI);
			}
		}
		if (kBuild.getRoute() != NO_ROUTE)
		{
			m_routeBuilds.push_back((BuildTypes)iI);
		}
	}

	const int iNumImprovements = GC.getNumImprovementInfos();
	for (int iI = 0; iI < iNumImprovements; ++iI)
	{
		const CvImprovementInfo& kImprovement = GC.getImprovementInfo((ImprovementTypes)iI);
		if (kImprovement.isMilitaryStructure())
		{
			m_militaryImprovements.push_back((ImprovementTypes)iI);
		}
		if (kImprovement.isMilitaryStructure() || kImprovement.isUpgradeRequiresFortify())
		{
			m_garrisonedImprovements.push_back((ImprovementTypes)iI);
		}
	}
}

const std::vector<BuildTypes>& BuildsRepo::improvementBuilds() const
{
	return m_improvementBuilds;
}

const std::vector<BuildTypes>& BuildsRepo::routeBuilds() const
{
	return m_routeBuilds;
}

const std::vector<BuildTypes>& BuildsRepo::cultureBuilds() const
{
	return m_cultureBuilds;
}

const std::vector<ImprovementTypes>& BuildsRepo::militaryImprovements() const
{
	return m_militaryImprovements;
}

const std::vector<ImprovementTypes>& BuildsRepo::garrisonedImprovements() const
{
	return m_garrisonedImprovements;
}
