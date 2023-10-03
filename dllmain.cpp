// 
// HP2 Jinzo - Ginsu Synthesizer for Need for Speed Hot Pursuit 2
// by Xan / Tenjoin
// 
// 
// 
// TODO:
// 1. Smooth out buffering on pause/unpause
// 2. Get opponent vehicles to also use Ginsu
// 3. Find a place to stop the updater thread
// 4. Increase the RPM update frequency if at all possible
// 5. Polish up BASSGinsu some more (whine fading, redline fading)
// 
//

#include <memory>
#include <thread>
#include <filesystem>
#include <string>
#include <functional>
#include "assembly.hpp"
#include "injector\injector.hpp"
#include "hooking\Hooking.Patterns.h"
#include "bass.h"
#include "HP2Ginsu.hpp"

#define HP2_FIXED_PITCH 0x1000
#define HP2_GINSU_BASE_PATH "audio\\ginsu"

BASSGinsuPlayer* gPlayer;
HP2Ginsu gGinsu;
HP2GinsuCar* activeCar;

uintptr_t sub_5F0290 = 0x5F0290;
uintptr_t sub_5EF2F0 = 0x5EF2F0;
uintptr_t sub_5EF1D0 = 0x5EF1D0;
uintptr_t sub_5EFD90 = 0x5EFD90;

void __declspec(naked) SetPitchShiftHook()
{
	_asm
	{
		mov     al, byte ptr ds : [0x84E460]
		push    esi
		test    al, al
		push    edi
		jnz     short loc_5ECEC3
		pop     edi
		mov     eax, 0FFFFFFF6h
		pop     esi
		retn
		; -------------------------------------------------------------------------- -

		loc_5ECEC3:
		mov     eax, [esp + 0Ch]
			push    eax
			call    sub_5F0290
			mov     edi, eax
			add     esp, 4
			test    edi, edi
			jl      short loc_5ECF37
			lea     ecx, [esp + 0Ch]
			mov     dword ptr[esp + 0Ch], 0FFFFFFFFh
			push    ecx
			push    edi
			call    sub_5EFD90
			add     esp, 8
			test    eax, eax
			jz      short loc_5ECF37
			// mov     esi, [esp + 10h]
			mov     esi, HP2_FIXED_PITCH

			loc_5ECEF4 :
		mov     eax, [esp + 0Ch]
			mov     edx, dword ptr ds : [0x84E4CC]
			shl     eax, 7
			add     eax, edx
			xor edx, edx
			mov     dx, [eax + 7Ch]
			cmp     edx, esi
			jz      short loc_5ECF3C
			mov[eax + 7Ch], si
			mov     eax, [esp + 0Ch]
			push    eax
			call    sub_5EF2F0
			mov     ecx, [esp + 10h]
			push    ecx
			call    sub_5EF1D0
			lea     edx, [esp + 14h]
			push    edx
			push    edi
			call    sub_5EFD90
			add     esp, 10h
			test    eax, eax
			jnz     short loc_5ECEF4

			loc_5ECF37 :
		mov     eax, edi
			pop     edi
			pop     esi
			retn

			loc_5ECF3C :
		pop     edi
			xor eax, eax
			pop     esi
			retn
	}
}

void hkSetPitchShift(uint32_t a1, uint32_t a2)
{
	uint32_t caridx;
	_asm mov caridx, ebx

	if (gGinsu.FindCarByAudIdx(caridx) == nullptr)
		return reinterpret_cast<void(*)(uint32_t, uint32_t)>(0x005ECEB0)(a1, a2);

	return reinterpret_cast<void(*)(uint32_t, uint32_t)>(&SetPitchShiftHook)(a1, a2);
}

#pragma runtime_checks("", off)
// a1 = vol
// a2 & 3 = pitch & transition
// a9 = car index
int uSetEngineVolAndPitchHook(int a1, int16_t a2, int a3, int a4, int a5, int16_t a6, int a7, int a8, int a9)
{
	if (gGinsu.FindCarByAudIdx(a9) == nullptr)
		return reinterpret_cast<int(*)(int, int16_t, int, int, int, int16_t, int, int, int)>(0x4348F0)(a1, a2, a3, a4, a5, a6, a7, a8, a9);

	return reinterpret_cast<int(*)(int, int16_t, int, int, int, int16_t, int, int, int)>(0x4348F0)(a1, 0, 0, a4, a5, a6, a7, a8, a9);
}

bool bUpdateThreadRunning = false;
void GinsuRPMUpdater()
{
	while (bUpdateThreadRunning)
	{
		for (int i = 0; i < gGinsu.cars.size(); i++)
		{
			uintptr_t that = *(uintptr_t*)0x0083C024;
			uintptr_t carPtr = 0;

			if (gGinsu.cars[i]->bIsOpponent)
			{
				carPtr = *(uintptr_t*)(that + 0x44);
				carPtr = *(uintptr_t*)(carPtr + (gGinsu.cars[i]->carID * 4));
			}
			else
			{
				carPtr = reinterpret_cast<uintptr_t(__thiscall*)(uintptr_t, uint32_t)>(0x0041C510)(*(uintptr_t*)(that + 0x44), gGinsu.cars[i]->carID);
			}

			if (carPtr)
			{
				float rpmval = *(float*)(carPtr + 4) * 9.5492964f;
				float throttle = (float)(*(uint8_t*)(carPtr + 0x62F)) / 255.0f;
				float speedMPS = *(float*)(carPtr + 0x738);
				bool bCurrentlyShifting = *(uint8_t*)(carPtr + 0x64) != 0;
				bool bIsInReverse = *(uint8_t*)(carPtr + 0x60) == 0;
				bool bIsInNeutral = *(uint8_t*)(carPtr + 0x60) == 1;

				gGinsu.cars[i]->Update(rpmval, throttle, speedMPS, (bCurrentlyShifting && !bIsInNeutral), bIsInReverse);
			}
		}

		Sleep(1);
	}
}

#pragma runtime_checks("", restore)

#pragma runtime_checks("", off)
bool bInitedOnce = false;
void IngameInit(uintptr_t unk)
{
	if (!bInitedOnce)
	{
		int16_t sampleRate = *(int16_t*)unk;
		gPlayer = new BASSGinsuPlayer(0, sampleRate & 0xFFFF, 0, NULL);
		bInitedOnce = true;
	}
	return reinterpret_cast<void(*)(uintptr_t)>(0x5F4880)(unk);
}

std::string CleanLine(std::string line)
{
	line.erase(std::find_if(line.rbegin(), line.rend(), std::not_fn(std::function<int(int)>(::isspace))).base(), line.end());
	size_t pos;
	std::string clean_line = line;
	// Find comment and remove anything after it from the line
	if ((pos = clean_line.find_first_of(';')) != clean_line.npos)
		clean_line.erase(pos);

	if ((pos = clean_line.rfind("//")) != clean_line.npos)
		clean_line.erase(pos);
	clean_line.erase(std::find_if(clean_line.rbegin(), clean_line.rend(), std::not_fn(std::function<int(int)>(::isspace))).base(), clean_line.end());
	return clean_line;
}

std::string CleanLine2(std::string line)
{
	if (line.empty())
		return line;

	size_t pos;
	std::string clean_line = line;
	// Find comment and remove anything after it from the line
	if ((pos = clean_line.find_first_of(';')) != clean_line.npos)
		clean_line.erase(pos);

	if ((pos = clean_line.rfind("//")) != clean_line.npos)
		clean_line.erase(pos);
	return clean_line;
}

bool LoadCarData(HP2GinsuCar* car)
{
	std::filesystem::path iniPath("Cars");
	iniPath.append(car->carName);
	iniPath.append("car.ini");

	mINI::INIFile* inifile = new mINI::INIFile(iniPath);
	mINI::INIStructure* ini = new mINI::INIStructure();

	inifile->read(*ini);

	if (!ini->has("engineblock"))
	{
		delete ini;
		delete inifile;
		return false;
	}

	bool bReadOneValue = false;

	int MinRPM = 0;
	int RedLine = 0;
	int WarningLine = 0;

	if ((*ini)["engineblock"].has("MinRPM"))
	{
		std::string l = (*ini)["engineblock"]["MinRPM"];
		if (!l.empty())
		{
			MinRPM = std::stoi(CleanLine(l));
			bReadOneValue = true;
		}
	}

	if ((*ini)["engineblock"].has("RedLine"))
	{
		std::string l = (*ini)["engineblock"]["RedLine"];
		if (!l.empty())
		{
			RedLine = std::stoi(CleanLine(l));
			bReadOneValue = true;
		}
	}

	if ((*ini)["engineblock"].has("WarningLine"))
	{
		std::string l = (*ini)["engineblock"]["WarningLine"];
		if (!l.empty())
		{
			WarningLine = std::stoi(CleanLine(l));
			bReadOneValue = true;
		}
	}

	delete ini;
	delete inifile;

	if (!bReadOneValue)
		return false;

	if (MinRPM)
	{
		car->exhaust.minRPM = MinRPM;
		car->engine.minRPM = MinRPM;
	}

	if (RedLine)
	{
		car->exhaust.maxRPM = RedLine;
		car->engine.maxRPM = RedLine;
	}

	if (WarningLine)
	{
		car->exhaust.redlineStart = WarningLine;
		car->engine.redlineStart = WarningLine;
	}

	if (car->exhaust.ginStream)
	{
		if (car->exhaust.bTransposeToGin)
		{
			car->exhaust.transpose = MinRPM - car->exhaust.ginStream->GetMinFrequency();
			car->exhaust.ginStream->SetMinFrequency(car->exhaust.ginStream->GetMinFrequency() + car->exhaust.transpose);
		}

		if (!car->exhaust.bScaleToGin)
		{
			if (car->exhaust.minRPM)
				car->exhaust.ginStream->SetMinFrequency(car->exhaust.minRPM + car->exhaust.transpose);
			if (car->exhaust.maxRPM)
				car->exhaust.ginStream->SetMaxFrequency(car->exhaust.maxRPM + car->exhaust.transpose);
		}

		if (car->exhaust.redlineStart)
		{
			if (car->exhaust.bScaleToGin)
			{
				float p = (car->exhaust.redlineStart - car->exhaust.minRPM) / (car->exhaust.maxRPM - car->exhaust.minRPM);
				if (p > 0.0)
				{
					float minR = car->exhaust.ginStream->GetMinFrequency();
					float maxR = car->exhaust.ginStream->GetMaxFrequency();
					float p2 = ((maxR - minR) * p) + minR;

					car->exhaust.ginStream->SetRedlineStart(p2);
				}
			}
			else
				car->exhaust.ginStream->SetRedlineStart(car->exhaust.redlineStart + car->exhaust.transpose);
		}
	}

	if (car->engine.ginStream)
	{
		if (car->engine.bTransposeToGin)
		{
			car->engine.transpose = MinRPM - car->engine.ginStream->GetMinFrequency();
			car->engine.ginStream->SetMinFrequency(car->engine.ginStream->GetMinFrequency() + car->engine.transpose);
		}

		if (!car->engine.bScaleToGin)
		{
			if (car->engine.minRPM)
				car->engine.ginStream->SetMinFrequency(car->engine.minRPM + car->engine.transpose);
			if (car->engine.maxRPM)
				car->engine.ginStream->SetMaxFrequency(car->engine.maxRPM + car->engine.transpose);
		}

		if (car->engine.redlineStart)
		{
			if (car->engine.bScaleToGin)
			{
				float p = (car->engine.redlineStart - car->engine.minRPM) / (car->engine.maxRPM - car->engine.minRPM);
				if (p > 0.0)
				{
					float minR = car->engine.ginStream->GetMinFrequency();
					float maxR = car->engine.ginStream->GetMaxFrequency();
					float p2 = ((maxR - minR) * p) + minR;

					car->engine.ginStream->SetRedlineStart(p2);
				}
			}
			else
				car->engine.ginStream->SetRedlineStart(car->engine.redlineStart + car->engine.transpose);
		}
	}

	return true;
}

bool LoadGinConfig(std::filesystem::path iniPath, HP2GinsuCar* car, bool bIsEngine)
{
	if (!std::filesystem::exists(iniPath))
		return false;

	mINI::INIFile* inifile = new mINI::INIFile(iniPath);
	mINI::INIStructure* ini = new mINI::INIStructure();

	inifile->read(*ini);

	std::string section = "Exhaust";
	if (bIsEngine)
		section = "Engine";

	if (!ini->has(section))
	{
		delete ini;
		delete inifile;
		return false;
	}

	bool bReadOneValue = false;

	std::filesystem::path accelGinPath;
	std::filesystem::path decelGinPath;
	std::filesystem::path redlinePath;
	std::filesystem::path idlePath;
	std::filesystem::path whineReversePath;
	std::filesystem::path whineForwardPath;
	std::filesystem::path whineIdlePath;

	if ((*ini)[section].has("AccelGin"))
	{
		std::string p = CleanLine2((*ini)[section]["AccelGin"]);
		if (!p.empty())
		{
			accelGinPath = HP2_GINSU_BASE_PATH;
			accelGinPath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("DecelGin"))
	{
		std::string p = CleanLine2((*ini)[section]["DecelGin"]);
		if (!p.empty())
		{
			decelGinPath = HP2_GINSU_BASE_PATH;
			decelGinPath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("Redline"))
	{
		std::string p = CleanLine2((*ini)[section]["Redline"]);
		if (!p.empty())
		{
			redlinePath = HP2_GINSU_BASE_PATH;
			redlinePath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("Idle"))
	{
		std::string p = CleanLine2((*ini)[section]["Idle"]);
		if (!p.empty())
		{
			idlePath = HP2_GINSU_BASE_PATH;
			idlePath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("WhineReverse"))
	{
		std::string p = CleanLine2((*ini)[section]["WhineReverse"]);
		if (!p.empty())
		{
			whineReversePath = HP2_GINSU_BASE_PATH;
			whineReversePath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("WhineForward"))
	{
		std::string p = CleanLine2((*ini)[section]["WhineForward"]);
		if (!p.empty())
		{
			whineForwardPath = HP2_GINSU_BASE_PATH;
			whineForwardPath.append(p);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("WhineIdle"))
	{
		std::string p = CleanLine2((*ini)[section]["WhineIdle"]);
		if (!p.empty())
		{
			whineIdlePath = HP2_GINSU_BASE_PATH;
			whineIdlePath.append(p);
			bReadOneValue = true;
		}
	}

	section = "ExhaustParam";
	if (bIsEngine)
		section = "EngineParam";

	if ((*ini)[section].has("ScaleRPM"))
	{
		std::string l = CleanLine2((*ini)[section]["ScaleRPM"]);
		if (!l.empty())
		{
			bool b = std::stoul(CleanLine(l)) != 0;
			if (bIsEngine)
				car->engine.bScaleToGin = b;
			else
				car->exhaust.bScaleToGin = b;
		}
	}

	if ((*ini)[section].has("TransposeRPM"))
	{
		std::string l = CleanLine2((*ini)[section]["TransposeRPM"]);
		if (!l.empty())
		{
			bool b = std::stoul(CleanLine(l)) != 0;
			if (bIsEngine)
			{
				car->engine.bTransposeToGin = b;
				car->engine.bScaleToGin = false;

			}
			else
			{
				car->exhaust.bTransposeToGin = b;
				car->exhaust.bScaleToGin = false;
			}
		}
	}

	delete ini;
	delete inifile;

	if (!bReadOneValue)
		return false;

	car->RegisterStreams(accelGinPath, decelGinPath, redlinePath, idlePath, whineReversePath, whineForwardPath, whineIdlePath, bIsEngine);

	return true;
}

bool LoadParamGinConfig(std::filesystem::path iniPath, HP2GinsuCar* car, bool bIsEngine)
{
	if (!std::filesystem::exists(iniPath))
		return false;

	mINI::INIFile* inifile = new mINI::INIFile(iniPath);
	mINI::INIStructure* ini = new mINI::INIStructure();

	inifile->read(*ini);

	std::string section = "ExhaustParam";
	BASSGinsuMultiStream* gs = car->exhaust.ginStream;
	if (bIsEngine)
	{
		section = "EngineParam";
		gs = car->engine.ginStream;
	}

	if (!ini->has(section))
	{
		delete ini;
		delete inifile;
		return false;
	}

	bool bReadOneValue = false;

	if ((*ini)[section].has("MinRPM"))
	{
		std::string l = (*ini)[section]["MinRPM"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetMinFrequency(f);
			if (bIsEngine)
			{
				car->engine.bTransposeToGin = false;
				car->engine.bScaleToGin = false;

			}
			else
			{
				car->exhaust.bTransposeToGin = false;
				car->exhaust.bScaleToGin = false;
			}


			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("MaxRPM"))
	{
		std::string l = (*ini)[section]["MaxRPM"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetMinFrequency(f);
			if (bIsEngine)
			{
				car->engine.bTransposeToGin = false;
				car->engine.bScaleToGin = false;
			}
			else
			{
				car->exhaust.bTransposeToGin = false;
				car->exhaust.bScaleToGin = false;
			}
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("TransposeManual"))
	{
		std::string l = (*ini)[section]["TransposeManual"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			float rl = 0;
			gs->SetMinFrequency(gs->GetMinFrequency() + f);
			gs->SetMaxFrequency(gs->GetMaxFrequency() + f);

			if (bIsEngine)
			{
				car->engine.transpose = f;
				car->engine.bTransposeToGin = true;
				car->engine.bScaleToGin = false;
				if (car->engine.redlineStart)
					rl = car->engine.redlineStart;
			}
			else
			{
				car->exhaust.transpose = f;
				car->exhaust.bTransposeToGin = true;
				car->exhaust.bScaleToGin = true;
				if (car->exhaust.redlineStart)
					rl = car->exhaust.redlineStart;
			}

			if (rl)
				gs->SetRedlineStart(rl + f);

			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("accelGlobalVol"))
	{
		std::string l = (*ini)[section]["accelGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetAccelVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("decelGlobalVol"))
	{
		std::string l = (*ini)[section]["decelGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("AccelXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["AccelXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetAccelXFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("DecelXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["DecelXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelXFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("AccelRelease"))
	{
		std::string l = (*ini)[section]["AccelRelease"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetAccelRelease(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("DecelRelease"))
	{
		std::string l = (*ini)[section]["DecelRelease"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelRelease(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("ThrottleCurve"))
	{
		std::string l = (*ini)[section]["ThrottleCurve"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetThrottleCurve(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("DecelFadePoint"))
	{
		std::string l = (*ini)[section]["DecelFadePoint"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelFadePoint(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("AccelXFadeRPMRatio"))
	{
		std::string l = (*ini)[section]["AccelXFadeRPMRatio"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetAccelXFadeRatio(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("DecelXFadeRPMRatio"))
	{
		std::string l = (*ini)[section]["DecelXFadeRPMRatio"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelXFadeRatio(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqMinGainACL"))
	{
		std::string l = (*ini)[section]["eqMinGainACL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqMinGainACL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqMinGainDCL"))
	{
		std::string l = (*ini)[section]["eqMinGainDCL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqMinGainDCL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqMaxGainACL"))
	{
		std::string l = (*ini)[section]["eqMaxGainACL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqMaxGainACL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqMaxGainDCL"))
	{
		std::string l = (*ini)[section]["eqMaxGainDCL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqMaxGainDCL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqFrequencyACL"))
	{
		std::string l = (*ini)[section]["eqFrequencyACL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqFrequencyACL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqFrequencyDCL"))
	{
		std::string l = (*ini)[section]["eqFrequencyDCL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqFrequencyDCL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqBandwidthACL"))
	{
		std::string l = (*ini)[section]["eqBandwidthACL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqBandwidthACL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("eqBandwidthDCL"))
	{
		std::string l = (*ini)[section]["eqBandwidthDCL"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetEqBandwidthDCL(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateVolCurve"))
	{
		std::string l = (*ini)[section]["rateVolCurve"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateVolCurve(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateMinVol"))
	{
		std::string l = (*ini)[section]["rateMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateMinVol(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateEqCurve"))
	{
		std::string l = (*ini)[section]["rateEqCurve"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateEqCurve(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateRPMTarget"))
	{
		std::string l = (*ini)[section]["rateRPMTarget"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateRPMTarget(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateAccelXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["rateAccelXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetAccelXFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateDecelXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["rateDecelXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetDecelXFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateAccelEqXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["rateAccelEqXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateAccelEqXFadeRatio(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("rateDecelEqXFadeRPMRange"))
	{
		std::string l = (*ini)[section]["rateDecelEqXFadeRPMRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRateDecelEqXFadeRatio(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineStart"))
	{
		std::string l = (*ini)[section]["redlineStart"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlineStart(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineSmackStart"))
	{
		std::string l = (*ini)[section]["redlineSmackStart"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlineSmackStart(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineFadeTime"))
	{
		std::string l = (*ini)[section]["redlineFadeTime"];
		if (!l.empty())
		{
			uint32_t v = std::stoul(CleanLine(l));
			gs->SetRedlineFadeTime(v);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineGlobalVol"))
	{
		std::string l = (*ini)[section]["redlineGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlineVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineAccelMinVol"))
	{
		std::string l = (*ini)[section]["redlineAccelMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlineAccelMinVol(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlineDecelMinVol"))
	{
		std::string l = (*ini)[section]["redlineDecelMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlineDecelMinVol(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("redlinePitch"))
	{
		std::string l = (*ini)[section]["redlinePitch"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetRedlinePitch(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idleEnd"))
	{
		std::string l = (*ini)[section]["idleEnd"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdleEnd(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idleGlobalVol"))
	{
		std::string l = (*ini)[section]["idleGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdleVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idlePitch"))
	{
		std::string l = (*ini)[section]["idlePitch"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdlePitch(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("reverseWhineFadeRange"))
	{
		std::string l = (*ini)[section]["reverseWhineFadeRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetReverseWhineFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("reverseWhineGlobalVol"))
	{
		std::string l = (*ini)[section]["reverseWhineGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetReverseWhineVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("reverseWhineMinVol"))
	{
		std::string l = (*ini)[section]["reverseWhineMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetReverseWhineMinVol(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("forwardWhineFadeRange"))
	{
		std::string l = (*ini)[section]["forwardWhineFadeRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetForwardWhineFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("forwardWhineDecelFadeRange"))
	{
		std::string l = (*ini)[section]["forwardWhineDecelFadeRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetForwardWhineDecelFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("forwardWhineGlobalVol"))
	{
		std::string l = (*ini)[section]["forwardWhineGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetForwardWhineVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("forwardWhineMinVol"))
	{
		std::string l = (*ini)[section]["forwardWhineMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetForwardWhineMinVol(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idleWhineFadeRange"))
	{
		std::string l = (*ini)[section]["idleWhineFadeRange"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdleWhineFadeRange(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idleWhineGlobalVol"))
	{
		std::string l = (*ini)[section]["idleWhineGlobalVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdleWhineVolume(f);
			bReadOneValue = true;
		}
	}

	if ((*ini)[section].has("idleWhineMinVol"))
	{
		std::string l = (*ini)[section]["idleWhineMinVol"];
		if (!l.empty())
		{
			float f = std::stof(CleanLine(l));
			gs->SetIdleWhineMinVol(f);
			bReadOneValue = true;
		}
	}

	delete ini;
	delete inifile;

	if (!bReadOneValue)
		return false;

	return true;
}

char* curCarName;
uint32_t curCarID;
bool LoadBankHook(uint32_t caridx)
{
	std::filesystem::path iniPath(HP2_GINSU_BASE_PATH);
	std::string ininame = curCarName;
	ininame += ".ini";
	iniPath.append(ininame);

	if (std::filesystem::exists(iniPath))
	{
		HP2GinsuCar* c = gGinsu.AddCar(gPlayer, curCarName, curCarID, caridx, false);
		if (c == nullptr)
			return false;

		bool bLoadedOneConfig = false;
		bool bLoadedExhaustConfig = false;
		bool bLoadedEngineConfig = false;

		if (LoadGinConfig(iniPath, c, false))
		{
			std::filesystem::path bufrpath = HP2_GINSU_BASE_PATH;
			bufrpath.append("common\\ginbufr.viv");

			reinterpret_cast<uintptr_t(*)(const char*, const char*, const char*, uint32_t, uint32_t, uint32_t)>(0x004350E0)(bufrpath.string().c_str(), "gin", "bufr", EXHAUST_IDLE_TYPE, 1, caridx);
			uint32_t idxExhaust = 4 * (EXHAUST_IDLE_TYPE + 24 * caridx);
			int16_t* ptrExhaust = ((int16_t**)0x006E23C8)[idxExhaust];
			c->RegisterBuffer(ptrExhaust, false);

			bLoadedOneConfig = true;
			bLoadedExhaustConfig = true;
		}
		if (LoadGinConfig(iniPath, c, true))
		{
			std::filesystem::path bufrpath = HP2_GINSU_BASE_PATH;
			bufrpath.append("common\\ginbufr.viv");

			reinterpret_cast<uintptr_t(*)(const char*, const char*, const char*, uint32_t, uint32_t, uint32_t)>(0x004350E0)(bufrpath.string().c_str(), "gin", "bufr", ENGINE_IDLE_TYPE, 0, caridx);
			uint32_t idxEngine = 4 * (ENGINE_IDLE_TYPE + 24 * caridx);
			int16_t* ptrEngine = ((int16_t**)0x006E23C8)[idxEngine];
			c->RegisterBuffer(ptrEngine, true);

			bLoadedOneConfig = true;
			bLoadedEngineConfig = true;
		}

		if (bLoadedOneConfig)
		{
			LoadCarData(c);

			if (bLoadedExhaustConfig)
				LoadParamGinConfig(iniPath, c, false);
			if (bLoadedEngineConfig)
				LoadParamGinConfig(iniPath, c, true);


			if (!bUpdateThreadRunning)
			{
				bUpdateThreadRunning = true;
				std::thread ginupdater(GinsuRPMUpdater);
				ginupdater.detach();
			}
		}
		else
			return false;

		return true;
	}
	return false;
}

void LoadEnginePatchHook(uintptr_t unk, uint32_t carID)
{
	// get car ptr
	uintptr_t that = *(uintptr_t*)0x0083C024;

	uintptr_t carPtr = reinterpret_cast<uintptr_t(__thiscall*)(uintptr_t, uint32_t)>(0x0041C510)(*(uintptr_t*)(that + 0x44), carID);
	// get car name
	char* carName = (char*)(carPtr + 0x5FC);
	curCarName = carName;
	curCarID = carID;

	reinterpret_cast<void(*)(uintptr_t, uint32_t)>(0x004355E0)(unk, carID);

	return;
}

uintptr_t epPreLoadBank_True = 0x004357E5;
uintptr_t epPreLoadBank_False = 0x00435780;
void __declspec(naked) hkPreLoadBank()
{
	_asm
	{
		push edi
		call LoadBankHook
		add esp, 4
		test al, al
		jnz hkPLB1

		push edi
		push 0x64
		lea eax, [ebp - 0x14]
		jmp epPreLoadBank_False

		hkPLB1 :
		mov esi, dword ptr ds : [0x7930E4] [esi]
			jmp epPreLoadBank_True
	}
}

char debugprintbuf[1024];

int LoadOpponentBankHook(const char* vivname, const char* bnkname, uint32_t audidx, uint32_t unk)
{
	uintptr_t regESI;
	_asm mov regESI, esi

	uintptr_t that = *(uintptr_t*)0x0083C024;
	uintptr_t carPtr = *(uintptr_t*)(that + 0x44);
	carPtr = *(uintptr_t*)(carPtr + regESI);

	uintptr_t carPtr2 = reinterpret_cast<uintptr_t(__thiscall*)(uintptr_t, uint32_t)>(0x0041C510)(*(uintptr_t*)(that + 0x44), 0);
	if (carPtr == carPtr2)
		return reinterpret_cast<int(*)(const char*, const char*, uint32_t, uint32_t)>(0x00514F90)(vivname, bnkname, audidx, unk);

	char* carName = (char*)(carPtr + 0x5FC);
	sprintf(debugprintbuf, "OppCar[%d]: %s: 0x%X (%s)\n", regESI / 4, carName, carPtr, bnkname);
	OutputDebugStringA(debugprintbuf);

	std::filesystem::path iniPath(HP2_GINSU_BASE_PATH);
	std::string ininame = carName;
	ininame += ".ini";
	iniPath.append(ininame);

	if (std::filesystem::exists(iniPath))
	{
		HP2GinsuCar* c = gGinsu.AddCar(gPlayer, carName, regESI / 4, audidx, true);
		if (c == nullptr)
			return reinterpret_cast<int(*)(const char*, const char*, uint32_t, uint32_t)>(0x00514F90)(vivname, bnkname, audidx, unk);

		if (LoadGinConfig(iniPath, c, false))
		{
			std::filesystem::path bufrpath = HP2_GINSU_BASE_PATH;
			bufrpath.append("common\\ginbufr.viv");

			int retval = reinterpret_cast<int(*)(const char*, const char*, uint32_t, uint32_t)>(0x00514F90)(bufrpath.string().c_str(), "ginbufr.bnk", audidx, unk);
			if (!retval)
				return reinterpret_cast<int(*)(const char*, const char*, uint32_t, uint32_t)>(0x00514F90)(vivname, bnkname, audidx, unk);

			uint32_t idxExhaust = 4 * audidx + 2;
			int16_t* ptrExhaust = ((int16_t**)0x007F0818)[idxExhaust];
			c->RegisterBuffer(ptrExhaust, false);
		}

		return 1;
	}

	return reinterpret_cast<int(*)(const char*, const char*, uint32_t, uint32_t)>(0x00514F90)(vivname, bnkname, audidx, unk);
}

// a3 = pitch
void OppEngineSoundHook(int a1, int a2, int pitchbend, int a4, int a5, int a6, int a7)
{
	sprintf(debugprintbuf, "0x%X 0x%X 0x%X 0x%X 0x%X 0x%X 0x%X\n", a1, a2, pitchbend, a4, a5, a6, a7);
	OutputDebugStringA(debugprintbuf);

	if (a2 != 0)
		return;

	return reinterpret_cast<void(*)(int, int, int, int, int, int, int)>(0x0051D570)(a1, 0, 0x40, a4, a5, a6, a7);

}

uint32_t BufferHook3(uintptr_t srcBuffer, uint32_t lenSamps, float* dest, float* dest2, uint32_t unk)
{
	if (activeCar->bIsEngineActive)
	{
		if (!activeCar->engine.bOnRightChan)
		{
			activeCar->engine.ginStream->GetData(activeCar->bufEngine, lenSamps * 2);
		}

		for (int i = 0; i < lenSamps; i++)
		{
			dest2[i] = (float)activeCar->bufEngine[i];
		}
	}
	else
	{
		if (!activeCar->exhaust.bOnRightChan)
		{
			activeCar->exhaust.ginStream->GetData(activeCar->bufExhaust, lenSamps * 2);
		}

		for (int i = 0; i < lenSamps; i++)
		{
			dest2[i] = (float)activeCar->bufExhaust[i];
		}
	}


	return lenSamps;
}

void DeinitHook(const char* str)
{
	bUpdateThreadRunning = false;
	gGinsu.DeleteAllCars();

	reinterpret_cast<void(*)(const char*, ...)>(0x538140)(str);
}

#pragma runtime_checks("", restore)

int Init()
{
	freopen("CON", "wb", stdout);
	freopen("CON", "wb", stderr);

	// needed because BASS hangs the game otherwise...
	injector::MakeCALL(0x005F2EF5, IngameInit, true);

	// skips every sound except (typ)cxid
	injector::MakeCALL(0x0051BFE7, LoadEnginePatchHook);
	injector::MakeJMP(0x0043577A, hkPreLoadBank);

	// completely disable pitch shifting
	injector::MakeCALL(0x0051D26D, uSetEngineVolAndPitchHook);
	//injector::MakeJMP(0x00434B66, 0x00434B79);
	//injector::WriteMemory<uint32_t>(0x00434B79 + 3, HP2_FIXED_PITCH, true);
	injector::MakeCALL(0x00434E59, hkSetPitchShift);
	injector::MakeCALL(0x00434E73, hkSetPitchShift);
	injector::MakeCALL(0x00435018, hkSetPitchShift);

	// injector::MakeCALL(0x0051BB31, LoadOpponentBankHook, true);
	// // disable game optimization for re-using sounds
	// injector::MakeJMP(0x0051BAF8, 0x51BB12);

	injector::MakeCALL(0x0053A457, DeinitHook);

	//injector::MakeCALL(0x0051B1DC, OppEngineSoundHook, true);
	//injector::MakeCALL(0x0051B340, OppEngineSoundHook, true);
	//injector::MakeCALL(0x0051B37D, OppEngineSoundHook, true);


	struct PitchOverrideHook
	{
		void operator()(injector::reg_pack& regs)
		{
			uint32_t caridx = *(uint32_t*)(regs.ebp + 8);
			if (gGinsu.FindCarByAudIdx(caridx) != nullptr)
			{
				regs.ebx = HP2_FIXED_PITCH;
				*(uint32_t*)(regs.ebp - 8) = HP2_FIXED_PITCH;
			}
			regs.eax = *(uint32_t*)(regs.ebp - 0xC);
			regs.edx = *(uint32_t*)(regs.edi + 8);
		}
	}; injector::MakeInline<PitchOverrideHook>(0x00434B8A, 0x00434B90);

	struct InjectPCM1
	{
		void operator()(injector::reg_pack& regs)
		{
			uintptr_t pt0 = regs.edx;
			uintptr_t pt1 = regs.eax;

			*(uintptr_t*)(pt0 + 8) = pt1;

			if (pt1)
			{
				*(uintptr_t*)(pt1 + 0x10) = pt0;

				uintptr_t pt2 = *(uintptr_t*)(pt1 + 0x1C);
				uintptr_t pos2 = *(uintptr_t*)(pt1 + 0x28);

				HP2GinsuCar* c = gGinsu.FindCarByBuffer(pt2, pos2);
				if (c)
				{
					*(uintptr_t*)pt0 = (uintptr_t)(&BufferHook3);

					if (c->bIsEngineActive)
					{
						if (!c->engine.bAddedLeftChan)
							c->engine.ptrLeftChan = pt1;
						else
							c->engine.ptrRightChan = pt1;
						c->engine.bAddedLeftChan = !c->engine.bAddedLeftChan;
					}
					else
					{
						if (!c->exhaust.bAddedLeftChan)
							c->exhaust.ptrLeftChan = pt1;
						else
							c->exhaust.ptrRightChan = pt1;
						c->exhaust.bAddedLeftChan = !c->exhaust.bAddedLeftChan;
					}

				}
			}
		}
	}; injector::MakeInline<InjectPCM1>(0x005F5AE5, 0x5F5AEF);

	struct InjectPCM2
	{
		void operator()(injector::reg_pack& regs)
		{
			regs.eax = *(uint32_t*)0x850778;
			regs.edi += regs.eax;

			if (*(uint8_t*)regs.edi == 2)
			{
				uintptr_t pt0 = *(uint32_t*)(regs.edi + 0x30);
				uintptr_t pt1 = *(uint32_t*)(pt0 + 8);
				uintptr_t pt2 = *(uintptr_t*)(pt1 + 0x1C);
				uintptr_t pos2 = *(uintptr_t*)(pt1 + 0x28);

				activeCar = gGinsu.FindCarByBuffer(pt2, pos2);

				if (activeCar != NULL)
				{
					// disable block/chunk transfer (very important! removes crackling on right channel)
					*(uint8_t*)(regs.edi + 1) = 0;

					if (activeCar->bIsEngineActive)
					{
						if (pt1 == activeCar->engine.ptrLeftChan)
							activeCar->engine.bOnRightChan = false;
						else if (pt1 == activeCar->engine.ptrRightChan)
							activeCar->engine.bOnRightChan = true;
					}
					else
					{
						if (pt1 == activeCar->exhaust.ptrLeftChan)
							activeCar->exhaust.bOnRightChan = false;
						else if (pt1 == activeCar->exhaust.ptrRightChan)
							activeCar->exhaust.bOnRightChan = true;
					}
				}
			}
		}
	}; injector::MakeInline<InjectPCM2>(0x005F4EFE, 0x005F4F05);

	struct FreeHook
	{
		void operator()(injector::reg_pack& regs)
		{
			//bUpdateThreadRunning = false;
			uint32_t caridx = regs.edi;
			if (caridx)
				caridx /= 4;

			HP2GinsuCar* c = gGinsu.FindCarByAudIdx(caridx);
			if (c)
			{
				if (!c->bIsOpponent)
					gGinsu.DeleteCar(c);
			}

			reinterpret_cast<void(*)(uint32_t)>(0x5FC130)(regs.eax);
			regs.esi = *(uint32_t*)(regs.ebp - 8);
		}
	}; injector::MakeInline<FreeHook>(0x00435B24, 0x00435B2C);

	return 0;
}



BOOL APIENTRY DllMain(HMODULE /*hModule*/, DWORD reason, LPVOID /*lpReserved*/)
{
	if (reason == DLL_PROCESS_ATTACH)
	{
		Init();
	}
	return TRUE;
}

