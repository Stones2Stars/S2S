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
