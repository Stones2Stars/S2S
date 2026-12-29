#pragma once

#ifndef CvAllocator_h__
#define CvAllocator_h__

#ifdef MEMTRACK
namespace MemTrack
{
	///<summary>Appends to Logs/MemTrack.log every call stack whose live DLL memory changed since the previous
	/// report. Tools/memtrack-report.py turns the logged addresses into function names.</summary>
	void reportGrowth(const char* szMoment, int iGameTurn);
}
#endif

#endif // CvAllocator_h__
