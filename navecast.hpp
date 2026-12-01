#pragma once
// NaveCast Studio — bloco da Estúdios Nave no topo da doca:
//  - vincular o OBS à conta do estúdio virtual (login pelo navegador, sem senha dentro do OBS)
//  - criar e manter atualizada a fonte "Sala do podcast" (link do OBS do estúdio, com a chave)
//  - abrir as Configurações do OBS direto na aba Transmissão (a plataforma principal)
// Copyright (C) 2026 Estúdios Nave — GPL-2.0 (baseado no Aitum Multistream)

#include <QFrame>
#include <QLabel>
#include <QPointer>
#include <QPushButton>
#include <QTimer>
#include <functional>
#include <string>
#include <obs-frontend-api.h>

// saídas extras da doca (multistream.cpp), usadas pelo assistente de configuração
void navecast_abrir_saidas();
int navecast_contar_saidas(bool doAssistente);
void navecast_trocar_saidas_assistente(obs_data_array_t *novas);
bool navecast_ler_saida_assistente(const char *nome, std::string &servidor, std::string &chave);
void navecast_esquecer_perfil(const char *perfil);

class NaveCastPainel : public QFrame {
	Q_OBJECT

public:
	explicit NaveCastPainel(QWidget *parent = nullptr);
	~NaveCastPainel();

	// abre Configurações > Transmissão do OBS (plataforma principal)
	static void abrirAjustesTransmissao();
	void atualizarSala();

private:
	// o que fica guardado no computador (plugin_config/navecast-studio/navecast.json)
	std::string servidor;
	std::string token;
	std::string estudioNome;
	std::string ultimoLink;
	bool docaMostrada = false; // na primeira vez, a doca aparece sozinha (o OBS deixa docas novas escondidas)

	// vínculo em andamento
	std::string codigo;
	std::string segredo;
	qint64 codigoExpira = 0;

	QLabel *titulo = nullptr;
	QLabel *estado = nullptr;
	QLabel *detalhe = nullptr;
	QPushButton *botaoPrincipal = nullptr;
	QPushButton *botaoPainel = nullptr;
	QPushButton *botaoDesvincular = nullptr;
	QPushButton *botaoReanalisar = nullptr;
	QPushButton *botaoPlataformas = nullptr;
	QPushButton *botaoVisual = nullptr;
	QLabel *avisoVersao = nullptr;
	QPushButton *botaoAtualizar = nullptr;
	QTimer conferirTimer;
	QTimer salaTimer;
	QTimer comandoTimer; // Iniciar/Parar a live pedido pelo painel (60 s; 3 s com o painel aberto)

	void carregar();
	void salvar();
	void desenhar();
	void mostrarDocaPrimeiraVez();
	void comecarVinculo();
	void conferirVinculo();
	void desvincular();
	void buscarComando();
	void conferirVersao();
	void garantirFonte(const std::string &url);
	void requisitar(const std::string &metodo, const std::string &caminho, const std::string &corpo,
			std::function<void(long, obs_data_t *)> aoTerminar);

	static void eventoFrontend(enum obs_frontend_event event, void *dados);
};
