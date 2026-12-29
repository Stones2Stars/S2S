#pragma once
#ifndef CV_ENGINE_PATCH_H
#define CV_ENGINE_PATCH_H

///<summary>
///	Changes the closed EXE makes necessary, written into its code in memory. The file on disk is never touched.
///	docs/reference/engine.md, "Patching the EXE in memory".
///</summary>
namespace CvEnginePatch
{
	///<summary>
	///	Stops the EXE building motion blur behind moving units: its blur function leaks one unpacked copy of the
	///	unit's texture per call. Runs once per process; later calls do nothing.
	///</summary>
	void disableMotionBlur();
}

#endif // CV_ENGINE_PATCH_H
