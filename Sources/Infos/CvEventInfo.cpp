#include "CvGameCoreDLL.h"
#include "CvEventInfo.h"
#include "CvJsonParse.h"   // jsonChildObj / jsonIdStr

void CvEventInfo::mapFrom(const picojson::value& entity)
{
	CvInfo::mapFrom(entity);

	m_szImage.clear();
	if (!entity.is<picojson::object>())
	{
		return;
	}
	if (const picojson::object* pUi = jsonChildObj(entity.get<picojson::object>(), "ui"))
	{
		if (const picojson::object* pArt = jsonChildObj(*pUi, "art"))
		{
			jsonIdStr(*pArt, "image", m_szImage);
		}
	}
}
