#pragma once 

#include <iostream>
#include <vector>
#include <Windows.h>
#include <Psapi.h>
#include <map>
#include <sstream>
#include <iomanip>

namespace ModStuff
{
	static std::string _GetModuleName(bool mainProcessModule)
	{
		HMODULE module = NULL;

		if (!mainProcessModule)
		{
			static char dummyStaticVarToGetModuleHandle = 'x';
			GetModuleHandleExA(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT, &dummyStaticVarToGetModuleHandle, &module);
		}

		char lpFilename[MAX_PATH];
		GetModuleFileNameA(module, lpFilename, sizeof(lpFilename));
		std::string moduleName = strrchr(lpFilename, '\\');
		moduleName = moduleName.substr(1, moduleName.length());

		if (!mainProcessModule)
		{
			moduleName.erase(moduleName.find(".dll"), moduleName.length());
		}

		return moduleName;
	}

	static std::string GetCurrentProcessName()
	{
		return _GetModuleName(true);
	}

	static void ShowErrorPopup(std::string error)
	{
		MessageBox(NULL, error.c_str(), "Re1HdDoorSkip", MB_OK | MB_ICONERROR | MB_SYSTEMMODAL);
	}

	static DWORD_PTR GetProcessBaseAddress(DWORD processId)
	{
		DWORD_PTR baseAddress = 0;
		HANDLE processHandle = OpenProcess(PROCESS_ALL_ACCESS, FALSE, processId);
		HMODULE* moduleArray = nullptr;
		LPBYTE moduleArrayBytes = 0;
		DWORD bytesRequired = 0;

		if (processHandle)
		{
			if (EnumProcessModules(processHandle, NULL, 0, &bytesRequired))
			{
				if (bytesRequired)
				{
					moduleArrayBytes = (LPBYTE)LocalAlloc(LPTR, bytesRequired);
					if (moduleArrayBytes)
					{
						unsigned int moduleCount;
						moduleCount = bytesRequired / sizeof(HMODULE);
						moduleArray = (HMODULE*)moduleArrayBytes;
						if (EnumProcessModules(processHandle, moduleArray, bytesRequired, &bytesRequired))
						{
							baseAddress = (DWORD_PTR)moduleArray[0];
						}
						LocalFree(moduleArrayBytes);
					}
				}
			}
			CloseHandle(processHandle);
		}
		return baseAddress;
	}

	static void ToggleMemoryProtection(bool protectionEnabled, uintptr_t address, size_t size)
	{
		static std::map<uintptr_t, DWORD> protectionHistory;
		if (protectionEnabled && protectionHistory.find(address) != protectionHistory.end())
		{
			VirtualProtect((void*)address, size, protectionHistory[address], &protectionHistory[address]);
			protectionHistory.erase(address);
		}
		else if (!protectionEnabled && protectionHistory.find(address) == protectionHistory.end())
		{
			DWORD oldProtection = 0;
			VirtualProtect((void*)address, size, PAGE_EXECUTE_READWRITE, &oldProtection);
			protectionHistory[address] = oldProtection;
		}
	}

	static void MemCopy(uintptr_t destination, uintptr_t source, size_t numBytes)
	{
		ToggleMemoryProtection(false, destination, numBytes);
		ToggleMemoryProtection(false, source, numBytes);
		memcpy((void*)destination, (void*)source, numBytes);
		ToggleMemoryProtection(true, source, numBytes);
		ToggleMemoryProtection(true, destination, numBytes);
	}

	static void MemSet(uintptr_t address, unsigned char byte, size_t numBytes)
	{
		ToggleMemoryProtection(false, address, numBytes);
		memset((void*)address, byte, numBytes);
		ToggleMemoryProtection(true, address, numBytes);
	}

	static std::vector<std::string> TokenifyAobString(std::string aob)
	{
		std::istringstream iss(aob);
		std::vector<std::string> aobTokens {
			std::istream_iterator<std::string>{iss},
			std::istream_iterator<std::string>{}
		};
		return aobTokens;
	}

	static bool IsAobValid(std::vector<std::string> aobTokens)
	{
		for (auto byte : aobTokens)
		{
			if (byte == "?")
			{
				continue;
			}

			if (byte.length() != 2)
			{
				return false;
			}

			std::string whitelist = "0123456789abcdef";
			if (byte.find_first_not_of(whitelist) != std::string::npos) 
			{
				return false;
			}
		}
		return true;
	}

	static bool VerifyAob(std::string aob)
	{
		std::vector<std::string> aobTokens = TokenifyAobString(aob);
		if (!IsAobValid(aobTokens))
		{
			ShowErrorPopup("AOB is invalid! (" + aob + ")");
			return false;
		};
		return true;
	}

	static bool VerifyAobs(std::vector<std::string> aobs)
	{
		for (auto aob : aobs)
		{
			if (!VerifyAob(aob))
			{
				return false;
			}
		}
		return true;
	}

	template<typename T>
	static std::string NumberToHexString(T number)
	{
		std::stringstream stream;
		stream
			<< std::setfill('0') 
			<< std::setw(sizeof(T) * 2)
			<< std::hex 
			<< number;
		return stream.str();
	}

	static std::string NumberToHexString(unsigned char number)
	{
		std::stringstream stream;
		stream
			<< std::setw(2)
			<< std::setfill('0')
			<< std::hex
			<< (unsigned int)number; // The << operator overload for unsigned chars screws us over unless this cast is done
		return stream.str();
	}
 
	static uintptr_t AobScan(std::string aob)
	{
		std::vector<std::string> aobTokens = TokenifyAobString(aob);

		DWORD processId = GetCurrentProcessId();
		uintptr_t regionStart = GetProcessBaseAddress(processId);

		if (!VerifyAob(aob))
		{
			return 0;
		};

		size_t numRegionsChecked = 0;
		size_t maxRegionsToCheck = 10000;
		uintptr_t currentAddress = 0;
		while (numRegionsChecked < maxRegionsToCheck)
		{
			MEMORY_BASIC_INFORMATION memoryInfo = { 0 };
			if (VirtualQuery((void*)regionStart, &memoryInfo, sizeof(MEMORY_BASIC_INFORMATION)) == 0)
			{
				DWORD error = GetLastError();
				if (error == ERROR_INVALID_PARAMETER)
				{
					std::cout << "Reached end of scannable memory." << std::endl;
				}
				else
				{
					std::cout << "VirtualQuery failed, error code: " << error << std::endl;
				}
				break;
			}
			regionStart = (uintptr_t)memoryInfo.BaseAddress;
			uintptr_t regionSize = (uintptr_t)memoryInfo.RegionSize;
			uintptr_t regionEnd = regionStart + regionSize;
			uintptr_t protection = (uintptr_t)memoryInfo.Protect;
			uintptr_t state = (uintptr_t)memoryInfo.State;

			bool isMemoryReadable = (
				protection == PAGE_EXECUTE_READWRITE
				|| protection == PAGE_READWRITE
				|| protection == PAGE_READONLY
				|| protection == PAGE_WRITECOPY
				|| protection == PAGE_EXECUTE
				|| protection == PAGE_EXECUTE_READ
				|| protection == PAGE_EXECUTE_WRITECOPY)
				&& state == MEM_COMMIT;
			if (isMemoryReadable)
			{
				std::cout << "Checking region: " << NumberToHexString(regionStart) << std::endl;
				currentAddress = regionStart;
				while (currentAddress < regionEnd - aobTokens.size())
				{
					for (size_t i = 0; i < aobTokens.size(); i++)
					{
						if (aobTokens[i] == "?")
						{
							currentAddress++;
							continue;
						} 
						else if (*(unsigned char*)currentAddress != (unsigned char)std::stoul(aobTokens[i], nullptr, 16))
						{
							currentAddress++;
							break;
						}
						else if (i == aobTokens.size() - 1)
						{
							uintptr_t signature = currentAddress - aobTokens.size() + 1;
							std::cout << "Found signature at " << NumberToHexString(signature) << std::endl;
							return signature;
						}
						currentAddress++;
					}
				}
			}
			else
			{
				std::cout << "Skipped region: " << NumberToHexString(regionStart) << std::endl;
			}

			numRegionsChecked++;
			regionStart += memoryInfo.RegionSize;
		}

		std::cout << "Stopped at: " << NumberToHexString(currentAddress) << ", num regions checked: " << numRegionsChecked << std::endl;
		ShowErrorPopup("Could not find signature!");
		return 0;
	}

	static std::vector<unsigned char> StringAobToRawAob(std::string aob)
	{
		std::vector<unsigned char> rawAob;
		std::vector<std::string> tokenifiedAob = TokenifyAobString(aob);
		for (size_t i = 0; i < tokenifiedAob.size(); i++)
		{
			if (tokenifiedAob[i] == "?")
			{
				ShowErrorPopup("Cannot convert AOB with mask to raw AOB");
				return std::vector<unsigned char>();
			}

			unsigned char byte = (unsigned char)std::stoul(tokenifiedAob[i], nullptr, 16);
			rawAob.push_back(byte);
		}
		return rawAob;
	}

	static std::string RawAobToStringAob(std::vector<unsigned char> rawAob)
	{
		std::string aob;
		for (auto byte : rawAob)
		{
			std::string string = NumberToHexString(byte);
			aob += string + " ";
		}
		aob.pop_back();
		return aob;
	}

	static bool CheckIfAobsMatch(std::string aob1, std::string aob2)
	{
		std::vector<std::string> aob1Tokens = TokenifyAobString(aob1);
		std::vector<std::string> aob2Tokens = TokenifyAobString(aob2);

		size_t shortestAobLength = aob1Tokens.size() < aob2Tokens.size() ? aob1Tokens.size() : aob2Tokens.size();
		for (size_t i = 0; i < shortestAobLength; i++)
		{
			bool tokenIsMasked = aob1Tokens[i] == "?" || aob2Tokens[i] == "?";
			if (tokenIsMasked)
			{
				continue;
			}

			if (aob1Tokens[i] != aob2Tokens[i])
			{
				ShowErrorPopup("Bytes do not match!");
				return false;
			}
		}
		return true;
	}

	static bool ReplaceExpectedBytesAtAddress(uintptr_t address, std::string expectedBytes, std::string newBytes)
	{
		if (!VerifyAobs({ expectedBytes, newBytes }))
		{
			return false;
		}

		std::vector<std::string> expectedBytesTokens = TokenifyAobString(expectedBytes);
		std::vector<unsigned char> existingBytesBuffer(expectedBytesTokens.size(), 0);
		MemCopy((uintptr_t)&existingBytesBuffer[0], address, existingBytesBuffer.size());
		std::string existingBytes = RawAobToStringAob(existingBytesBuffer);

		std::cout << "Bytes at address: " << existingBytes << std::endl;
		std::cout << "Expected bytes: " << expectedBytes << std::endl;
		std::cout << "New bytes: " << newBytes << std::endl;

		if (CheckIfAobsMatch(existingBytes, expectedBytes))
		{
			std::cout << "Bytes match" << std::endl;
			std::vector<unsigned char> rawNewBytes = StringAobToRawAob(newBytes);
			MemCopy(address, (uintptr_t)&rawNewBytes[0], rawNewBytes.size());
			std::cout << "Patch applied" << std::endl;
			return true;
		}

		return false;
	}
}
