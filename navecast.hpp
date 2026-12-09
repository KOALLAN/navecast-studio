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

	// o painel que está aberto (o assistente usa para conectar a conta logo no começo)
	static NaveCastPainel *atual();
	bool vinculado() const { return !token.empty(); }
	bool aguardando() const { return !codigo.empty(); }
	QString nomeEstudio() const { return QString::fromStdString(estudioNome); }
	QString codigoVinculo() const { return QString::fromStdString(codigo); }
	QString erroVinculo() const { return ultimoErro; }
	void conectar();         // abre o navegador para entrar na conta NaveCast (ou reabre a página do código)
	void cancelarVinculo();

signals:
	void vinculoMudou(); // conectou, desconectou, começou ou cancelou o vínculo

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
	std::string caminhoCodigo; // a página do código (para abrir de novo)
	qint64 codigoExpira = 0;
	QString ultimoErro;

	QLabel *estado = nullptr;  // a bolinha com o estado, à direita do título
	QLabel *detalhe = nullptr; // o nome do estúdio ou o código
	QPushButton *botaoPrincipal = nullptr;
	QPushButton *botaoCancelar = nullptr;
	QPushButton *botaoMais = nullptr; // ⋯ : atualizar a sala, desvincular
	QPushButton *botaoReanalisar = nullptr;
	QPushButton *botaoPlataformas = nullptr;
	QWidget *faixaVersao = nullptr;
	QLabel *avisoVersao = nullptr;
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
