//
//	The DLL's operator new and delete, routed through the EXE's allocator -- and, in the MemTrack build config,
//	the tracker that records which call stack owns each live block.
//

#include "CvGameCoreDLL.h"
#include "Infrastructure/CvAllocator.h"
#include <new>
#ifdef MEMTRACK
#include <cstdio>
#include <cstdlib>
#include <psapi.h>
#endif

extern void CreateMiniDump(EXCEPTION_POINTERS *pep);

void* CvMalloc(size_t size)
{
	if (gDLL)
	{
		void* result = NULL;

		try
		{
			result = gDLL->newMem(size, __FILE__, __LINE__);

#ifdef _DEBUG
			memset(result, 0xDA, size);
#endif
		}
		catch (std::exception&)
		{
			CreateMiniDump(NULL);
		}

		return result;
	}

	//OutputDebugString("Alloc [unsafe]");
	//::MessageBoxA(NULL, "UNsafe alloc", "CvGameCore", MB_OK);

	return malloc(size);
}


void CvFree(void* p)
{
	if (p == NULL)
		return;

	if (gDLL)
	{
#ifdef _DEBUG
		memset(p, 0xFA, gDLL->memSize(p));
#endif
		gDLL->delMem(p, __FILE__, __LINE__);

	}
	else
	{
		free(p);
	}
}

void* CvMallocArray(size_t size)
{
	if (gDLL)
	{
		//OutputDebugString("Alloc [safe]");

		void* result = NULL;
		try
		{
			result = gDLL->newMemArray(size, __FILE__, __LINE__);
#ifdef _DEBUG
			memset(result, 0xDA, size);
#endif
		}
		catch (std::exception&)
		{
			CreateMiniDump(NULL);
		}

		return result;
	}

	// OutputDebugString("Alloc [unsafe]");
	// ::MessageBoxA(NULL, "UNsafe alloc", "CvGameCore", MB_OK);
	return malloc(size);
}

void CvFreeArray(void* p)
{
	if (p == NULL)
		return;

	if (gDLL)
	{
#ifdef _DEBUG
		// memset(p, 0xFA, gDLL->memSize(p));
#endif
		gDLL->delMemArray(p, __FILE__, __LINE__);
	}
	else
	{
		free(p);
	}
}

void* reallocMem(void* a, unsigned int uiBytes, const char* pcFile, int iLine)
{
	void* result;

	result = gDLL->reallocMem(a, uiBytes, pcFile, iLine);

	return result;
}

unsigned int memSize(void* a)
{
	unsigned int result = gDLL->memSize(a);

	return result;
}


#ifdef MEMTRACK
namespace MemTrack
{
	// ⛔ A block is never prefixed or resized: the DLL fills containers the EXE frees (CvGame::getPlotUnits,
	// getGlobeLayers), so the address handed out must be the allocator's own. All bookkeeping sits beside the heap.
	// ⛔ Everything here is plain zero-initialised data: allocations arrive before this file's constructors would run.
	namespace
	{
		const int STACK_FRAMES = 10;
		const unsigned int CALL_SITE_SLOTS = 1 << 16;
		const unsigned int CALL_SITE_LIMIT = CALL_SITE_SLOTS - CALL_SITE_SLOTS / 8;
		const unsigned int BLOCK_BUCKETS = 1 << 22;
		const size_t RECORD_POOL_BYTES = 1 << 20;
		const int SMALLEST_REPORTED_CHANGE = 1024;

		struct CallSite
		{
			void* frames[STACK_FRAMES];
			bool bUsed;
			int iLiveBlocks;
			int iLiveBytes;
			int iReportedBlocks;
			int iReportedBytes;
		};

		struct LiveBlock
		{
			void* pAddress;
			int iSize;
			CallSite* pCallSite;
			LiveBlock* pNext;
		};

		typedef USHORT (WINAPI *CaptureStackFunction)(ULONG, ULONG, PVOID*, PULONG);

		bool g_bReady;
		CRITICAL_SECTION g_lock;
		CaptureStackFunction g_captureStack;
		CallSite g_callSites[CALL_SITE_SLOTS];
		CallSite g_overflowCallSite;
		unsigned int g_uiCallSitesUsed;
		LiveBlock* g_blockBuckets[BLOCK_BUCKETS];
		LiveBlock* g_pFreeRecords;
		unsigned int g_uiUnrecordedBlocks;
		int g_iLiveBlocks;
		int g_iLiveBytes;
		int g_iReportedBlocks;
		int g_iReportedBytes;
		FILE* g_pReportFile;

		void ensureReady()
		{
			// The first allocation is a static constructor's, and those run on one thread.
			if (g_bReady)
			{
				return;
			}
			InitializeCriticalSection(&g_lock);
			g_captureStack = (CaptureStackFunction)GetProcAddress(GetModuleHandleA("kernel32.dll"), "RtlCaptureStackBackTrace");
			g_bReady = true;
		}

		unsigned int bucketOf(const void* pAddress)
		{
			const unsigned int uiAddress = (unsigned int)pAddress;
			return ((uiAddress >> 3) * 2654435761u) >> 10;
		}

		CallSite* findCallSite(void* const* frames)
		{
			unsigned int uiHash = 2166136261u;
			for (int iFrame = 0; iFrame < STACK_FRAMES; iFrame++)
			{
				uiHash = (uiHash ^ (unsigned int)frames[iFrame]) * 16777619u;
			}
			uiHash ^= uiHash >> 16;
			for (unsigned int uiProbe = 0; uiProbe < CALL_SITE_SLOTS; uiProbe++)
			{
				CallSite& callSite = g_callSites[(uiHash + uiProbe) % CALL_SITE_SLOTS];
				if (!callSite.bUsed)
				{
					if (g_uiCallSitesUsed >= CALL_SITE_LIMIT)
					{
						return &g_overflowCallSite;
					}
					callSite.bUsed = true;
					memcpy(callSite.frames, frames, sizeof(callSite.frames));
					g_uiCallSitesUsed++;
					return &callSite;
				}
				if (memcmp(callSite.frames, frames, sizeof(callSite.frames)) == 0)
				{
					return &callSite;
				}
			}
			return &g_overflowCallSite;
		}

		LiveBlock* takeRecord()
		{
			if (g_pFreeRecords == NULL)
			{
				LiveBlock* pPool = (LiveBlock*)VirtualAlloc(NULL, RECORD_POOL_BYTES, MEM_RESERVE | MEM_COMMIT, PAGE_READWRITE);
				if (pPool == NULL)
				{
					return NULL;
				}
				for (size_t iRecord = 0; iRecord < RECORD_POOL_BYTES / sizeof(LiveBlock); iRecord++)
				{
					pPool[iRecord].pNext = g_pFreeRecords;
					g_pFreeRecords = &pPool[iRecord];
				}
			}
			LiveBlock* pRecord = g_pFreeRecords;
			g_pFreeRecords = pRecord->pNext;
			return pRecord;
		}

		void forgetLocked(void* pAddress)
		{
			LiveBlock** ppLink = &g_blockBuckets[bucketOf(pAddress)];
			while (*ppLink != NULL && (*ppLink)->pAddress != pAddress)
			{
				ppLink = &(*ppLink)->pNext;
			}
			LiveBlock* pRecord = *ppLink;
			if (pRecord == NULL)
			{
				return;   // allocated by the EXE
			}
			pRecord->pCallSite->iLiveBlocks--;
			pRecord->pCallSite->iLiveBytes -= pRecord->iSize;
			g_iLiveBlocks--;
			g_iLiveBytes -= pRecord->iSize;
			*ppLink = pRecord->pNext;
			pRecord->pNext = g_pFreeRecords;
			g_pFreeRecords = pRecord;
		}

		void recordAllocation(void* pAddress, size_t size)
		{
			if (pAddress == NULL)
			{
				return;
			}
			ensureReady();
			void* frames[STACK_FRAMES] = { NULL };
			if (g_captureStack != NULL)
			{
				g_captureStack(0, STACK_FRAMES, frames, NULL);
			}

			EnterCriticalSection(&g_lock);
			// A record still standing at this address is a block the EXE freed.
			forgetLocked(pAddress);
			LiveBlock* pRecord = takeRecord();
			if (pRecord == NULL)
			{
				g_uiUnrecordedBlocks++;
			}
			else
			{
				CallSite* pCallSite = findCallSite(frames);
				pCallSite->iLiveBlocks++;
				pCallSite->iLiveBytes += (int)size;
				g_iLiveBlocks++;
				g_iLiveBytes += (int)size;
				LiveBlock*& pBucket = g_blockBuckets[bucketOf(pAddress)];
				pRecord->pAddress = pAddress;
				pRecord->iSize = (int)size;
				pRecord->pCallSite = pCallSite;
				pRecord->pNext = pBucket;
				pBucket = pRecord;
			}
			LeaveCriticalSection(&g_lock);
		}

		// Runs before the block is released: afterwards another thread may already own the address.
		void forgetAllocation(void* pAddress)
		{
			if (pAddress == NULL)
			{
				return;
			}
			ensureReady();
			EnterCriticalSection(&g_lock);
			forgetLocked(pAddress);
			LeaveCriticalSection(&g_lock);
		}

		void openReportFile()
		{
			const char* szUserProfile = getenv("USERPROFILE");
			if (szUserProfile == NULL)
			{
				return;
			}
			char szPath[MAX_PATH];
			const int iLength = _snprintf(szPath, sizeof(szPath), "%s\\Documents\\My Games\\Beyond The Sword\\Logs\\MemTrack.log", szUserProfile);
			if (iLength > 0 && iLength < (int)sizeof(szPath))
			{
				g_pReportFile = fopen(szPath, "w");
			}
		}

		void reportCallSite(CallSite& callSite)
		{
			const int iBytesChange = callSite.iLiveBytes - callSite.iReportedBytes;
			if (abs(iBytesChange) < SMALLEST_REPORTED_CHANGE)
			{
				return;   // stays unreported, so a slow leak still shows once it adds up
			}
			fprintf(g_pReportFile, "SITE\t%d\t%d\t%d\t%d", iBytesChange, callSite.iLiveBlocks - callSite.iReportedBlocks,
				callSite.iLiveBytes, callSite.iLiveBlocks);
			for (int iFrame = 0; iFrame < STACK_FRAMES && callSite.frames[iFrame] != NULL; iFrame++)
			{
				fprintf(g_pReportFile, "\t%08x", (unsigned int)callSite.frames[iFrame]);
			}
			fprintf(g_pReportFile, "\n");
			callSite.iReportedBlocks = callSite.iLiveBlocks;
			callSite.iReportedBytes = callSite.iLiveBytes;
		}
	}

	void reportGrowth(const char* szMoment, int iGameTurn)
	{
		ensureReady();
		MEMORY_BASIC_INFORMATION moduleInfo;
		VirtualQuery((const void*)&reportGrowth, &moduleInfo, sizeof(moduleInfo));
		PROCESS_MEMORY_COUNTERS processMemory;
		memset(&processMemory, 0, sizeof(processMemory));
		GetProcessMemoryInfo(GetCurrentProcess(), &processMemory, sizeof(processMemory));
		MEMORYSTATUSEX addressSpace;
		addressSpace.dwLength = sizeof(addressSpace);
		GlobalMemoryStatusEx(&addressSpace);

		EnterCriticalSection(&g_lock);
		if (g_pReportFile == NULL)
		{
			openReportFile();
		}
		if (g_pReportFile != NULL)
		{
			fprintf(g_pReportFile, "REPORT\t%s\t%d\t%08x\t%d\t%d\t%d\t%d\t%u\t%u\t%u\t%u\n", szMoment, iGameTurn,
				(unsigned int)moduleInfo.AllocationBase, g_iLiveBytes - g_iReportedBytes, g_iLiveBlocks - g_iReportedBlocks,
				g_iLiveBytes, g_iLiveBlocks, (unsigned int)processMemory.PagefileUsage,
				(unsigned int)addressSpace.ullAvailVirtual, g_uiCallSitesUsed, g_uiUnrecordedBlocks);
			for (unsigned int uiSlot = 0; uiSlot < CALL_SITE_SLOTS; uiSlot++)
			{
				if (g_callSites[uiSlot].bUsed)
				{
					reportCallSite(g_callSites[uiSlot]);
				}
			}
			reportCallSite(g_overflowCallSite);
			fflush(g_pReportFile);
			g_iReportedBlocks = g_iLiveBlocks;
			g_iReportedBytes = g_iLiveBytes;
		}
		LeaveCriticalSection(&g_lock);
	}
}
#endif // MEMTRACK

void* operator new(size_t size)
{
	void* p = CvMalloc(size);
	if (p == NULL) throw std::bad_alloc();
#ifdef MEMTRACK
	MemTrack::recordAllocation(p, size);
#endif
	return p;
}

void operator delete(void* p)
{
#ifdef MEMTRACK
	MemTrack::forgetAllocation(p);
#endif
	CvFree(p);
}

void* operator new[](size_t size)
{
	void* p = CvMallocArray(size);
	if (p == NULL) throw std::bad_alloc();
#ifdef MEMTRACK
	MemTrack::recordAllocation(p, size);
#endif
	return p;
}

void operator delete[](void* p)
{
#ifdef MEMTRACK
	MemTrack::forgetAllocation(p);
#endif
	CvFreeArray(p);
}
