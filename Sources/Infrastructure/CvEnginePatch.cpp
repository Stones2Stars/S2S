#include "CvGameCoreDLL.h"

#include "Infrastructure/CvEnginePatch.h"
#include "UI/CvGraphicsTrace.h"

namespace
{
	//	Addresses in the only EXE build this applies to, which always loads at its preferred base.
	const DWORD ENGINE_BASE = 0x00400000;
	const DWORD BLUR_FUNCTION = 0x004C4D40;
	const DWORD BLUR_CALL = 0x006105BF;

	//	The first instructions of the blur function: its exception frame, then "sub esp, 24h".
	const BYTE BLUR_FUNCTION_BYTES[] =
	{
		0x6A, 0xFF,
		0x68, 0x4F, 0xB5, 0xA3, 0x00,
		0x64, 0xA1, 0x00, 0x00, 0x00, 0x00,
		0x50,
		0x64, 0x89, 0x25, 0x00, 0x00, 0x00, 0x00,
		0x83, 0xEC, 0x24
	};

	//	Its only caller: "call 004C4D40", then "mov eax, [edi+0B8h]", which reads the trail holder back. The caller
	//	created the holder empty, and it deletes a holder that is still empty.
	const BYTE BLUR_CALL_BYTES[] =
	{
		0xE8, 0x7C, 0x47, 0xEB, 0xFF,
		0x8B, 0x87, 0xB8, 0x00, 0x00, 0x00
	};

	//	"ret 8": return at once, dropping the two arguments as the function itself does.
	const BYTE RETURN_AT_ONCE[] = { 0xC2, 0x08, 0x00 };

	bool matches(DWORD address, const BYTE* expected, SIZE_T size)
	{
		BYTE actual[32];
		SIZE_T bytesRead = 0;
		if (size > sizeof(actual))
		{
			return false;
		}
		//	ReadProcessMemory fails on an address that is not mapped, where a plain read would fault.
		if (!ReadProcessMemory(GetCurrentProcess(), (LPCVOID)address, actual, size, &bytesRead) || bytesRead != size)
		{
			return false;
		}
		return memcmp(actual, expected, size) == 0;
	}

	//	The EXE's open file. A pack that is not mapped has no mapping handle and no view.
	struct EngineFile
	{
		void* methods;
		HANDLE file;
		HANDLE mapping;
		BYTE* viewBegin;
		BYTE* viewEnd;
		BYTE* viewCursor;
		void* buffer;
		const char* path;
		DWORD mode;
		DWORD size;
	};

	struct EnginePack
	{
		void* methods;
		CRITICAL_SECTION lock;
		EngineFile stream;
	};

	struct EnginePackNode
	{
		EnginePackNode* next;
		EnginePackNode* previous;
		const char* name;
		EnginePack* pack;
	};

	struct EnginePackList
	{
		BYTE unused[0x54];
		EnginePackNode* head;
	};

	struct EngineSearchPaths
	{
		DWORD unused;
		EnginePackList** begin;
		EnginePackList** end;
	};

	STATIC_ASSERT(offsetof(EnginePack, stream) == 0x1C, engine_pack_layout);
	STATIC_ASSERT(sizeof(EngineFile) == 0x28, engine_file_layout);

	const DWORD PACK_METHODS = 0x00B14554;
	const DWORD FILE_METHODS = 0x00AC6BF4;
	const DWORD PACK_LISTS_LOCK = 0x00BBD0FC;
	const DWORD SEARCH_PATHS = 0x00BE29D0;
	const DWORD MAIN_PACK_LIST = 0x00BE29D4;
	const DWORD ENGINE_TIMESTAMP = 0x4A0C27E6;
	const DWORD ENGINE_IMAGE_SIZE = 0x00C0A000;
	const DWORD MODE_READ = 1;

	//	The engine code that has to cope with a pack that is not mapped.
	const DWORD PACK_READ = 0x00686265;
	const BYTE PACK_READ_BYTES[] =
	{
		0x8B, 0x4F, 0x18, 0x8B, 0x55, 0x1C, 0x03, 0xC8, 0x6A, 0x00, 0x8D, 0x75, 0x1C, 0x51, 0x8B, 0xCE,
		0xFF, 0x52, 0x2C, 0x8B, 0x44, 0x24, 0x1C, 0x8B, 0x16, 0x53, 0x50, 0x8B, 0xCE, 0xFF, 0x52, 0x30
	};
	const DWORD FILE_READ = 0x00688FF0;
	const BYTE FILE_READ_BYTES[] =
	{
		0x8B, 0x4B, 0x18, 0x85, 0xC9, 0x74, 0x0D, 0x8B, 0x44, 0x24, 0x14, 0x8B, 0x11, 0x55, 0x50, 0xFF,
		0x52, 0x08, 0xEB, 0x0C, 0x8B, 0x54, 0x24, 0x14, 0x53, 0x8B, 0xC5, 0xE8, 0x40, 0x00, 0x00
	};
	const DWORD FILE_SEEK = 0x0068919A;
	const BYTE FILE_SEEK_BYTES[] =
	{
		0x8B, 0x4C, 0x24, 0x0C, 0x8B, 0x54, 0x24, 0x08, 0x8B, 0x46, 0x04, 0x51, 0x6A, 0x00, 0x52, 0x50,
		0xFF, 0x15, 0xA8, 0xC1, 0xA9, 0x00
	};
	const DWORD PACK_POINTER = 0x0040FECB;
	const BYTE PACK_POINTER_BYTES[] =
	{
		0x8B, 0x41, 0x1C, 0x56, 0x8D, 0x71, 0x1C, 0x8B, 0xCE, 0xFF, 0x50, 0x28, 0x84, 0xC0, 0x74, 0x0F
	};

	bool isKnownEngine()
	{
		const BYTE* image = (const BYTE*)GetModuleHandle(NULL);
		if ((DWORD)image != ENGINE_BASE)
		{
			return false;
		}
		const IMAGE_DOS_HEADER* dosHeader = (const IMAGE_DOS_HEADER*)image;
		const IMAGE_NT_HEADERS* header = (const IMAGE_NT_HEADERS*)(image + dosHeader->e_lfanew);
		return header->FileHeader.TimeDateStamp == ENGINE_TIMESTAMP
			&& header->OptionalHeader.SizeOfImage == ENGINE_IMAGE_SIZE
			&& matches(PACK_READ, PACK_READ_BYTES, sizeof(PACK_READ_BYTES))
			&& matches(FILE_READ, FILE_READ_BYTES, sizeof(FILE_READ_BYTES))
			&& matches(FILE_SEEK, FILE_SEEK_BYTES, sizeof(FILE_SEEK_BYTES))
			&& matches(PACK_POINTER, PACK_POINTER_BYTES, sizeof(PACK_POINTER_BYTES));
	}

	//	Returns the bytes freed; 0 for a pack that is not mapped or not in the expected state.
	DWORD unmapPack(EnginePack& pack)
	{
		if ((DWORD)pack.methods != PACK_METHODS)
		{
			return 0;
		}
		DWORD freed = 0;
		EnterCriticalSection(&pack.lock);
		EngineFile& stream = pack.stream;
		if ((DWORD)stream.methods == FILE_METHODS
		&& stream.mode == MODE_READ
		&& stream.file != NULL
		&& stream.mapping != NULL
		&& stream.buffer == NULL
		&& stream.viewBegin != NULL
		&& stream.viewEnd == stream.viewBegin + stream.size)
		{
			const HANDLE mapping = stream.mapping;
			BYTE* view = stream.viewBegin;
			//	The engine tests the handle to see whether the pack is mapped, so it is cleared before the view goes.
			stream.mapping = NULL;
			stream.viewBegin = NULL;
			stream.viewEnd = NULL;
			stream.viewCursor = NULL;
			if (UnmapViewOfFile(view))
			{
				freed = stream.size;
			}
			CloseHandle(mapping);
		}
		LeaveCriticalSection(&pack.lock);
		return freed;
	}

	DWORD unmapPacksIn(const EnginePackList* list)
	{
		if (list == NULL || list->head == NULL)
		{
			return 0;
		}
		DWORD freed = 0;
		for (const EnginePackNode* node = list->head->next; node != list->head; node = node->next)
		{
			if (node->pack != NULL)
			{
				freed += unmapPack(*node->pack);
			}
		}
		return freed;
	}

	const char* applyBlurPatch()
	{
		if ((DWORD)GetModuleHandle(NULL) != ENGINE_BASE
		|| !matches(BLUR_FUNCTION, BLUR_FUNCTION_BYTES, sizeof(BLUR_FUNCTION_BYTES))
		|| !matches(BLUR_CALL, BLUR_CALL_BYTES, sizeof(BLUR_CALL_BYTES)))
		{
			return "unknownEngine";
		}

		void* target = (void*)BLUR_FUNCTION;
		DWORD oldProtection = 0;
		if (!VirtualProtect(target, sizeof(RETURN_AT_ONCE), PAGE_EXECUTE_READWRITE, &oldProtection))
		{
			return "protectFailed";
		}
		memcpy(target, RETURN_AT_ONCE, sizeof(RETURN_AT_ONCE));

		DWORD ignoredProtection = 0;
		VirtualProtect(target, sizeof(RETURN_AT_ONCE), oldProtection, &ignoredProtection);
		FlushInstructionCache(GetCurrentProcess(), target, sizeof(RETURN_AT_ONCE));
		return "applied";
	}
}

void CvEnginePatch::disableMotionBlur()
{
	static bool s_bAttempted = false;
	if (s_bAttempted)
	{
		return;
	}
	s_bAttempted = true;

	gfxTraceEnginePatch("motionBlur", applyBlurPatch());
}

void CvEnginePatch::unmapArtPacks()
{
	if (!isKnownEngine())
	{
		gfxTraceEnginePatch("unmapArtPacks", "unknownEngine");
		return;
	}

	CRITICAL_SECTION* listsLock = (CRITICAL_SECTION*)PACK_LISTS_LOCK;
	DWORD freed = 0;
	EnterCriticalSection(listsLock);
	const EngineSearchPaths* searchPaths = *(const EngineSearchPaths**)SEARCH_PATHS;
	if (searchPaths != NULL)
	{
		for (EnginePackList** list = searchPaths->begin; list != searchPaths->end; ++list)
		{
			freed += unmapPacksIn(*list);
		}
	}
	freed += unmapPacksIn(*(const EnginePackList**)MAIN_PACK_LIST);
	LeaveCriticalSection(listsLock);

	gfxTraceEnginePatch("unmapArtPacks", freed != 0 ? "applied" : "nothingMapped", (int)(freed >> 20));
}
