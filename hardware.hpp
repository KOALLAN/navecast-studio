#pragma once
// NaveCast Studio — leitura do computador para o assistente de configuração:
// processador, memória, placas de vídeo e o que está pesando no PC agora (CPU, memória e placa de vídeo
// por programa). Só leitura: nada é fechado nem alterado.
// Copyright (C) 2026 Estúdios Nave — GPL-2.0

#include <string>
#include <vector>

struct PlacaVideo {
	std::string nome;
	std::string fabricante; // "NVIDIA", "AMD", "Intel" ou ""
	unsigned vendorId = 0;
	unsigned long long memoriaMB = 0; // memória dedicada (0 = integrada)
};

struct ProgramaPesado {
	std::string nome;   // nome amigável (descrição do arquivo) ou o nome do .exe
	double cpu = 0;     // % do processador (do PC todo)
	double memoriaMB = 0;
	double gpu = 0;     // % da placa de vídeo (motor 3D)
};

struct InfoPC {
	std::string processador;
	int nucleos = 0;
	int threads = 0;
	unsigned long long memoriaTotalMB = 0;
	unsigned long long memoriaLivreMB = 0;
	std::vector<PlacaVideo> placas;
	double usoCpu = 0; // % do processador em uso agora (PC todo)
	double usoGpu = 0; // % da placa de vídeo em uso agora (maior motor 3D)
	std::vector<ProgramaPesado> pesados; // do mais pesado para o mais leve
};

namespace hardware {
void lerProcessador(InfoPC &info);
void lerMemoria(InfoPC &info);
void lerPlacas(InfoPC &info);
// mede por ~msJanela milissegundos o uso de CPU, memória e placa de vídeo de cada programa
void medirProgramas(InfoPC &info, int msJanela = 1500);
} // namespace hardware
