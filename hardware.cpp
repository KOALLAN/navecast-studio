// NaveCast Studio — leitura do computador (só leitura). Copyright (C) 2026 Estúdios Nave — GPL-2.0
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "hardware.hpp"

#include <algorithm>
#include <cstring>
#include <cwchar>
#include <cwctype>
#include <map>
#include <thread>
#include <chrono>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <dxgi.h>
#include <tlhelp32.h>
#include <psapi.h>
#include <pdh.h>
#include <pdhmsg.h>

static std::string utf8(const wchar_t *w)
{
	if (!w || !*w) {
		return "";
	}
	int n = WideCharToMultiByte(CP_UTF8, 0, w, -1, nullptr, 0, nullptr, nullptr);
	std::string s(n > 0 ? n - 1 : 0, '\0');
	if (n > 1) {
		WideCharToMultiByte(CP_UTF8, 0, w, -1, s.data(), n, nullptr, nullptr);
	}
	return s;
}

static std::string limpar(std::string s)
{
	// "Intel(R) Core(TM) i5-9400F CPU @ 2.90GHz" -> "Intel Core i5-9400F CPU @ 2.90GHz"
	for (const char *t : {"(R)", "(TM)", "(r)", "(tm)"}) {
		size_t p;
		while ((p = s.find(t)) != std::string::npos) {
			s.erase(p, strlen(t));
		}
	}
	std::string r;
	for (char c : s) {
		if (c == ' ' && (r.empty() || r.back() == ' ')) {
			continue;
		}
		r += c;
	}
	while (!r.empty() && r.back() == ' ') {
		r.pop_back();
	}
	return r;
}

void hardware::lerProcessador(InfoPC &info)
{
	HKEY k;
	if (RegOpenKeyExW(HKEY_LOCAL_MACHINE, L"HARDWARE\\DESCRIPTION\\System\\CentralProcessor\\0", 0, KEY_READ, &k) == ERROR_SUCCESS) {
		wchar_t nome[256] = {0};
		DWORD tam = sizeof(nome) - sizeof(wchar_t);
		DWORD tipo = 0;
		if (RegQueryValueExW(k, L"ProcessorNameString", nullptr, &tipo, (BYTE *)nome, &tam) == ERROR_SUCCESS && tipo == REG_SZ) {
			info.processador = limpar(utf8(nome));
		}
		RegCloseKey(k);
	}
	DWORD tam = 0;
	GetLogicalProcessorInformationEx(RelationProcessorCore, nullptr, &tam);
	std::vector<char> buf(tam);
	if (tam && GetLogicalProcessorInformationEx(RelationProcessorCore, (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)buf.data(), &tam)) {
		int nucleos = 0;
		int threads = 0;
		for (DWORD pos = 0; pos < tam;) {
			auto p = (PSYSTEM_LOGICAL_PROCESSOR_INFORMATION_EX)(buf.data() + pos);
			if (p->Relationship == RelationProcessorCore) {
				nucleos++;
				for (WORD g = 0; g < p->Processor.GroupCount; g++) {
					KAFFINITY m = p->Processor.GroupMask[g].Mask;
					while (m) {
						threads += (int)(m & 1);
						m >>= 1;
					}
				}
			}
			pos += p->Size;
		}
		info.nucleos = nucleos;
		info.threads = threads;
	}
	if (!info.threads) {
		info.threads = (int)std::thread::hardware_concurrency();
	}
	if (!info.nucleos) {
		info.nucleos = info.threads;
	}
}

void hardware::lerMemoria(InfoPC &info)
{
	MEMORYSTATUSEX m = {sizeof(m)};
	if (GlobalMemoryStatusEx(&m)) {
		info.memoriaTotalMB = m.ullTotalPhys / (1024 * 1024);
		info.memoriaLivreMB = m.ullAvailPhys / (1024 * 1024);
	}
}

void hardware::lerPlacas(InfoPC &info)
{
	info.placas.clear();
	IDXGIFactory1 *fab = nullptr;
	if (FAILED(CreateDXGIFactory1(__uuidof(IDXGIFactory1), (void **)&fab)) || !fab) {
		return;
	}
	IDXGIAdapter1 *a = nullptr;
	for (UINT i = 0; fab->EnumAdapters1(i, &a) != DXGI_ERROR_NOT_FOUND; i++) {
		DXGI_ADAPTER_DESC1 d;
		if (SUCCEEDED(a->GetDesc1(&d)) && !(d.Flags & DXGI_ADAPTER_FLAG_SOFTWARE) && d.VendorId != 0x1414 /* Microsoft Basic */) {
			PlacaVideo p;
			p.nome = limpar(utf8(d.Description));
			p.vendorId = d.VendorId;
			p.fabricante = d.VendorId == 0x10DE ? "NVIDIA" : d.VendorId == 0x1002 || d.VendorId == 0x1022 ? "AMD" : d.VendorId == 0x8086 ? "Intel" : "";
			p.memoriaMB = d.DedicatedVideoMemory / (1024 * 1024);
			bool repetida = false;
			for (auto &q : info.placas) {
				repetida = repetida || q.nome == p.nome;
			}
			if (!repetida) {
				info.placas.push_back(p);
			}
		}
		a->Release();
	}
	fab->Release();
	// a placa dedicada (com mais memória) primeiro
	std::stable_sort(info.placas.begin(), info.placas.end(), [](const PlacaVideo &x, const PlacaVideo &y) { return x.memoriaMB > y.memoriaMB; });
}

static unsigned long long tempo(const FILETIME &f)
{
	return ((unsigned long long)f.dwHighDateTime << 32) | f.dwLowDateTime;
}

// nome amigável: a descrição do arquivo ("Google Chrome") ou o nome do .exe
static std::string nomeAmigavel(HANDLE h, const std::wstring &exe)
{
	wchar_t caminho[MAX_PATH * 2];
	DWORD n = MAX_PATH * 2;
	if (h && QueryFullProcessImageNameW(h, 0, caminho, &n)) {
		DWORD lixo = 0;
		DWORD tam = GetFileVersionInfoSizeW(caminho, &lixo);
		if (tam) {
			std::vector<char> v(tam);
			if (GetFileVersionInfoW(caminho, 0, tam, v.data())) {
				struct Ling {
					WORD lingua, pagina;
				} *l = nullptr;
				UINT tl = 0;
				if (VerQueryValueW(v.data(), L"\\VarFileInfo\\Translation", (void **)&l, &tl) && tl >= sizeof(Ling)) {
					wchar_t chave[64];
					swprintf(chave, 64, L"\\StringFileInfo\\%04x%04x\\FileDescription", l[0].lingua, l[0].pagina);
					wchar_t *desc = nullptr;
					UINT td = 0;
					if (VerQueryValueW(v.data(), chave, (void **)&desc, &td) && td > 1 && desc && *desc) {
						std::string s = limpar(utf8(desc));
						if (s.size() >= 3) {
							return s;
						}
					}
				}
			}
		}
	}
	std::string s = utf8(exe.c_str());
	if (s.size() > 4 && _stricmp(s.c_str() + s.size() - 4, ".exe") == 0) {
		s.resize(s.size() - 4);
	}
	return s;
}

// partes do próprio Windows (não dá para fechar) e o próprio OBS ficam de fora da lista
static bool ignorar(const std::wstring &exe)
{
	static const wchar_t *lista[] = {L"System", L"[System Process]", L"Idle", L"Registry", L"Memory Compression", L"smss.exe", L"csrss.exe",
					 L"wininit.exe", L"winlogon.exe", L"services.exe", L"lsass.exe", L"fontdrvhost.exe", L"dwm.exe", L"svchost.exe",
					 L"obs64.exe", L"obs-browser-page.exe", L"secure system", L"LsaIso.exe", L"conhost.exe", L"sihost.exe",
					 L"ctfmon.exe", L"explorer.exe", L"MsMpEng.exe", L"audiodg.exe", L"SearchIndexer.exe"};
	for (auto n : lista) {
		if (_wcsicmp(exe.c_str(), n) == 0) {
			return true;
		}
	}
	return false;
}

struct Amostra {
	std::wstring exe;
	unsigned long long cpu = 0;
	double memoriaMB = 0;
};

static std::map<DWORD, Amostra> amostrar()
{
	std::map<DWORD, Amostra> r;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) {
		return r;
	}
	PROCESSENTRY32W pe = {sizeof(pe)};
	for (BOOL ok = Process32FirstW(snap, &pe); ok; ok = Process32NextW(snap, &pe)) {
		if (pe.th32ProcessID == 0) {
			continue;
		}
		Amostra a;
		a.exe = pe.szExeFile;
		HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
		if (h) {
			FILETIME c, e, k, u;
			if (GetProcessTimes(h, &c, &e, &k, &u)) {
				a.cpu = tempo(k) + tempo(u);
			}
			PROCESS_MEMORY_COUNTERS_EX m = {sizeof(m)};
			if (GetProcessMemoryInfo(h, (PROCESS_MEMORY_COUNTERS *)&m, sizeof(m))) {
				a.memoriaMB = m.PrivateUsage / (1024.0 * 1024.0);
			}
			CloseHandle(h);
		}
		r[pe.th32ProcessID] = a;
	}
	CloseHandle(snap);
	return r;
}

// uso da placa de vídeo por programa: contadores "GPU Engine" (instâncias "pid_1234_luid_..._engtype_3D")
struct LeitorGpu {
	PDH_HQUERY q = nullptr;
	PDH_HCOUNTER c = nullptr;
	bool ok = false;
	LeitorGpu()
	{
		if (PdhOpenQueryW(nullptr, 0, &q) != ERROR_SUCCESS) {
			return;
		}
		if (PdhAddEnglishCounterW(q, L"\\GPU Engine(*)\\Utilization Percentage", 0, &c) != ERROR_SUCCESS) {
			return;
		}
		ok = PdhCollectQueryData(q) == ERROR_SUCCESS;
	}
	~LeitorGpu()
	{
		if (q) {
			PdhCloseQuery(q);
		}
	}
	// pid -> % (soma dos motores 3D do programa); total = o motor 3D mais usado da placa
	std::map<DWORD, double> ler(double &total)
	{
		std::map<DWORD, double> r;
		total = 0;
		if (!ok || PdhCollectQueryData(q) != ERROR_SUCCESS) {
			return r;
		}
		DWORD tam = 0;
		DWORD n = 0;
		if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &tam, &n, nullptr) != PDH_MORE_DATA) {
			return r;
		}
		std::vector<char> buf(tam);
		auto itens = (PDH_FMT_COUNTERVALUE_ITEM_W *)buf.data();
		if (PdhGetFormattedCounterArrayW(c, PDH_FMT_DOUBLE, &tam, &n, itens) != ERROR_SUCCESS) {
			return r;
		}
		std::map<std::wstring, double> porMotor;
		for (DWORD i = 0; i < n; i++) {
			std::wstring nome = itens[i].szName ? itens[i].szName : L"";
			double v = itens[i].FmtValue.doubleValue;
			if (nome.find(L"engtype_3D") == std::wstring::npos || v <= 0) {
				continue;
			}
			size_t p = nome.find(L"pid_");
			if (p == std::wstring::npos) {
				continue;
			}
			DWORD pid = (DWORD)wcstoul(nome.c_str() + p + 4, nullptr, 10);
			r[pid] += v;
			size_t l = nome.find(L"luid_");
			size_t e = nome.find(L"_phys");
			std::wstring motor = l != std::wstring::npos ? nome.substr(l, (e != std::wstring::npos ? e : nome.size()) - l) : L"";
			porMotor[motor] += v;
		}
		for (auto &m : porMotor) {
			total = std::max(total, std::min(100.0, m.second));
		}
		return r;
	}
};

void hardware::medirProgramas(InfoPC &info, int msJanela)
{
	info.pesados.clear();
	FILETIME oi, ok_, ou;
	GetSystemTimes(&oi, &ok_, &ou);
	auto antes = amostrar();
	LeitorGpu gpu;
	std::this_thread::sleep_for(std::chrono::milliseconds(msJanela));
	FILETIME ni, nk, nu;
	GetSystemTimes(&ni, &nk, &nu);
	auto depois = amostrar();
	double gpuTotal = 0;
	auto usoGpu = gpu.ler(gpuTotal);
	info.usoGpu = gpuTotal;

	// GetSystemTimes: o tempo do kernel inclui o ocioso
	unsigned long long ocioso = tempo(ni) - tempo(oi);
	unsigned long long sistema = (tempo(nk) - tempo(ok_)) + (tempo(nu) - tempo(ou));
	info.usoCpu = sistema ? std::max(0.0, std::min(100.0, 100.0 * (double)(sistema - ocioso) / (double)sistema)) : 0;
	double janela100ns = (double)msJanela * 10000.0 * (double)std::max(1, info.threads ? info.threads : (int)std::thread::hardware_concurrency());

	// soma por programa (o Chrome, por exemplo, tem dezenas de processos)
	std::map<std::wstring, ProgramaPesado> porExe;
	std::map<std::wstring, DWORD> umPid;
	for (auto &d : depois) {
		if (ignorar(d.second.exe)) {
			continue;
		}
		auto a = antes.find(d.first);
		double cpu = 0;
		if (a != antes.end() && a->second.exe == d.second.exe && d.second.cpu >= a->second.cpu) {
			cpu = 100.0 * (double)(d.second.cpu - a->second.cpu) / janela100ns;
		}
		std::wstring chave = d.second.exe;
		std::transform(chave.begin(), chave.end(), chave.begin(), ::towlower);
		auto &p = porExe[chave];
		p.cpu += cpu;
		p.memoriaMB += d.second.memoriaMB;
		auto g = usoGpu.find(d.first);
		if (g != usoGpu.end()) {
			p.gpu += g->second;
		}
		if (!umPid.count(chave)) {
			umPid[chave] = d.first;
		}
	}
	for (auto &e : porExe) {
		auto &p = e.second;
		p.cpu = std::min(100.0, p.cpu);
		p.gpu = std::min(100.0, p.gpu);
		if (p.cpu < 4 && p.memoriaMB < 700 && p.gpu < 8) {
			continue; // leve: não entra na lista
		}
		HANDLE h = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, umPid[e.first]);
		p.nome = nomeAmigavel(h, e.first);
		if (h) {
			CloseHandle(h);
		}
		info.pesados.push_back(p);
	}
	// "peso": CPU e placa de vídeo contam mais que memória (1 GB ~ 5%)
	std::sort(info.pesados.begin(), info.pesados.end(), [](const ProgramaPesado &x, const ProgramaPesado &y) {
		return x.cpu + x.gpu + x.memoriaMB / 200.0 > y.cpu + y.gpu + y.memoriaMB / 200.0;
	});
	if (info.pesados.size() > 6) {
		info.pesados.resize(6);
	}
	lerMemoria(info);
}

#else
void hardware::lerProcessador(InfoPC &info)
{
	info.threads = info.nucleos = (int)std::thread::hardware_concurrency();
}
void hardware::lerMemoria(InfoPC &) {}
void hardware::lerPlacas(InfoPC &) {}
void hardware::medirProgramas(InfoPC &, int) {}
#endif
