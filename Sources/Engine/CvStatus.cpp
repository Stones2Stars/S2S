//
//	CvStatusStore -- the held instances of every scope's statuses (see Engine/CvStatus.h, docs/specs/state.md).
//

#include "CvGameCoreDLL.h"
#include "Engine/CvStatus.h"

int CvStatusStore::turns(int iStatus) const
{
	int iTurns = 0;
	for (size_t i = 0; i < m_instances.size(); ++i)
	{
		if (m_instances[i].iStatus == iStatus && m_instances[i].iTurns > iTurns)
		{
			iTurns = m_instances[i].iTurns;
		}
	}
	return iTurns;
}

bool CvStatusStore::holds(int iStatus) const
{
	return turns(iStatus) > 0;
}

int CvStatusStore::heldSize(int iStatus, bool bDebuffs) const
{
	int iSize = 0;
	for (size_t i = 0; i < m_instances.size(); ++i)
	{
		const CvStatusInstance& kStatus = m_instances[i];
		if (kStatus.iStatus == iStatus && (bDebuffs ? kStatus.iSize < 0 : kStatus.iSize > 0))
		{
			iSize += bDebuffs ? -kStatus.iSize : kStatus.iSize;
		}
	}
	return iSize;
}

void CvStatusStore::set(int iStatus, int iTurns, std::vector<CvStatusCrossing>& crossings)
{
	for (size_t i = 0; i < m_instances.size(); ++i)
	{
		CvStatusInstance& kStatus = m_instances[i];
		if (kStatus.iStatus != iStatus || kStatus.iSize != 0)
		{
			continue;
		}
		if (iTurns > 0)
		{
			kStatus.iTurns = iTurns;
			return;
		}
		const CvStatusCrossing kEnded = { iStatus, 0, 0, false };
		m_instances.erase(m_instances.begin() + i);
		crossings.push_back(kEnded);
		return;
	}
	if (iTurns > 0)
	{
		const CvStatusInstance kStatus = { iStatus, 0, iTurns };
		const CvStatusCrossing kBegan = { iStatus, 0, iTurns, true };
		m_instances.push_back(kStatus);
		crossings.push_back(kBegan);
	}
}

void CvStatusStore::add(int iStatus, int iSize, int iTurns, std::vector<CvStatusCrossing>& crossings)
{
	// a status with no size is the one instance set() keeps, never a second one beside it
	if (iTurns <= 0 || iSize == 0)
	{
		return;
	}
	const CvStatusInstance kStatus = { iStatus, iSize, iTurns };
	const CvStatusCrossing kBegan = { iStatus, iSize, iTurns, true };
	m_instances.push_back(kStatus);
	crossings.push_back(kBegan);
}

void CvStatusStore::tick(int iStatus, std::vector<CvStatusCrossing>& crossings)
{
	for (size_t i = m_instances.size(); i-- > 0;)
	{
		CvStatusInstance& kStatus = m_instances[i];
		if (kStatus.iStatus != iStatus)
		{
			continue;
		}
		if (--kStatus.iTurns <= 0)
		{
			const CvStatusCrossing kEnded = { kStatus.iStatus, kStatus.iSize, 0, false };
			m_instances.erase(m_instances.begin() + i);
			crossings.push_back(kEnded);
		}
	}
}

void CvStatusStore::tickAll(std::vector<CvStatusCrossing>& crossings)
{
	for (size_t i = m_instances.size(); i-- > 0;)
	{
		CvStatusInstance& kStatus = m_instances[i];
		if (--kStatus.iTurns <= 0)
		{
			const CvStatusCrossing kEnded = { kStatus.iStatus, kStatus.iSize, 0, false };
			m_instances.erase(m_instances.begin() + i);
			crossings.push_back(kEnded);
		}
	}
}

void CvStatusStore::takeInstances(std::vector<CvStatusInstance>& out)
{
	out.swap(m_instances);
	m_instances.clear();
}

void CvStatusStore::dropUnannounced(int iStatus)
{
	for (size_t i = m_instances.size(); i-- > 0;)
	{
		if (m_instances[i].iStatus == iStatus)
		{
			m_instances.erase(m_instances.begin() + i);
		}
	}
}

void CvStatusStore::clear()
{
	m_instances.clear();
}

int CvStatusStore::count() const
{
	return (int)m_instances.size();
}

const CvStatusInstance& CvStatusStore::instance(int iIndex) const
{
	return m_instances[iIndex];
}

void CvStatusStore::resize(int iCount)
{
	m_instances.resize(std::max(0, iCount));
}

CvStatusInstance& CvStatusStore::mutableInstance(int iIndex)
{
	return m_instances[iIndex];
}
