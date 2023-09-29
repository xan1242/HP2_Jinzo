#pragma once
#ifndef MOD_HP2GINSU_H
#define MOD_HP2GINSU_H

#include <iostream>
#include <vector>
#include "BASS.h"
#include "mINI/src/mini/ini.h"
#include "BASSGinsu/BASSGinsu.hpp"

#define ENGINE_IDLE_TYPE 6
#define EXHAUST_IDLE_TYPE 9

class HP2GinsuCar
{
private:
	struct HP2GinsuElement
	{
		int16_t* audioBuffer;
		bool bOnRightChan;
		bool bOneTimeFlag;
		bool bTransposeToGin;
		bool bScaleToGin;
		float minRPM;
		float maxRPM;
		float redlineStart;
		float transpose;
		uintptr_t ptrLeftChan;
		uintptr_t ptrRightChan;
		bool bAddedLeftChan;
		BASSGinsuMultiStream* ginStream;
	};

	bool bIsInReverse;
	bool bIsInReverseOld;

	float curRPM;
	float curThrottle;
	float curSpeed;
	bool bCurIsShifting;
	bool bCurIsReverse;

public:
	std::string carName;
	uint32_t carID;
	uint32_t audEngineIdx;
	bool bIsEngineActive;
	bool bIsOpponent;
	BASSGinsuPlayer* player;
	HP2GinsuElement exhaust;
	HP2GinsuElement engine;
	int16_t bufExhaust[512];
	int16_t bufEngine[512];

	bool RegisterBuffer(int16_t* buffer, bool bIsEngine)
	{
		if (bIsEngine)
		{
			engine.audioBuffer = buffer;
		}
		else
		{
			exhaust.audioBuffer = buffer;
		}

		return true;
	}

	bool RegisterStreams(std::filesystem::path accelGinPath, std::filesystem::path decelGinPath, std::filesystem::path redlinePath, std::filesystem::path idlePath, std::filesystem::path reverseWhinePath, std::filesystem::path forwardWhinePath, std::filesystem::path idleWhinePath, bool bIsEngine)
	{
		if (bIsEngine)
		{
			engine.ginStream = player->CreateStream(accelGinPath, decelGinPath, redlinePath, idlePath, reverseWhinePath, forwardWhinePath, idleWhinePath, false);
			if (!forwardWhinePath.empty() && std::filesystem::exists(forwardWhinePath))
				engine.ginStream->SetForwardWhineEnable(true);
			if (!idleWhinePath.empty() && std::filesystem::exists(idleWhinePath))
				engine.ginStream->SetIdleWhineEnable(true);
		}
		else
		{
			exhaust.ginStream = player->CreateStream(accelGinPath, decelGinPath, redlinePath, idlePath, reverseWhinePath, forwardWhinePath, idleWhinePath, false);
			if (!forwardWhinePath.empty() && std::filesystem::exists(forwardWhinePath))
				exhaust.ginStream->SetForwardWhineEnable(true);
			if (!idleWhinePath.empty() && std::filesystem::exists(idleWhinePath))
				exhaust.ginStream->SetIdleWhineEnable(true);
		}

		return true;
	}

	void Render()
	{
		bIsInReverse = bCurIsReverse;
		if (bIsInReverse != bIsInReverseOld)
		{
			if (exhaust.ginStream)
				exhaust.ginStream->SetReverseWhineEnable(bIsInReverse);
			if (engine.ginStream)
				engine.ginStream->SetReverseWhineEnable(bIsInReverse);
			bIsInReverseOld = bIsInReverse;
		}

		if (exhaust.ginStream)
		{
			exhaust.ginStream->SetCurrentlyShifting(bCurIsShifting);
			exhaust.ginStream->SetThrottle(curThrottle);
			exhaust.ginStream->SetSpeed(curSpeed);

			if (exhaust.bScaleToGin)
			{
				float p = (curRPM - exhaust.minRPM) / (exhaust.maxRPM - exhaust.minRPM);
				p = std::clamp(p, 0.0f, 1.0f);
				exhaust.ginStream->SetFrequencyFromPercentage(p);
			}
		    else if (exhaust.bTransposeToGin)
				exhaust.ginStream->SetFrequency(curRPM + exhaust.transpose);
			else
				exhaust.ginStream->SetFrequency(curRPM);
		}

		if (engine.ginStream)
		{
			engine.ginStream->SetCurrentlyShifting(bCurIsShifting);
			engine.ginStream->SetThrottle(curThrottle);
			engine.ginStream->SetSpeed(curSpeed);

			if (exhaust.bScaleToGin)
			{
				float p = (curRPM - engine.minRPM) / (engine.maxRPM - engine.minRPM);
				p = std::clamp(p, 0.0f, 1.0f);
				engine.ginStream->SetFrequencyFromPercentage(p);
			}
			else if (engine.bTransposeToGin)
				engine.ginStream->SetFrequency(curRPM + engine.transpose);
			else
				engine.ginStream->SetFrequency(curRPM);
		}
	}

	void UpdateValues(float rpm, float throttle, float speed, bool bIsShifting, bool bIsReverse)
	{
		curRPM = rpm;
		curThrottle = throttle;
		curSpeed = speed;
		bCurIsShifting = bIsShifting;
		bCurIsReverse = bIsReverse;
	}

	HP2GinsuCar(BASSGinsuPlayer* pPlayer, const char* name, uint32_t id, uint32_t audIdx, bool _bIsOpponent)
	{
		carName = name;
		carID = id;
		audEngineIdx = audIdx;
		bIsEngineActive = false;
		player = pPlayer;
		bIsOpponent = _bIsOpponent;

		curRPM = 0.0f;
		curThrottle = 0.0f;
		curSpeed = 0.0f;
		bCurIsShifting = false;
		bCurIsReverse = false;

		exhaust = { 0 };
		engine = { 0 };

		exhaust.bOnRightChan = true;
		engine.bOnRightChan = true;
	}

	~HP2GinsuCar()
	{
		if (exhaust.ginStream)
			player->ReleaseStream(exhaust.ginStream);
		if (engine.ginStream)
			player->ReleaseStream(engine.ginStream);
	}
};

class HP2Ginsu
{
public:
	std::vector<HP2GinsuCar*> cars;

	HP2GinsuCar* FindCarByAudIdx(uint32_t audidx)
	{
		for (int i = 0; i < cars.size(); i++)
		{
			if (cars[i]->audEngineIdx == audidx)
				return cars[i];
		}

		return nullptr;
	}

	HP2GinsuCar* FindCarByCarID(uint32_t id)
	{
		for (int i = 0; i < cars.size(); i++)
		{
			if (cars[i]->carID == id)
				return cars[i];
		}

		return nullptr;
	}

	HP2GinsuCar* FindCarByBuffer(uintptr_t inPtr, uint32_t endSample)
	{
		uintptr_t bufp = 0;
		uintptr_t endp = endSample * sizeof(int16_t);

		for (int i = 0; i < cars.size(); i++)
		{
			bufp = (uintptr_t)(cars[i]->exhaust.audioBuffer) + 0x40;
			if ((inPtr >= bufp) && (inPtr < (bufp + endp)))
			{
				cars[i]->bIsEngineActive = false;
				return cars[i];
			}
			bufp = (uintptr_t)(cars[i]->engine.audioBuffer) + 0x40;
			if ((inPtr >= bufp) && (inPtr < (bufp + endp)))
			{
				cars[i]->bIsEngineActive = true;
				return cars[i];
			}
		}

		return nullptr;
	}

	HP2GinsuCar* AddCar(BASSGinsuPlayer* pPlayer, const char* name, uint32_t id, uint32_t audidx, bool bIsOpponent)
	{
		HP2GinsuCar* c = new HP2GinsuCar(pPlayer, name, id, audidx, bIsOpponent);
		if (c == nullptr)
			return nullptr;

		cars.push_back(c);
		return c;
	}

	void DeleteCar(HP2GinsuCar* car)
	{
		if (car)
		{
			auto it = std::find(cars.begin(), cars.end(), car);
			if (it != cars.end()) {
				cars.erase(it);
			}

			delete car;
		}
	}

	void DeleteAllCars()
	{
		for (HP2GinsuCar* i : cars)
		{
			delete i;
		}
	}

	HP2Ginsu() 
	{ 
		cars.clear(); 
	}

	~HP2Ginsu()
	{
		DeleteAllCars();
		cars.clear();
	}
};

#endif