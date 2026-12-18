#include "pch.h"
#include "Memory.h"
#include "WriteGate.h"
#include "ConfigInstance.h"
#include "Misc/Diag.h"
#include "Misc/Perf.h"

#include <atomic>
#include <algorithm>
#include <thread>
#include <iostream>
#include <chrono>
#include <filesystem>
#include <vector>
Memory::Memory() = default;

bool Memory::LoadRuntime()
{
	if (modules.VMM && modules.FTD3XX && modules.LEECHCORE)
		return true;

	LOG("loading libraries...\n");
	if (!modules.VMM) modules.VMM = LoadLibraryA("vmm.dll");
	if (!modules.FTD3XX) modules.FTD3XX = LoadLibraryA("FTD3XX.dll");
	if (!modules.LEECHCORE) modules.LEECHCORE = LoadLibraryA("leechcore.dll");

	if (!modules.VMM || !modules.FTD3XX || !modules.LEECHCORE)
	{
		LOG("vmm: %p\n", static_cast<void*>(modules.VMM));
		LOG("ftd: %p\n", static_cast<void*>(modules.FTD3XX));
		LOG("leech: %p\n", static_cast<void*>(modules.LEECHCORE));
		return false;
	}

	LOG("Successfully loaded libraries!\n");
	return true;
}

bool Memory::RuntimeReady() const
{
	return modules.VMM && modules.FTD3XX && modules.LEECHCORE;
}

namespace
{
	// The attach loop retries every 3 s; one diagnostic line per 15 s keeps the
	// reason visible in hk-diag.log without flooding it.
	void AttachDiagThrottled(const char* line)
	{
		static std::uint64_t lastTick = 0;
		const std::uint64_t now = GetTickCount64();
		if (lastTick != 0 && now - lastTick < 15000)
			return;
		lastTick = now;
		VeoxDiag("%s", line);
	}
}

Memory::~Memory()
{
	// Init() closes the handle on some failure paths; never close a stale one
	// again here (VMMDLL_Close on a freed handle is a use-after-free).
	this->lcHandle.store(nullptr, std::memory_order_release);
	VMM_HANDLE vh = this->vHandle.exchange(nullptr, std::memory_order_acq_rel);
	if (vh)
		VMMDLL_Close(vh);
	DMA_INITIALIZED.store(false, std::memory_order_release);
	PROCESS_INITIALIZED.store(false, std::memory_order_release);
}

int Memory::GetPID() const
{
	return current_pid.load(std::memory_order_acquire);
}

void Memory::ResetProcess()
{
	PROCESS_INITIALIZED.store(false, std::memory_order_release);
	current_pid.store(0, std::memory_order_release);
	{
		std::lock_guard<std::mutex> lock(modules_mutex);
		current_process = CurrentProcessInformation{};
		Modules.clear();
	}
	RefreshProcessesFast("reset_process");
}

bool Memory::DumpMemoryMap(bool debug)
{
	LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0", (LPSTR)"", (LPSTR)"" };
	int argc = 3;
	if (debug)
	{
		args[argc++] = (LPSTR)"-v";
		args[argc++] = (LPSTR)"-printf";
	}

	VMM_HANDLE handle = VMMDLL_Initialize(argc, args);
	if (!handle)
	{
		LOG("[!] Failed to open a VMM Handle\n");
		return false;
	}

	PVMMDLL_MAP_PHYSMEM pPhysMemMap = NULL;
	if (!VMMDLL_Map_GetPhysMem(handle, &pPhysMemMap) || !pPhysMemMap)
	{
		LOG("[!] Failed to get physical memory map\n");
		VMMDLL_Close(handle);
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
		return false;
	}

	if (pPhysMemMap->dwVersion != VMMDLL_MAP_PHYSMEM_VERSION)
	{
		LOG("[!] Invalid VMM Map Version\n");
		VMMDLL_MemFree(pPhysMemMap);
		VMMDLL_Close(handle);
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
		return false;
	}

	if (pPhysMemMap->cMap == 0)
	{
		printf("[!] Failed to get physical memory map\n");
		VMMDLL_MemFree(pPhysMemMap);
		VMMDLL_Close(handle);
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
		return false;
	}
	//Dump map to file
	std::stringstream sb;
	for (DWORD i = 0; i < pPhysMemMap->cMap; i++)
	{
		sb << std::setfill('0') << std::setw(4) << i << "  " << std::hex << pPhysMemMap->pMap[i].pa << "  -  " << (pPhysMemMap->pMap[i].pa + pPhysMemMap->pMap[i].cb - 1) << "  ->  " << pPhysMemMap->pMap[i].pa << std::endl;
	}

	auto temp_path = std::filesystem::temp_directory_path();
	const auto mapPath = (temp_path / "hk_memmap.tmp").string();
	std::ofstream nFile(mapPath, std::ios::trunc);
	if (!nFile.is_open())
	{
		LOG("[!] Failed to open %s for writing\n", mapPath.c_str());
		VMMDLL_MemFree(pPhysMemMap);
		VMMDLL_Close(handle);
		std::this_thread::sleep_for(std::chrono::milliseconds(250));
		return false;
	}
	nFile << sb.str();
	nFile.flush();
	const bool writeOk = nFile.good();
	nFile.close();

	VMMDLL_MemFree(pPhysMemMap);
	VMMDLL_Close(handle);
	// Give LeechCore / FTD3XX time to finish tearing down the FT601 USB handle
	// before Init() immediately opens the main VMM handle.
	std::this_thread::sleep_for(std::chrono::milliseconds(250));
	if (!writeOk)
	{
		LOG("[!] Failed writing memory map to %s\n", mapPath.c_str());
		return false;
	}
	LOG("Successfully dumped memory map to file!\n");
	return true;
}

unsigned char abort2[4] = { 0x10, 0x00, 0x10, 0x00 };

bool Memory::SetFPGA()
{
	ULONG64 qwID = 0;
	ULONG64 qwVersionMajor = 0;
	ULONG64 qwVersionMinor = 0;
	if (!VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_FPGA_ID, &qwID) || !VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_VERSION_MAJOR, &qwVersionMajor) || !VMMDLL_ConfigGet(this->vHandle, LC_OPT_FPGA_VERSION_MINOR, &qwVersionMinor))
	{
		LOG("[!] Failed to lookup FPGA device, Attempting to proceed\n\n");
		return false;
	}

	LOG("[+] VMMDLL_ConfigGet");
	LOG(" ID = %lli", qwID);
	LOG(" VERSION = %lli.%lli\n", qwVersionMajor, qwVersionMinor);

	if ((qwVersionMajor >= 4) && ((qwVersionMajor >= 5) || (qwVersionMinor >= 7)))
	{
		HANDLE handle;
		LC_CONFIG config = { .dwVersion = LC_CONFIG_VERSION, .szDevice = "existing" };
		handle = LcCreate(&config);
		if (!handle)
		{
			LOG("[!] Failed to create FPGA device\n");
			return false;
		}

		LcCommand(handle, LC_CMD_FPGA_CFGREGPCIE_MARKWR | 0x002, 4, (PBYTE)&abort2, NULL, NULL);
		LOG("[-] Register auto cleared\n");
		LcClose(handle);
	}

	return true;
}

bool Memory::Init(std::string process_name, bool memMap, bool debug)
{
	if (!LoadRuntime())
		return false;

	if (!DMA_INITIALIZED.load(std::memory_order_acquire))
	{
		LOG("initializing...\n");
		bool vmmReady = false;
		VMM_HANDLE openedHandle = nullptr;
		for (int attempt = 0; attempt < 2 && !vmmReady; ++attempt)
		{
			// -norefresh disables MemProcFS's automatic background refresh thread
			// (which otherwise periodically flushes read/TLB caches and walks OS
			// process lists over the FPGA, causing multi-ms latency spikes and
			// micro-stutters). Refreshes are triggered explicitly on controlled
			// schedules instead.
			LPSTR args[] = { (LPSTR)"", (LPSTR)"-device", (LPSTR)"fpga://algo=0", (LPSTR)"-norefresh", (LPSTR)"", (LPSTR)"", (LPSTR)"", (LPSTR)"" };
			DWORD argc = 4;
			if (debug)
			{
				args[argc++] = (LPSTR)"-v";
				args[argc++] = (LPSTR)"-printf";
			}

			std::string path = "";
			if (memMap)
			{
				// Regenerate hk_memmap.tmp once per HK launch (fresh for the
				// target PC's current boot, without hammering VMMDLL open/close
				// on every 3-second attach retry if the card isn't ready yet).
				static bool s_mmapDumpedThisRun = false;
				std::error_code ec;
				auto temp_path = std::filesystem::temp_directory_path(ec);
				if (!ec) {
					path = (temp_path / "hk_memmap.tmp").string();
					bool dumped = s_mmapDumpedThisRun && std::filesystem::exists(path, ec);
					if (!dumped) {
						LOG("saving memory map to file...\n");
						dumped = this->DumpMemoryMap(debug);
						if (dumped)
							s_mmapDumpedThisRun = true;
					}
					if (!dumped)
					{
						LOG("[!] ERROR: Could not save memory map!\n");
						LOG("Defaulting to no memory map!\n");
					}
					else
					{
						LOG("Saved memory map!\n");

						//Add the memory map to the arguments and increase arg count.
						args[argc++] = (LPSTR)"-memmap";
						args[argc++] = (LPSTR)path.c_str();
					}
				}
			}
			openedHandle = VMMDLL_Initialize(argc, args);
			vmmReady = (openedHandle != nullptr);
			if (!vmmReady && memMap)
			{
				memMap = false;
				LOG("[!] Initialization failed with Memory map? Try without MMap\n");
				std::this_thread::sleep_for(std::chrono::milliseconds(250));
			}
		}
		if (!vmmReady)
		{
			LOG("[!] Initialization failed! Is the DMA in use or disconnected?\n");
			AttachDiagThrottled("attach: DMA open failed (card missing, busy or driver not bound)");
			return false;
		}
		this->vHandle.store(openedHandle, std::memory_order_release);

		ULONG64 FPGA_ID = 0, DEVICE_ID = 0, lcVal = 0;

		VMMDLL_ConfigGet(openedHandle, LC_OPT_FPGA_FPGA_ID, &FPGA_ID);
		VMMDLL_ConfigGet(openedHandle, LC_OPT_FPGA_DEVICE_ID, &DEVICE_ID);
		if (VMMDLL_ConfigGet(openedHandle, VMMDLL_OPT_CORE_LEECHCORE_HANDLE, &lcVal) && lcVal)
			this->lcHandle.store(reinterpret_cast<HANDLE>(lcVal), std::memory_order_release);

		LOG("FPGA ID: %llu\n", FPGA_ID);
		LOG("DEVICE ID: %llu\n", DEVICE_ID);
		LOG("Direct LeechCore handle: %s | MemProcFS mode: -norefresh\n",
			this->lcHandle.load(std::memory_order_acquire) ? "enabled" : "fallback");
		LOG("success!\n");

		if (!this->SetFPGA())
		{
			LOG("[!] Could not set FPGA!\n");
			this->lcHandle.store(nullptr, std::memory_order_release);
			this->vHandle.store(nullptr, std::memory_order_release);
			VMMDLL_Close(openedHandle);
			return false;
		}

		DMA_INITIALIZED.store(true, std::memory_order_release);
	}
	else
		LOG("DMA already initialized!\n");

	if (PROCESS_INITIALIZED.load(std::memory_order_acquire))
	{
		LOG("Process already initialized!\n");
		return true;
	}

	const DWORD foundPid = GetPidFromName(process_name);
	if (!foundPid)
	{
		LOG("[!] Could not get PID from name!\n");
		const std::string pidLine = "attach: DMA ok, process " + process_name + " not running";
		AttachDiagThrottled(pidLine.c_str());
		return false;
	}
	{
		std::lock_guard<std::mutex> lock(modules_mutex);
		this->current_process.PID = static_cast<int>(foundPid);
		this->current_process.process_name = process_name;
	}
	current_pid.store(static_cast<int>(foundPid), std::memory_order_release);

	auto rollbackProcess = [this]() {
		current_pid.store(0, std::memory_order_release);
		std::lock_guard<std::mutex> lock(modules_mutex);
		this->current_process = CurrentProcessInformation{};
		this->Modules.clear();
	};

	if (!this->FixCr3())
		std::cout << "Failed to fix CR3" << std::endl;
	else
		std::cout << "CR3 fixed" << std::endl;

	const size_t baseAddr = GetBaseAddress(process_name);
	if (!baseAddr)
	{
		LOG("[!] Could not get base address!\n");
		rollbackProcess();
		return false;
	}

	const size_t baseSz = GetBaseSize(process_name);
	if (!baseSz)
	{
		LOG("[!] Could not get base size!\n");
		rollbackProcess();
		return false;
	}
	{
		std::lock_guard<std::mutex> lock(modules_mutex);
		this->current_process.base_address = baseAddr;
		this->current_process.base_size = baseSz;
	}

	LOG("Process information of %s\n", process_name.c_str());
	LOG("PID: %i\n", static_cast<int>(foundPid));
	LOG("Base Address: 0x%p\n", (void*)baseAddr);
	LOG("Base Size: 0x%p\n", (void*)baseSz);

	PROCESS_INITIALIZED.store(true, std::memory_order_release);

	return true;
}

DWORD Memory::GetPidFromName(std::string process_name)
{
	if (!this->vHandle)
		return 0;
	// With -norefresh active, refresh the process list on attach/reattach so
	// games started after HK are discovered immediately.
	if (!PROCESS_INITIALIZED.load(std::memory_order_acquire))
		RefreshProcessesFast("process_lookup");
	DWORD pid = 0;
	VMMDLL_PidGetFromName(this->vHandle, (LPSTR)process_name.c_str(), &pid);
	return pid;
}

std::vector<int> Memory::GetPidListFromName(std::string name)
{
	PVMMDLL_PROCESS_INFORMATION process_info = NULL;
	DWORD total_processes = 0;
	std::vector<int> list = { };
	if (!this->vHandle)
		return list;

	if (!VMMDLL_ProcessGetInformationAll(this->vHandle, &process_info, &total_processes))
	{
		LOG("[!] Failed to get process list\n");
		return list;
	}

	for (size_t i = 0; i < total_processes; i++)
	{
		auto process = process_info[i];
		if (strstr(process.szNameLong, name.c_str()))
			list.push_back(process.dwPID);
	}

	VMMDLL_MemFree(process_info);
	return list;
}

std::vector<std::string> Memory::GetModuleList(std::string process_name)
{
	std::vector<std::string> list = { };
	const int pid = this->GetPID();
	if (!this->vHandle || pid <= 0)
		return list;
	PVMMDLL_MAP_MODULE module_info;
	if (!VMMDLL_Map_GetModuleU(this->vHandle, pid, &module_info, VMMDLL_MODULE_FLAG_NORMAL))
	{
		LOG("[!] Failed to get module list\n");
		return list;
	}

	for (size_t i = 0; i < module_info->cMap; i++)
	{
		auto module = module_info->pMap[i];
		list.push_back(module.uszText);
	}

	VMMDLL_MemFree(module_info);
	return list;
}

VMMDLL_PROCESS_INFORMATION Memory::GetProcessInformation()
{
	VMMDLL_PROCESS_INFORMATION info;
	SIZE_T process_information = sizeof(VMMDLL_PROCESS_INFORMATION);
	ZeroMemory(&info, sizeof(VMMDLL_PROCESS_INFORMATION));
	const int pid = this->GetPID();
	if (!this->vHandle || pid <= 0)
		return { };
	info.magic = VMMDLL_PROCESS_INFORMATION_MAGIC;
	info.wVersion = VMMDLL_PROCESS_INFORMATION_VERSION;

	if (!VMMDLL_ProcessGetInformation(this->vHandle, pid, &info, &process_information))
	{
		LOG("[!] Failed to find process information\n");
		return { };
	}

	LOG("[+] Found process information\n");
	return info;
}



size_t Memory::GetBaseAddress(std::string module_name)
{
	if (!this->vHandle)
		return 0;
	std::wstring str(module_name.begin(), module_name.end());
	std::lock_guard<std::mutex> lock(this->modules_mutex);
	auto it = Modules.find(str);
	if (it != Modules.end())
		return it->second;

	const int pid = this->current_process.PID;
	if (pid <= 0)
		return 0;
	PVMMDLL_MAP_MODULEENTRY module_info = nullptr;
	if (!VMMDLL_Map_GetModuleFromNameW(this->vHandle, pid, (LPWSTR)str.c_str(), &module_info, VMMDLL_MODULE_FLAG_NORMAL))
	{
		LOG("[!] Couldn't find Base Address for %s\n", module_name.c_str());
		return 0;
	}

	size_t vaBase = module_info->vaBase;
	LOG("[+] Found Base Address for %s at 0x%p\n", module_name.c_str(), (void*)vaBase);
	Modules[str] = vaBase;
	VMMDLL_MemFree(module_info);
	return vaBase;
}

size_t Memory::GetBaseSize(std::string module_name)
{
	const int pid = this->GetPID();
	if (!this->vHandle || pid <= 0)
		return 0;
	std::wstring str(module_name.begin(), module_name.end());

	PVMMDLL_MAP_MODULEENTRY module_info = nullptr;
	auto bResult = VMMDLL_Map_GetModuleFromNameW(this->vHandle, pid, (LPWSTR)str.c_str(), &module_info, VMMDLL_MODULE_FLAG_NORMAL);
	if (bResult && module_info)
	{
		size_t cbSize = module_info->cbImageSize;
		LOG("[+] Found Base Size for %s at 0x%p\n", module_name.c_str(), (void*)cbSize);
		VMMDLL_MemFree(module_info);
		return cbSize;
	}
	return 0;
}

uintptr_t Memory::GetExportTableAddress(std::string import, std::string process, std::string module)
{
	if (!this->vHandle)
		return 0;
	const DWORD pid = this->GetPidFromName(process);
	if (!pid)
		return 0;
	PVMMDLL_MAP_EAT eat_map = NULL;
	PVMMDLL_MAP_EATENTRY export_entry;
	bool result = VMMDLL_Map_GetEATU(this->vHandle, pid /*| VMMDLL_PID_PROCESS_WITH_KERNELMEMORY*/, (LPSTR)module.c_str(), &eat_map);
	if (!result)
	{
		LOG("[!] Failed to get Export Table\n");
		return 0;
	}

	if (eat_map->dwVersion != VMMDLL_MAP_EAT_VERSION)
	{
		VMMDLL_MemFree(eat_map);
		eat_map = NULL;
		LOG("[!] Invalid VMM Map Version\n");
		return 0;
	}

	uintptr_t addr = 0;
	for (DWORD i = 0; i < eat_map->cMap; i++)
	{
		export_entry = eat_map->pMap + i;
		if (strcmp(export_entry->uszFunction, import.c_str()) == 0)
		{
			addr = export_entry->vaFunction;
			break;
		}
	}

	VMMDLL_MemFree(eat_map);
	eat_map = NULL;

	return addr;
}

uintptr_t Memory::GetImportTableAddress(std::string import, std::string process, std::string module)
{
	if (!this->vHandle)
		return 0;
	const DWORD pid = this->GetPidFromName(process);
	if (!pid)
		return 0;
	PVMMDLL_MAP_IAT iat_map = NULL;
	PVMMDLL_MAP_IATENTRY import_entry;
	bool result = VMMDLL_Map_GetIATU(this->vHandle, pid /*| VMMDLL_PID_PROCESS_WITH_KERNELMEMORY*/, (LPSTR)module.c_str(), &iat_map);
	if (!result)
	{
		LOG("[!] Failed to get Import Table\n");
		return 0;
	}

	if (iat_map->dwVersion != VMMDLL_MAP_IAT_VERSION)
	{
		VMMDLL_MemFree(iat_map);
		iat_map = NULL;
		LOG("[!] Invalid VMM Map Version\n");
		return 0;
	}

	uintptr_t addr = 0;
	for (DWORD i = 0; i < iat_map->cMap; i++)
	{
		import_entry = iat_map->pMap + i;
		if (strcmp(import_entry->uszFunction, import.c_str()) == 0)
		{
			addr = import_entry->vaFunction;
			break;
		}
	}

	VMMDLL_MemFree(iat_map);
	iat_map = NULL;

	return addr;
}

static std::mutex g_vfsListMutex;
static uint64_t g_dtbFileSize = 0;
//callback for VfsFileListU (keep VfsFileList.h = 0 for ABI compatibility across vmm.dll builds)
static VOID cbAddFile(_Inout_ HANDLE h, _In_ LPSTR uszName, _In_ ULONG64 cb, _In_opt_ PVMMDLL_VFS_FILELIST_EXINFO pExInfo)
{
	(void)h;
	(void)pExInfo;
	if (uszName && strcmp(uszName, "dtb.txt") == 0)
		g_dtbFileSize = cb;
}

struct Info
{
	uint32_t index;
	uint32_t process_id;
	uint64_t dtb;
	uint64_t kernelAddr;
	std::string name;
};

static bool ProcessNameMatchesDtbEntry(const std::string& processName, const std::string& entryName)
{
	if (entryName.size() < 3 || processName.empty())
		return false;
	if (entryName.size() > processName.size())
		return false;
	// EPROCESS ImageFileName is truncated to 14-15 chars, so match case-insensitively
	// as a prefix of the target process name rather than an arbitrary substring.
	for (size_t i = 0; i < entryName.size(); ++i)
	{
		const unsigned char a = static_cast<unsigned char>(processName[i]);
		const unsigned char b = static_cast<unsigned char>(entryName[i]);
		if (std::tolower(a) != std::tolower(b))
			return false;
	}
	return true;
}

bool Memory::FixCr3()
{
	if (!this->vHandle)
		return false;

	int pid = 0;
	std::string processName;
	{
		std::lock_guard<std::mutex> lock(this->modules_mutex);
		pid = this->current_process.PID;
		processName = this->current_process.process_name;
	}
	if (pid <= 0 || processName.empty())
		return false;

	PVMMDLL_MAP_MODULEENTRY module_entry = nullptr;
	bool result = VMMDLL_Map_GetModuleFromNameU(this->vHandle, pid, (LPSTR)processName.c_str(), &module_entry, VMMDLL_MODULE_FLAG_NORMAL);
	if (result)
	{
		if (module_entry) VMMDLL_MemFree(module_entry);
		return true; //Doesn't need to be patched lol
	}

	if (!VMMDLL_InitializePlugins(this->vHandle))
	{
		LOG("[-] Failed VMMDLL_InitializePlugins call\n");
		return false;
	}

	//have to sleep a little or we try reading the file before the plugin initializes fully
	std::this_thread::sleep_for(std::chrono::milliseconds(500));

	// Bounded wait. If the procinfo plugin is unavailable (missing info.db or
	// symbols) or never finishes, return instead of hanging the attach thread
	// forever.
	const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(30);
	bool pluginReady = false;
	while (std::chrono::steady_clock::now() < deadline)
	{
		BYTE bytes[4] = { 0 };
		DWORD i = 0;
		auto nt = VMMDLL_VfsReadW(this->vHandle, (LPWSTR)L"\\misc\\procinfo\\progress_percent.txt", bytes, 3, &i, 0);
		if (nt == VMMDLL_STATUS_SUCCESS && atoi((LPSTR)bytes) == 100)
		{
			pluginReady = true;
			break;
		}

		std::this_thread::sleep_for(std::chrono::milliseconds(100));
	}
	if (!pluginReady)
	{
		LOG("[-] procinfo plugin did not become ready (missing info.db/symbols?)\n");
		return false;
	}

	uint64_t dtbFileSize = 0;
	{
		std::lock_guard<std::mutex> vfsLock(g_vfsListMutex);
		g_dtbFileSize = 0;
		VMMDLL_VFS_FILELIST2 VfsFileList{};
		VfsFileList.dwVersion = VMMDLL_VFS_FILELIST_VERSION;
		VfsFileList.h = 0;
		VfsFileList.pfnAddDirectory = 0;
		VfsFileList.pfnAddFile = cbAddFile;

		result = VMMDLL_VfsListU(this->vHandle, (LPSTR)"\\misc\\procinfo\\", &VfsFileList);
		dtbFileSize = g_dtbFileSize;
	}
	if (!result || dtbFileSize == 0 || dtbFileSize > 16ull * 1024ull * 1024ull)
		return false;

	//read the data from the txt and parse it
	const size_t buffer_size = static_cast<size_t>(dtbFileSize);
	std::unique_ptr<BYTE[]> bytes(new BYTE[buffer_size + 1]());
	DWORD j = 0;
	auto nt = VMMDLL_VfsReadW(this->vHandle, (LPWSTR)L"\\misc\\procinfo\\dtb.txt", bytes.get(), static_cast<DWORD>(buffer_size), &j, 0);
	if (nt != VMMDLL_STATUS_SUCCESS || j == 0)
		return false;

	std::vector<uint64_t> possible_dtbs;
	std::string lines(reinterpret_cast<char*>(bytes.get()), static_cast<size_t>(j));
	std::istringstream iss(lines);
	std::string line;

	while (std::getline(iss, line))
	{
		Info info = { };

		std::istringstream info_ss(line);
		if (info_ss >> std::hex >> info.index >> std::dec >> info.process_id >> std::hex >> info.dtb >> info.kernelAddr >> info.name)
		{
			if (info.process_id == 0) //parts that lack a name or have a NULL pid are suspects
				possible_dtbs.push_back(info.dtb);
			else if (ProcessNameMatchesDtbEntry(processName, info.name))
				possible_dtbs.push_back(info.dtb);
		}
	}

	//loop over possible dtbs and set the config to use it til we find the correct one
	for (size_t i = 0; i < possible_dtbs.size(); i++)
	{
		auto dtb = possible_dtbs[i];
		VMMDLL_ConfigSet(this->vHandle, VMMDLL_OPT_PROCESS_DTB | pid, dtb);
		module_entry = nullptr;
		result = VMMDLL_Map_GetModuleFromNameU(this->vHandle, pid, (LPSTR)processName.c_str(), &module_entry, VMMDLL_MODULE_FLAG_NORMAL);
		if (result)
		{
			if (module_entry) VMMDLL_MemFree(module_entry);
			LOG("[+] Patched DTB\n");
			return true;
		}
	}

	LOG("[-] Failed to patch module\n");
	return false;
}

bool Memory::DumpMemory(uintptr_t address, std::string path)
{
	LOG("[!] Memory dumping currently does not rebuild the IAT table, imports will be missing from the dump.\n");
	IMAGE_DOS_HEADER dos{};
	if (!Read(address, &dos, sizeof(IMAGE_DOS_HEADER)))
	{
		LOG("[-] Failed to read DOS Header\n");
		return false;
	}

	//Check if memory has a PE 
	if (dos.e_magic != 0x5A4D || dos.e_lfanew < 0 || dos.e_lfanew > 0x10000) //Check if it starts with MZ
	{
		LOG("[-] Invalid PE Header\n");
		return false;
	}

	IMAGE_NT_HEADERS64 nt{};
	if (!Read(address + static_cast<uintptr_t>(dos.e_lfanew), &nt, sizeof(IMAGE_NT_HEADERS64)))
	{
		LOG("[-] Failed to read NT Headers\n");
		return false;
	}

	//Sanity check
	if (nt.Signature != IMAGE_NT_SIGNATURE || nt.OptionalHeader.Magic != IMAGE_NT_OPTIONAL_HDR64_MAGIC)
	{
		LOG("[-] Failed signature check\n");
		return false;
	}
	const size_t target_size = nt.OptionalHeader.SizeOfImage;
	const size_t sectionTableOff = static_cast<size_t>(dos.e_lfanew)
		+ FIELD_OFFSET(IMAGE_NT_HEADERS64, OptionalHeader)
		+ nt.FileHeader.SizeOfOptionalHeader;
	const size_t sectionTableEnd = sectionTableOff
		+ static_cast<size_t>(nt.FileHeader.NumberOfSections) * sizeof(IMAGE_SECTION_HEADER);
	if (target_size == 0 || target_size > (512u << 20) || sectionTableEnd > target_size)
	{
		LOG("[-] Invalid PE image size or section table bounds\n");
		return false;
	}
	auto target = std::unique_ptr<uint8_t[]>(new uint8_t[target_size]());

	//Read whole modules memory
	if (!Read(address, target.get(), target_size))
	{
		LOG("[-] Failed to read module image memory\n");
		return false;
	}
	auto sections = reinterpret_cast<PIMAGE_SECTION_HEADER>(target.get() + sectionTableOff);

	for (size_t i = 0; i < nt.FileHeader.NumberOfSections; i++, sections++)
	{
		//Rewrite the file offsets to the virtual addresses
		LOG("[!] Rewriting file offsets at 0x%p size 0x%p\n", (void*)(uintptr_t)sections->VirtualAddress, (void*)(uintptr_t)sections->Misc.VirtualSize);
		sections->PointerToRawData = sections->VirtualAddress;
		sections->SizeOfRawData = sections->Misc.VirtualSize;
	}

	// Dump file
	const auto dumped_file = CreateFileW(std::wstring(path.begin(), path.end()).c_str(), GENERIC_WRITE, 0, NULL, CREATE_ALWAYS, FILE_ATTRIBUTE_COMPRESSED, NULL);
	if (dumped_file == INVALID_HANDLE_VALUE)
	{
		LOG("[!] Failed creating file: %i\n", GetLastError());
		return false;
	}

	DWORD bytesWritten = 0;
	if (!WriteFile(dumped_file, target.get(), static_cast<DWORD>(target_size), &bytesWritten, NULL) || bytesWritten != target_size)
	{
		LOG("[!] Failed writing file: %i\n", GetLastError());
		CloseHandle(dumped_file);
		return false;
	}

	LOG("[+] Successfully dumped memory at %s\n", path.c_str());
	CloseHandle(dumped_file);
	return true;
}

static const char* hexdigits =
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\001\002\003\004\005\006\007\010\011\000\000\000\000\000\000"
"\000\012\013\014\015\016\017\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\012\013\014\015\016\017\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000"
"\000\000\000\000\000\000\000\000\000\000\000\000\000\000\000";

static uint8_t GetByte(const char* hex)
{
	return (uint8_t)((hexdigits[static_cast<unsigned char>(hex[0])] << 4) | (hexdigits[static_cast<unsigned char>(hex[1])]));
}

namespace
{
	struct SignatureToken
	{
		std::uint8_t value = 0;
		bool wildcard = false;
	};

	// Accepts "48 8B ? ? E8" style patterns. "?" and "??" are one-byte
	// wildcards; whitespace between tokens is optional.
	bool ParseSignature(const char* signature, std::vector<SignatureToken>& tokens)
	{
		tokens.clear();
		for (const char* p = signature; *p; )
		{
			const unsigned char c = static_cast<unsigned char>(*p);
			if (c == ' ' || c == '\t')
			{
				++p;
				continue;
			}
			if (c == '?')
			{
				tokens.push_back({ 0, true });
				++p;
				if (*p == '?') ++p;
				continue;
			}
			// p[1] is safe to read: if p[0] is the terminator the loop ends, and
			// otherwise p[1] is at worst the terminator itself.
			if (!std::isxdigit(static_cast<unsigned char>(p[0])) ||
				!std::isxdigit(static_cast<unsigned char>(p[1])))
				return false;
			tokens.push_back({ GetByte(p), false });
			p += 2;
		}
		return !tokens.empty();
	}
} // namespace

uint64_t Memory::FindSignature(const char* signature, uint64_t range_start, uint64_t range_end, int PID)
{
	if (!this->vHandle || !signature || signature[0] == '\0' || range_start >= range_end)
		return 0;

	if (PID == 0)
		PID = this->GetPID();
	if (PID == 0)
		return 0;

	std::vector<SignatureToken> tokens;
	if (!ParseSignature(signature, tokens))
		return 0;

	// Scan in bounded windows. One read of the whole range fails as soon as it
	// spans a single unmapped page, and a module-sized buffer is hundreds of MB.
	// Each window keeps (tokens - 1) bytes of overlap so a match straddling a
	// boundary is still found.
	constexpr std::size_t kWindow = 1u << 20;
	const std::size_t overlap = tokens.size() - 1;
	std::vector<std::uint8_t> buffer(kWindow + overlap);

	for (std::uint64_t base = range_start; base < range_end; )
	{
		const std::uint64_t remaining = range_end - base;
		const std::size_t want = static_cast<std::size_t>(
			(std::min)(remaining, static_cast<std::uint64_t>(buffer.size())));

		DWORD cbRead = 0;
		if (!VMMDLL_MemReadEx(this->vHandle, PID, base, buffer.data(),
			static_cast<DWORD>(want), &cbRead, VMMDLL_FLAG_NOCACHE))
		{
			// A hole in the range (unmapped page) must not abort the scan;
			// skip this window and keep looking further on.
			if (want <= overlap)
				break;
			base += want - overlap;
			continue;
		}
		if (cbRead == 0)
		{
			if (want <= overlap)
				break;
			base += want - overlap;
			continue;
		}

		if (cbRead >= tokens.size())
		{
			for (std::size_t i = 0; i + tokens.size() <= cbRead; ++i)
			{
				std::size_t t = 0;
				for (; t < tokens.size(); ++t)
				{
					if (!tokens[t].wildcard && buffer[i + t] != tokens[t].value)
						break;
				}
				if (t == tokens.size())
					return base + i;
			}
		}

		if (base + cbRead >= range_end)
			break;
		// Keep the last (tokens - 1) bytes so a match on the boundary is not
		// missed. A short read still advances by at least one byte.
		base += (cbRead > overlap) ? cbRead - overlap : cbRead;
	}

	return 0;
}

// The aim path retries a failing write at frame rate. Log the first failure
// and then at most one every 5 s: a synchronous console write per attempt
// stalls the caller badly.
static bool ShouldLogWriteFailure()
{
	static std::atomic<std::uint64_t> lastLogMs{ 0 };
	const std::uint64_t now = GetTickCount64();
	std::uint64_t previous = lastLogMs.load(std::memory_order_relaxed);
	if (now - previous < 5000)
		return false;
	return lastLogMs.compare_exchange_strong(previous, now, std::memory_order_relaxed);
}

// ---------------------------------------------------------------------------
// TASK 1 write gates: pure-read lockdown + per-feature failure breaker +
// audit attribution. Every write path below funnels through GatedWritePass /
// GatedWriteFail so behaviour stays uniform.
// ---------------------------------------------------------------------------
static std::atomic<bool> g_pureReadMode{ false };

void Memory::SetPureReadMode(bool enabled, const char* reason)
{
	if (enabled) {
		// Flag first: from this store on, no modify-write may slip in.
		g_pureReadMode.store(true, std::memory_order_release);
		if (reason)
			LOG("[Memory] PURE READ MODE: %s\n", reason);
	}
	else {
		g_pureReadMode.store(false, std::memory_order_release);
	}
}

bool Memory::IsPureReadMode()
{
	return g_pureReadMode.load(std::memory_order_acquire);
}

bool Memory::IsMemWriteMasterEnabled()
{
	return ConfigInstance.Overlay.MemWriteMaster && !g_pureReadMode.load(std::memory_order_acquire);
}

bool Memory::WriteRestore(uintptr_t address, void* buffer, size_t size) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0 || !buffer || !size || size > MAXDWORD)
		return false;
	// TASK 1: restore writes are the sanctioned revert path, but even they
	// stop cold once pure-read mode is armed.
	if (Memory::IsPureReadMode())
		return false;
	if (!(address > 0x2000000 && address < 0x7FFFFFFFFFFF))
		return false;
	const bool ok = VMMDLL_MemWrite(vh, pid, address, static_cast<PBYTE>(buffer), static_cast<DWORD>(size));
	if (!ok)
	{
		if (ShouldLogWriteFailure())
			LOG("[!] Failed to write Memory at 0x%p (further failures suppressed)\n", reinterpret_cast<void*>(address));
	}
	WriteGate::AuditWrite(ok, address, static_cast<unsigned>(size), buffer, nullptr);
	return ok;
}

bool Memory::WriteRestore(uintptr_t address, void* buffer, size_t size, int pid) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh || pid == 0 || !buffer || !size || size > MAXDWORD)
		return false;
	// TASK 1: pure-read also blocks the pid-explicit restore overload.
	if (Memory::IsPureReadMode())
		return false;
	if (!(address > 0x2000000 && address < 0x7FFFFFFFFFFF))
		return false;
	const bool ok = VMMDLL_MemWrite(vh, pid, address, static_cast<PBYTE>(buffer), static_cast<DWORD>(size));
	if (!ok)
	{
		if (ShouldLogWriteFailure())
			LOG("[!] Failed to write Memory at 0x%p (further failures suppressed)\n", reinterpret_cast<void*>(address));
	}
	WriteGate::AuditWrite(ok, address, static_cast<unsigned>(size), buffer, nullptr);
	return ok;
}

bool Memory::Write(uintptr_t address, void* buffer, size_t size) const
{
	// TASK 1: central chokepoint. Blocked unless the master switch is on and
	// pure-read mode is off (both fold into IsMemWriteMasterEnabled).
	if (!IsMemWriteMasterEnabled())
		return false;
	return WriteRestore(address, buffer, size);
}

bool Memory::Write(uintptr_t address, void* buffer, size_t size, int pid) const
{
	if (!IsMemWriteMasterEnabled())
		return false;
	return WriteRestore(address, buffer, size, pid);
}

bool Memory::Read(uintptr_t address, void* buffer, size_t size) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0)
		return false;
	if (!(address > 0x10000 && address < 0x7FFFFFFFFFFF) || !buffer || !size || size > MAXDWORD)
		return false;
	// Hot path: failures are expected while scanning/resolving, so do not log
	// here. Console I/O from thousands of reads stalls the caller badly.
	// Use VMM's data cache (flags = 0) rather than NOCACHE. With -norefresh,
	// controlled partial refreshes keep cached pages bounded without
	// background FPGA stalls, and callers that need live values use ReadFresh.
	DWORD cbRead = 0;
	if (!VMMDLL_MemReadEx(vh, pid, address,
		static_cast<PBYTE>(buffer), static_cast<DWORD>(size), &cbRead, 0))
		return false;
	return cbRead == static_cast<DWORD>(size);
}

bool Memory::Read(uintptr_t address, void* buffer, size_t size, int pid) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh || pid == 0)
		return false;
	if (!(address > 0x10000 && address < 0x7FFFFFFFFFFF) || !buffer || !size || size > MAXDWORD)
		return false;
	DWORD cbRead = 0;
	if (!VMMDLL_MemReadEx(vh, pid, address, static_cast<PBYTE>(buffer), static_cast<DWORD>(size),
		&cbRead, 0))
		return false;
	return cbRead == static_cast<DWORD>(size);
}

namespace {
	// Low-latency flags for uncached DMA reads: bypass data cache, skip writing
	// back short-lived camera/pose pages into the cache, avoid disk paging I/O,
	// and disable extra speculative adjacent-page reads on small transfers.
	constexpr DWORD kFreshReadFlags =
		VMMDLL_FLAG_NOCACHE |
		VMMDLL_FLAG_NOCACHEPUT |
		VMMDLL_FLAG_NOPAGING_IO |
		VMMDLL_FLAG_NO_PREDICTIVE_READ;
}

bool Memory::ReadFresh(uintptr_t address, void* buffer, size_t size) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0)
		return false;
	if (!(address > 0x10000 && address < 0x7FFFFFFFFFFF) || !buffer || !size || size > MAXDWORD)
		return false;
	DWORD cbRead = 0;
	if (!VMMDLL_MemReadEx(vh, pid, address,
		static_cast<PBYTE>(buffer), static_cast<DWORD>(size), &cbRead, kFreshReadFlags))
		return false;
	return cbRead == static_cast<DWORD>(size);
}

bool Memory::ReadFresh(uintptr_t address, void* buffer, size_t size, int pid) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh || pid == 0)
		return false;
	if (!(address > 0x10000 && address < 0x7FFFFFFFFFFF) || !buffer || !size || size > MAXDWORD)
		return false;
	DWORD cbRead = 0;
	if (!VMMDLL_MemReadEx(vh, pid, address, static_cast<PBYTE>(buffer), static_cast<DWORD>(size),
		&cbRead, kFreshReadFlags))
		return false;
	return cbRead == static_cast<DWORD>(size);
}

bool Memory::VirtToPhys(uintptr_t va, uint64_t& pa) const
{
	pa = 0;
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0 || !(va > 0x10000 && va < 0x7FFFFFFFFFFF))
		return false;
	ULONG64 resolved = 0;
	if (!VMMDLL_MemVirt2Phys(vh, pid, va, &resolved) || !resolved)
		return false;
	pa = static_cast<uint64_t>(resolved);
	return true;
}

bool Memory::ReadPhysicalFast(uint64_t pa, void* buffer, size_t size) const
{
	if (!pa || !buffer || !size || size > MAXDWORD)
		return false;
	// A single VirtToPhys translation is only valid within one 4 KB page;
	// crossing a page boundary could read unrelated physical memory.
	if ((pa & 0xFFFULL) + size > 0x1000ULL)
		return false;
	HANDLE lc = this->lcHandle.load(std::memory_order_acquire);
	if (lc)
		return LcRead(lc, pa, static_cast<DWORD>(size), static_cast<PBYTE>(buffer)) != 0;
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh)
		return false;
	DWORD cbRead = 0;
	if (!VMMDLL_MemReadEx(vh, static_cast<DWORD>(-1), pa,
		static_cast<PBYTE>(buffer), static_cast<DWORD>(size), &cbRead, kFreshReadFlags))
		return false;
	return cbRead == static_cast<DWORD>(size);
}

void Memory::RefreshMemCachePartial() const
{
	if (VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire)) {
		const Perf::Timer perf(Perf::Metric::DataCacheRefresh);
		const Perf::TraceSpan trace(Perf::TraceOp::PartialDataRefresh, 0, "world_tick");
		VMMDLL_ConfigSet(vh, VMMDLL_OPT_REFRESH_FREQ_MEM_PARTIAL, 1);
	}
}

void Memory::RefreshTlbCachePartial() const
{
	if (VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire)) {
		const Perf::Timer perf(Perf::Metric::TlbCacheRefresh);
		const Perf::TraceSpan trace(Perf::TraceOp::PartialTlbRefresh, 0, "world_tick");
		VMMDLL_ConfigSet(vh, VMMDLL_OPT_REFRESH_FREQ_TLB_PARTIAL, 1);
	}
}

void Memory::RefreshAllCaches(const char* reason) const
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh) return;
	{
		const Perf::TraceSpan trace(Perf::TraceOp::FullDataRefresh, 0, reason);
		VMMDLL_ConfigSet(vh, VMMDLL_OPT_REFRESH_FREQ_MEM, 1);
	}
	{
		const Perf::TraceSpan trace(Perf::TraceOp::FullTlbRefresh, 0, reason);
		VMMDLL_ConfigSet(vh, VMMDLL_OPT_REFRESH_FREQ_TLB, 1);
	}
}

void Memory::RefreshProcessesFast(const char* reason) const
{
	// Under -norefresh, FREQ_FAST/FREQ_MEDIUM alone can re-parse stale cached
	// kernel process-list pages unless MEM + TLB caches are flushed too.
	// REFRESH_ALL flushes memory, TLB, and process lists together. Only called
	// during attach/reattach or when the reader has no live updating entities.
	if (VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire)) {
		const Perf::TraceSpan trace(Perf::TraceOp::ProcessRefresh, 0, reason);
		VMMDLL_ConfigSet(vh, VMMDLL_OPT_REFRESH_ALL, 1);
	}
}

// ---------------------------------------------------------------------------
// TASK-DMA-PACING: inter-burst pacing of DMA transfers (BSOD 0xD1 mitigation).
// PCIe bus saturation on the game PC while shader/asset-streaming bursts
// coincide with unbroken FPGA DMA bursts is the suspected driver-level race
// on X570/Gen1 links. Parking the transferring thread briefly after every N
// completed device transactions spreads DMA load; the overlay FPS cost is
// negligible (a ~100 us pause per burst of N transfers). Scatter execution
// paths report through NoteDmaTransfer(), and high-rate direct readers (the
// camera worker) register their fresh samples, so every consumer drains one
// shared process-wide burst budget.
// ---------------------------------------------------------------------------
namespace {
	std::atomic<std::uint32_t> g_dmaBurstCounter{ 0 };

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

	// Sub-millisecond pause with ~timer-resolution accuracy. Uses a lazy
	// per-thread high-resolution waitable timer (sub-100 us accuracy without
	// raising the global timer period) and falls back to std::this_thread
	// when timer creation fails. The TLS timer handle intentionally outlives
	// the call: HK's DMA workers are long-lived threads, so no handle is
	// churned per transfer and none is closed on the hot path.
	void DmaPacingPause(unsigned micros)
	{
		static thread_local HANDLE tlsTimer = nullptr;
		static thread_local bool tlsTimerTried = false;
		if (!tlsTimerTried)
		{
			tlsTimerTried = true;
			tlsTimer = CreateWaitableTimerExW(nullptr, nullptr,
				CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
		}
		if (tlsTimer)
		{
			LARGE_INTEGER due{};
			due.QuadPart = -static_cast<LONGLONG>(micros) * 10LL; // 100 ns units, relative
			if (SetWaitableTimer(tlsTimer, &due, 0, nullptr, nullptr, FALSE))
			{
				WaitForSingleObject(tlsTimer, INFINITE);
				return;
			}
		}
		std::this_thread::sleep_for(std::chrono::microseconds(micros));
	}
}

void Memory::NoteDmaTransfer()
{
	// Both knobs are re-read per transfer so config edits apply live; either
	// value <= 0 disables pacing entirely.
	const int burstLimit = ConfigInstance.Overlay.DmaReadPacingN;
	const int pauseUs = ConfigInstance.Overlay.DmaReadPacingUs;
	if (burstLimit <= 0 || pauseUs <= 0)
		return;

	// Shared (not per-thread) counter: the FPGA bus is one resource, so all
	// DMA worker threads jointly drain a single burst budget. Concurrent
	// increments can only cause an occasional extra reset or a paired pause -
	// both benign here - and no lock is taken on the hot path.
	const std::uint32_t transfers =
		g_dmaBurstCounter.fetch_add(1, std::memory_order_relaxed) + 1;
	if (transfers >= static_cast<std::uint32_t>(burstLimit))
	{
		g_dmaBurstCounter.store(0, std::memory_order_relaxed);
		// EAC-08: a fixed pause produces a perfect metronome on the PCIe link.
		// Multiply it by 1 +/-DmaReadPacingJitterPct % (default 20, 0 = fixed).
		// Per-thread xorshift32 seeded off the steady clock: no rand() so the
		// aim/KMBox path keeps whatever sequence it owns, no lock on the hot
		// path. Only the pause length changes, never the transfer count (R6).
		unsigned pauseJittered = static_cast<unsigned>(pauseUs);
		const int jitterPct = std::clamp(ConfigInstance.Overlay.DmaReadPacingJitterPct, 0, 50);
		if (jitterPct > 0)
		{
			static thread_local std::uint32_t rng = 0;
			if (rng == 0)
				rng = static_cast<std::uint32_t>(std::chrono::steady_clock::now()
					.time_since_epoch().count()) | 1u;
			rng ^= rng << 13;
			rng ^= rng >> 17;
			rng ^= rng << 5;
			const float unit = static_cast<float>(rng & 0xFFFFu) / 65535.f;
			const float factor = 1.f + (unit * 2.f - 1.f) * (jitterPct * 0.01f);
			const int scaled = static_cast<int>(static_cast<float>(pauseUs) * factor);
			pauseJittered = static_cast<unsigned>(
				(std::max)(1, (std::min)(scaled, pauseUs * 4)));
		}
		DmaPacingPause(pauseJittered);
	}
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandle()
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0)
		return nullptr;
	VMMDLL_SCATTER_HANDLE ScatterHandle = VMMDLL_Scatter_Initialize(vh, pid, kFreshReadFlags);
	if (!ScatterHandle)
		LOG("[!] Failed to create scatter handle\n");
	return ScatterHandle;
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandle(int pid)
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh || pid == 0)
		return nullptr;
	VMMDLL_SCATTER_HANDLE ScatterHandle = VMMDLL_Scatter_Initialize(vh, pid, kFreshReadFlags);
	if (!ScatterHandle)
		LOG("[!] Failed to create scatter handle\n");
	return ScatterHandle;
}

void Memory::CloseScatterHandle(VMMDLL_SCATTER_HANDLE handle)
{
	if (!handle)
		return;
	VMMDLL_Scatter_CloseHandle(handle);
}

void Memory::AddScatterReadRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size)
{
	PrepareScatterRead(handle, address, size, buffer, nullptr);
}

void Memory::PrepareScatterRead(VMMDLL_SCATTER_HANDLE handle, uint64_t address, size_t size, void* buffer, DWORD* bytesRead)
{
	if (!handle || !buffer || !size || size > MAXDWORD)
		return;
	if (!(address > 0x10000 && address < 0x7FFFFFFFFFFF))
		return;
	const auto trace = Perf::TracePoseAt();
	const auto requestSize = static_cast<DWORD>(size);
	const bool ok = VMMDLL_Scatter_PrepareEx(handle, address, requestSize, static_cast<PBYTE>(buffer), bytesRead) != 0;
	if (trace.us != 0)
		Perf::TraceInterval(Perf::TraceOp::ScatterPrepare, trace, Perf::NowUs(), 500, ok ? nullptr : "failed");
	Perf::RecordScatterRequest(requestSize, ok);
}

bool Memory::AddScatterWriteRequest(VMMDLL_SCATTER_HANDLE handle, uint64_t address, void* buffer, size_t size)
{
	if (!handle || !buffer || !size || size > MAXDWORD)
		return false;
	if (!IsMemWriteMasterEnabled())
		return false;
	if (!(address > 0x2000000 && address < 0x7FFFFFFFFFFF))
		return false;
	if (!VMMDLL_Scatter_PrepareWrite(handle, address, static_cast<PBYTE>(buffer), static_cast<DWORD>(size)))
	{
		return false;
	}
	WriteGate::AuditWrite(true, address, static_cast<unsigned>(size), buffer, nullptr);
	return true;
}
bool Memory::ExecuteScatterWrite(VMMDLL_SCATTER_HANDLE handle)
{
	if (!handle)
		return false;
	const int pid = this->GetPID();
	if (!IsMemWriteMasterEnabled() || pid <= 0)
	{
		if (pid > 0)
			VMMDLL_Scatter_Clear(handle, pid, kFreshReadFlags);
		return false;
	}
	const bool ok = VMMDLL_Scatter_Execute(handle) != 0;
	// TASK-DMA-PACING: the execute drained the prepared write burst onto the
	// bus; account it against the shared pacing budget.
	NoteDmaTransfer();
	if (!ok)
	{
		// Whole transaction failed: attribute it to the in-scope feature so
		// the per-feature circuit breaker can suspend repeated offenders.
		WriteGate::NoteActiveFeatureResult(false);
	}
	VMMDLL_Scatter_Clear(handle, pid, kFreshReadFlags);
	return ok;
}
bool Memory::ExecuteScatterRead(VMMDLL_SCATTER_HANDLE handle)
{
	const int pid = this->GetPID();
	return pid > 0 && ExecuteReadScatter(handle, pid);
}
bool Memory::ExecuteReadScatter(VMMDLL_SCATTER_HANDLE handle, int pid)
{
	if (!handle)
		return false;
	if (pid == 0)
		pid = this->GetPID();
	if (pid == 0)
		return false;

	const auto startedUs = Perf::StartTimer();
	const auto trace = Perf::TraceAt(startedUs);
	const bool ok = VMMDLL_Scatter_ExecuteRead(handle) != 0;
	// TASK-DMA-PACING: the execute pushed the prepared read burst onto the
	// bus; account it against the shared pacing budget.
	NoteDmaTransfer();
	if (startedUs != 0) {
		const auto endUs = Perf::NowUs();
		Perf::RecordScatterExecution(Perf::Metric::FreshScatter, endUs - startedUs, ok);
		Perf::TraceInterval(Perf::TraceOp::FreshScatterRead, trace, endUs, 1'000, ok ? nullptr : "failed");
	}
	const Perf::TraceSpan clear(Perf::TraceOp::ScatterClear, 500, "fresh");
	VMMDLL_Scatter_Clear(handle, pid, kFreshReadFlags);
	return ok;
}

bool Memory::ExecuteWriteScatter(VMMDLL_SCATTER_HANDLE handle, int pid)
{
	if (!handle)
		return false;
	if (pid == 0)
		pid = this->GetPID();
	if (pid == 0)
		return false;

	if (!IsMemWriteMasterEnabled())
	{
		VMMDLL_Scatter_Clear(handle, pid, kFreshReadFlags);
		return false;
	}

	const bool ok = VMMDLL_Scatter_Execute(handle) != 0;
	// TASK-DMA-PACING: the execute drained the prepared write burst onto the
	// bus; account it against the shared pacing budget.
	NoteDmaTransfer();
	if (!ok)
	{
		// Whole transaction failed: attribute it to the in-scope feature so
		// the per-feature circuit breaker can suspend repeated offenders.
		WriteGate::NoteActiveFeatureResult(false);
	}
	VMMDLL_Scatter_Clear(handle, pid, kFreshReadFlags);
	return ok;
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandleCached()
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	const int pid = this->GetPID();
	if (!vh || pid <= 0)
		return nullptr;
	VMMDLL_SCATTER_HANDLE h = VMMDLL_Scatter_Initialize(vh, pid, 0);
	if (!h)
		LOG("[!] Failed to create cached scatter handle\n");
	return h;
}

VMMDLL_SCATTER_HANDLE Memory::CreateScatterHandleCached(int pid)
{
	VMM_HANDLE vh = this->vHandle.load(std::memory_order_acquire);
	if (!vh || pid == 0)
		return nullptr;
	VMMDLL_SCATTER_HANDLE h = VMMDLL_Scatter_Initialize(vh, pid, 0);
	if (!h)
		LOG("[!] Failed to create cached scatter handle\n");
	return h;
}

bool Memory::ExecuteScatterReadCached(VMMDLL_SCATTER_HANDLE handle)
{
	if (!handle)
		return false;
	const int pid = this->GetPID();
	if (pid <= 0)
		return false;
	const auto startedUs = Perf::StartTimer();
	const auto trace = Perf::TraceAt(startedUs);
	const bool ok = VMMDLL_Scatter_ExecuteRead(handle) != 0;
	// TASK-DMA-PACING: the execute pushed the prepared cached read burst onto
	// the bus; account it against the shared pacing budget.
	NoteDmaTransfer();
	if (startedUs != 0) {
		const auto endUs = Perf::NowUs();
		Perf::RecordScatterExecution(Perf::Metric::CachedScatter, endUs - startedUs, ok);
		Perf::TraceInterval(Perf::TraceOp::CachedScatterRead, trace, endUs, 1'000, ok ? nullptr : "failed");
	}
	const Perf::TraceSpan clear(Perf::TraceOp::ScatterClear, 500, "cached");
	VMMDLL_Scatter_Clear(handle, pid, 0);
	return ok;
}
