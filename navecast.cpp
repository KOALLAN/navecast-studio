// NaveCast Studio — bloco da Estúdios Nave (vínculo com o estúdio virtual e a fonte da sala).
// Copyright (C) 2026 Estúdios Nave
//
// This program is free software; you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version. (Baseado no Aitum Multistream, também GPL-2.0.)

#include "navecast.hpp"
#include "assistente.hpp"
#include "visual.hpp"
#include "version.h"

#include <obs-module.h>
#include <obs.h>
#include <graphics/vec2.h>
#include <util/platform.h>
#include <util/dstr.h>

#include <QAction>
#include <QApplication>
#include <QDateTime>
#include <QDesktopServices>
#include <QDialog>
#include <QDockWidget>
#include <QHBoxLayout>
#include <QListWidget>
#include <QMainWindow>
#include <QMenu>
#include <QMessageBox>
#include <QRegularExpression>
#include <QSysInfo>
#include <QUrl>
#include <QVBoxLayout>

#include <curl/curl.h>
#include <thread>

#ifdef _WIN32
#include <windows.h>
#include <wincrypt.h>
#endif

static const char *NOME_FONTE = "Sala do podcast";
static const char *SERVIDOR_PADRAO = "https://podcast.estudiosnave.com.br";

// ---------------- HTTP (libcurl, fora da linha da interface) ----------------

static size_t juntarResposta(char *p, size_t s, size_t n, void *destino)
{
	static_cast<std::string *>(destino)->append(p, s * n);
	return s * n;
}

struct RespostaHttp {
	long status = 0;
	std::string corpo;
};

static RespostaHttp chamarHttp(const std::string &metodo, const std::string &url, const std::string &corpo,
			       const std::string &token)
{
	RespostaHttp r;
	CURL *c = curl_easy_init();
	if (!c) {
		return r;
	}
	struct curl_slist *cab = nullptr;
	cab = curl_slist_append(cab, "Content-Type: application/json");
	cab = curl_slist_append(cab, "User-Agent: NaveCast-Studio/" PROJECT_VERSION);
	std::string autorizacao;
	if (!token.empty()) {
		autorizacao = "Authorization: Bearer " + token;
		cab = curl_slist_append(cab, autorizacao.c_str());
	}
	curl_easy_setopt(c, CURLOPT_URL, url.c_str());
	curl_easy_setopt(c, CURLOPT_HTTPHEADER, cab);
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, juntarResposta);
	curl_easy_setopt(c, CURLOPT_WRITEDATA, &r.corpo);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 20L);
	curl_easy_setopt(c, CURLOPT_FOLLOWLOCATION, 0L);
#if defined(_WIN32) && defined(CURLSSLOPT_REVOKE_BEST_EFFORT)
	curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_REVOKE_BEST_EFFORT);
#elif defined(_WIN32)
	curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NO_REVOKE);
#endif
	if (metodo == "POST") {
		curl_easy_setopt(c, CURLOPT_POST, 1L);
		curl_easy_setopt(c, CURLOPT_POSTFIELDS, corpo.c_str());
		curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE, (long)corpo.size());
	}
	if (curl_easy_perform(c) == CURLE_OK) {
		curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &r.status);
	}
	curl_slist_free_all(cab);
	curl_easy_cleanup(c);
	return r;
}

void NaveCastPainel::requisitar(const std::string &metodo, const std::string &caminho, const std::string &corpo,
				std::function<void(long, obs_data_t *)> aoTerminar)
{
	QPointer<NaveCastPainel> eu(this);
	std::string url = servidor + caminho;
	std::string tk = token;
	std::thread([eu, metodo, url, corpo, tk, aoTerminar]() {
		RespostaHttp r = chamarHttp(metodo, url, corpo, tk);
		QMetaObject::invokeMethod(
			qApp,
			[eu, r, aoTerminar]() {
				if (!eu) {
					return; // o painel já foi fechado
				}
				obs_data_t *dados = r.corpo.empty() ? obs_data_create() : obs_data_create_from_json(r.corpo.c_str());
				if (!dados) {
					dados = obs_data_create();
				}
				aoTerminar(r.status, dados);
				obs_data_release(dados);
			},
			Qt::QueuedConnection);
	}).detach();
}

// ---------------- o que fica guardado ----------------

// O token do vínculo fica criptografado pelo Windows para a conta de quem usa o PC (DPAPI): copiar o
// arquivo navecast.json para outro computador (ou outra conta) não leva o acesso junto.
static std::string protegerToken(const std::string &t)
{
#ifdef _WIN32
	if (t.empty()) {
		return "";
	}
	DATA_BLOB entrada = {(DWORD)t.size(), (BYTE *)t.data()};
	DATA_BLOB saida = {0, nullptr};
	if (!CryptProtectData(&entrada, L"NaveCast Studio", nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &saida)) {
		return "";
	}
	QByteArray b((const char *)saida.pbData, (int)saida.cbData);
	LocalFree(saida.pbData);
	return b.toBase64().toStdString();
#else
	return "";
#endif
}

static std::string abrirToken(const std::string &p)
{
#ifdef _WIN32
	if (p.empty()) {
		return "";
	}
	QByteArray b = QByteArray::fromBase64(QByteArray::fromStdString(p));
	DATA_BLOB entrada = {(DWORD)b.size(), (BYTE *)b.data()};
	DATA_BLOB saida = {0, nullptr};
	if (!CryptUnprotectData(&entrada, nullptr, nullptr, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &saida)) {
		return "";
	}
	std::string t((const char *)saida.pbData, saida.cbData);
	LocalFree(saida.pbData);
	return t;
#else
	return "";
#endif
}

void NaveCastPainel::carregar()
{
	servidor = SERVIDOR_PADRAO;
	char *caminho = obs_module_config_path("navecast.json");
	if (!caminho) {
		return;
	}
	obs_data_t *d = obs_data_create_from_json_file_safe(caminho, "bak");
	bfree(caminho);
	if (!d) {
		return;
	}
	const char *s = obs_data_get_string(d, "servidor");
	if (s && *s) {
		servidor = s; // só para testes (servidor local)
	}
	std::string protegido = obs_data_get_string(d, "tokenProtegido");
	token = protegido.empty() ? obs_data_get_string(d, "token") : abrirToken(protegido);
	bool antigo = protegido.empty() && !token.empty(); // versão anterior: token aberto no arquivo
	estudioNome = obs_data_get_string(d, "estudio");
	docaMostrada = obs_data_get_bool(d, "docaMostrada");
	obs_data_release(d);
	if (antigo) {
		salvar(); // regrava já criptografado
	}
}

void NaveCastPainel::salvar()
{
	char *caminho = obs_module_config_path("navecast.json");
	if (!caminho) {
		return;
	}
	char *pasta = obs_module_config_path("");
	if (pasta) {
		os_mkdirs(pasta);
		bfree(pasta);
	}
	obs_data_t *d = obs_data_create_from_json_file_safe(caminho, "bak");
	if (!d) {
		d = obs_data_create();
	}
	std::string protegido = protegerToken(token);
	if (!protegido.empty() || token.empty()) {
		obs_data_set_string(d, "tokenProtegido", protegido.c_str());
		obs_data_erase(d, "token");
	} else {
		obs_data_set_string(d, "token", token.c_str()); // sem DPAPI (fora do Windows)
	}
	obs_data_set_string(d, "estudio", estudioNome.c_str());
	obs_data_set_bool(d, "docaMostrada", docaMostrada);
	obs_data_save_json_safe(d, caminho, "tmp", "bak");
	obs_data_release(d);
	bfree(caminho);
}

// ---------------- interface ----------------
// Pouco texto na tela: o estado fica numa bolinha ao lado do título, a ação principal é um botão só e o
// resto (atualizar a sala, desvincular) fica no menu "⋯".

static QPointer<NaveCastPainel> painelAtual;

NaveCastPainel *NaveCastPainel::atual()
{
	return painelAtual.data();
}

NaveCastPainel::NaveCastPainel(QWidget *parent) : QFrame(parent)
{
	painelAtual = this;
	setObjectName("navecastPainel");
	setStyleSheet(QString::fromUtf8(
		"#navecastPainel { background: #070b09; border: 1px solid #1f2b26; border-radius: 12px; }"
		"#navecastPainel QLabel { color: #e9eeec; background: transparent; }"
		"#ncTitulo { font-weight: bold; font-size: 13px; }"
		"#ncEstado { font-size: 11px; font-weight: bold; border-radius: 9px; padding: 2px 8px; }"
		"#ncDetalhe { color: #aab4af; font-size: 12px; }"
		"#ncPrincipal { background: #1fffa9; color: #04140d; font-weight: bold; border: 0; border-radius: 9px; padding: 8px 12px; }"
		"#ncPrincipal:hover { background: #5bffc2; }"
		"#ncPrincipal:disabled { background: #24493b; color: #6f8a7f; }"
		"#ncSecundario { background: #121a17; color: #e9eeec; border: 1px solid #26332d; border-radius: 9px; padding: 6px 10px; }"
		"#ncSecundario:hover { border-color: #1fffa9; }"
		"#ncMais { background: transparent; color: #8fa39a; border: 0; font-size: 16px; font-weight: bold; padding: 0 4px; }"
		"#ncMais:hover { color: #ffffff; }"
		"#ncMais::menu-indicator { image: none; width: 0; }"
		"#ncLink { background: transparent; color: #1fffa9; border: 0; font-weight: bold; padding: 0; }"
		"#ncLink:hover { color: #5bffc2; }"
		"#ncVersao { color: #ffcf6b; font-size: 12px; }"));
	auto layout = new QVBoxLayout;
	layout->setContentsMargins(12, 10, 12, 12);
	layout->setSpacing(8);

	auto topo = new QHBoxLayout;
	topo->setSpacing(8);
	auto logo = new QLabel;
	logo->setPixmap(QPixmap(":/navecast/media/nave.png").scaledToHeight(20, Qt::SmoothTransformation));
	topo->addWidget(logo);
	auto titulo = new QLabel(QString::fromUtf8("NaveCast Studio"));
	titulo->setObjectName("ncTitulo");
	topo->addWidget(titulo, 1);
	estado = new QLabel;
	estado->setObjectName("ncEstado");
	topo->addWidget(estado);
	botaoMais = new QPushButton(QString::fromUtf8("⋯"));
	botaoMais->setObjectName("ncMais");
	botaoMais->setCursor(Qt::PointingHandCursor);
	botaoMais->setToolTip(QString::fromUtf8("Mais opções"));
	auto menu = new QMenu(botaoMais);
	auto acaoSala = menu->addAction(QString::fromUtf8("Atualizar a sala agora"));
	auto acaoDesvincular = menu->addAction(QString::fromUtf8("Desvincular este OBS"));
	botaoMais->setMenu(menu);
	topo->addWidget(botaoMais);
	layout->addLayout(topo);

	detalhe = new QLabel;
	detalhe->setObjectName("ncDetalhe");
	detalhe->setWordWrap(true);
	detalhe->setTextFormat(Qt::RichText);
	layout->addWidget(detalhe);

	botaoPrincipal = new QPushButton;
	botaoPrincipal->setObjectName("ncPrincipal");
	botaoPrincipal->setCursor(Qt::PointingHandCursor);
	layout->addWidget(botaoPrincipal);
	botaoCancelar = new QPushButton(QString::fromUtf8("Cancelar"));
	botaoCancelar->setObjectName("ncSecundario");
	botaoCancelar->setCursor(Qt::PointingHandCursor);
	layout->addWidget(botaoCancelar);

	// assistente de configuração: onde transmitir e a qualidade (refaz o teste do PC e da internet)
	auto linhaAssistente = new QHBoxLayout;
	linhaAssistente->setSpacing(8);
	botaoPlataformas = new QPushButton(QString::fromUtf8("Plataformas"));
	botaoPlataformas->setObjectName("ncSecundario");
	botaoPlataformas->setCursor(Qt::PointingHandCursor);
	botaoPlataformas->setToolTip(QString::fromUtf8("Onde a live vai: YouTube, Twitch, Kick, Facebook…"));
	botaoReanalisar = new QPushButton(QString::fromUtf8("Qualidade"));
	botaoReanalisar->setObjectName("ncSecundario");
	botaoReanalisar->setCursor(Qt::PointingHandCursor);
	botaoReanalisar->setToolTip(QString::fromUtf8("Testa a internet e o PC de novo e ajusta a qualidade da live e da gravação"));
	linhaAssistente->addWidget(botaoPlataformas, 1);
	linhaAssistente->addWidget(botaoReanalisar, 1);
	layout->addLayout(linhaAssistente);

	// versão nova do NaveCast Studio: uma linha com o link
	faixaVersao = new QWidget;
	auto lv = new QHBoxLayout(faixaVersao);
	lv->setContentsMargins(0, 2, 0, 0);
	avisoVersao = new QLabel;
	avisoVersao->setObjectName("ncVersao");
	lv->addWidget(avisoVersao, 1);
	auto botaoAtualizar = new QPushButton(QString::fromUtf8("Atualizar ↗"));
	botaoAtualizar->setObjectName("ncLink");
	botaoAtualizar->setCursor(Qt::PointingHandCursor);
	lv->addWidget(botaoAtualizar);
	faixaVersao->setVisible(false);
	layout->addWidget(faixaVersao);
	setLayout(layout);

	connect(botaoReanalisar, &QPushButton::clicked, [] { NaveAssistente::abrir(NaveAssistente::Reanalisar); });
	connect(botaoPlataformas, &QPushButton::clicked, [] { NaveAssistente::abrir(NaveAssistente::Plataformas); });
	connect(botaoAtualizar, &QPushButton::clicked, [this] { QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + "/baixar/navecast-studio"))); });
	connect(botaoPrincipal, &QPushButton::clicked, [this] {
		if (token.empty()) {
			conectar();
		} else {
			QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + "/diretor")));
		}
	});
	connect(botaoCancelar, &QPushButton::clicked, [this] { cancelarVinculo(); });
	connect(acaoSala, &QAction::triggered, [this] { atualizarSala(); });
	connect(acaoDesvincular, &QAction::triggered, [this] { desvincular(); });

	conferirTimer.setInterval(3000);
	connect(&conferirTimer, &QTimer::timeout, [this] { conferirVinculo(); });
	salaTimer.setInterval(5 * 60 * 1000); // confere o link da sala a cada 5 minutos
	connect(&salaTimer, &QTimer::timeout, [this] { atualizarSala(); });
	comandoTimer.setInterval(60 * 1000);
	connect(&comandoTimer, &QTimer::timeout, [this] { buscarComando(); });

	carregar();
	desenhar();
	obs_frontend_add_event_callback(eventoFrontend, this);
	if (!token.empty()) {
		salaTimer.start();
		comandoTimer.start();
	}
}

NaveCastPainel::~NaveCastPainel()
{
	obs_frontend_remove_event_callback(eventoFrontend, this);
}

void NaveCastPainel::desenhar()
{
	auto bolinha = [this](const char *texto, const char *cor, const char *fundo) {
		estado->setText(QString::fromUtf8("● ") + QString::fromUtf8(texto));
		estado->setStyleSheet(QString::fromUtf8("color: %1; background: %2;").arg(QString::fromUtf8(cor)).arg(QString::fromUtf8(fundo)));
	};
	const char *VERDE = "#1fffa9", *FUNDO_VERDE = "rgba(31,255,169,0.12)";
	const char *AMARELO = "#ffcf6b", *FUNDO_AMARELO = "rgba(255,207,107,0.13)";
	const char *CINZA = "#8fa39a", *FUNDO_CINZA = "rgba(143,163,154,0.12)";
	botaoCancelar->setVisible(false);
	botaoPrincipal->setEnabled(true);
	if (!token.empty()) {
		QString nome = QString::fromStdString(estudioNome).toHtmlEscaped();
		if (!ultimoErro.isEmpty()) {
			bolinha("Atenção", AMARELO, FUNDO_AMARELO);
			detalhe->setText(QString::fromUtf8("<b style='color:#ffffff'>%1</b><br>%2").arg(nome).arg(ultimoErro.toHtmlEscaped()));
		} else {
			bolinha("Conectado", VERDE, FUNDO_VERDE);
			detalhe->setText(QString::fromUtf8("<b style='color:#ffffff;font-size:13px'>%1</b>").arg(nome));
		}
		botaoPrincipal->setText(QString::fromUtf8("Abrir o estúdio ↗"));
		botaoMais->setVisible(true);
	} else if (!codigo.empty()) {
		bolinha("Aguardando", AMARELO, FUNDO_AMARELO);
		detalhe->setText(QString::fromUtf8("Confirme no navegador. Código "
						   "<b style='color:#1fffa9;font-size:14px;letter-spacing:1px'>%1</b>")
					 .arg(QString::fromStdString(codigo).toHtmlEscaped()));
		botaoPrincipal->setText(QString::fromUtf8("Abrir o navegador de novo"));
		botaoCancelar->setVisible(true);
		botaoMais->setVisible(false);
	} else {
		if (!ultimoErro.isEmpty()) {
			bolinha("Sem conexão", AMARELO, FUNDO_AMARELO);
			detalhe->setText(ultimoErro.toHtmlEscaped());
			botaoPrincipal->setText(QString::fromUtf8("Tentar de novo"));
		} else {
			bolinha("Desconectado", CINZA, FUNDO_CINZA);
			detalhe->setText(QString::fromUtf8("Conecte à sua conta para usar com o estúdio."));
			botaoPrincipal->setText(QString::fromUtf8("Conectar minha conta"));
		}
		botaoMais->setVisible(false);
	}
	emit vinculoMudou();
}

// ---------------- vínculo ----------------

// Defesa extra: o servidor só pode mandar caminhos do próprio estúdio. Um caminho com "@", "//" ou
// outro formato poderia levar o navegador (ou a fonte do OBS, que tem acesso total ao OBS) para
// outro site; então o plugin aceita só estes dois formatos.
static bool caminhoVincular(const std::string &c)
{
	static const QRegularExpression re(QStringLiteral("^/diretor/vincular[?]codigo=[A-Z0-9]{4}-[A-Z0-9]{4}$"));
	return re.match(QString::fromStdString(c)).hasMatch();
}
static bool caminhoSala(const std::string &c)
{
	static const QRegularExpression re(QStringLiteral("^/[a-z0-9-]{3,32}/obs[?]chave=[A-Za-z0-9%._~-]{8,80}$"));
	return re.match(QString::fromStdString(c)).hasMatch();
}

// conectar a conta (botão do painel ou do assistente): sem código, pede um; com código, reabre a página
void NaveCastPainel::conectar()
{
	if (!token.empty()) {
		return;
	}
	if (!codigo.empty() && !caminhoCodigo.empty()) {
		QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + caminhoCodigo)));
		return;
	}
	comecarVinculo();
}

void NaveCastPainel::cancelarVinculo()
{
	if (codigo.empty()) {
		return;
	}
	blog(LOG_INFO, "[NaveCast Studio] vínculo: cancelado no OBS");
	codigo.clear();
	segredo.clear();
	caminhoCodigo.clear();
	conferirTimer.stop();
	desenhar();
}

void NaveCastPainel::comecarVinculo()
{
	ultimoErro.clear();
	obs_data_t *corpo = obs_data_create();
	obs_data_set_string(corpo, "nomePc", QSysInfo::machineHostName().toUtf8().constData());
	std::string json = obs_data_get_json(corpo);
	obs_data_release(corpo);
	botaoPrincipal->setEnabled(false);
	requisitar("POST", "/api/obs/vincular", json, [this](long status, obs_data_t *d) {
		botaoPrincipal->setEnabled(true);
		if (status != 200) {
			blog(LOG_WARNING, "[NaveCast Studio] vínculo: o estúdio não respondeu ao pedido de código (HTTP %ld)", status);
			ultimoErro = QString::fromUtf8("Confira a internet e tente de novo.");
			desenhar();
			return;
		}
		std::string caminho = obs_data_get_string(d, "caminho");
		if (!caminhoVincular(caminho)) {
			ultimoErro = QString::fromUtf8("Por segurança, o vínculo foi cancelado. Tente mais tarde.");
			blog(LOG_WARNING, "[NaveCast Studio] caminho de vínculo recusado");
			desenhar();
			return;
		}
		codigo = obs_data_get_string(d, "codigo");
		segredo = obs_data_get_string(d, "segredo");
		caminhoCodigo = caminho;
		codigoExpira = QDateTime::currentMSecsSinceEpoch() + 10 * 60 * 1000;
		blog(LOG_INFO, "[NaveCast Studio] vínculo: código %s criado, navegador aberto para confirmar", codigo.c_str());
		QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + caminho)));
		conferirTimer.start();
		desenhar();
	});
}

void NaveCastPainel::conferirVinculo()
{
	if (codigo.empty()) {
		conferirTimer.stop();
		return;
	}
	if (QDateTime::currentMSecsSinceEpoch() > codigoExpira) {
		blog(LOG_INFO, "[NaveCast Studio] vínculo: o código venceu sem ser confirmado no navegador");
		codigo.clear();
		segredo.clear();
		caminhoCodigo.clear();
		conferirTimer.stop();
		ultimoErro = QString::fromUtf8("O código venceu. Clique para pedir outro.");
		desenhar();
		return;
	}
	obs_data_t *corpo = obs_data_create();
	obs_data_set_string(corpo, "codigo", codigo.c_str());
	obs_data_set_string(corpo, "segredo", segredo.c_str());
	std::string json = obs_data_get_json(corpo);
	obs_data_release(corpo);
	requisitar("POST", "/api/obs/vincular/conferir", json, [this](long status, obs_data_t *d) {
		if (status != 200 || codigo.empty()) {
			return;
		}
		std::string situacao = obs_data_get_string(d, "situacao");
		if (situacao == "vinculado") {
			blog(LOG_INFO, "[NaveCast Studio] vínculo: confirmado no navegador, OBS vinculado ao estúdio");
			token = obs_data_get_string(d, "token");
			obs_data_t *est = obs_data_get_obj(d, "estudio");
			if (est) {
				estudioNome = obs_data_get_string(est, "nome");
				obs_data_release(est);
			}
			codigo.clear();
			segredo.clear();
			caminhoCodigo.clear();
			ultimoErro.clear();
			conferirTimer.stop();
			salvar();
			desenhar();
			salaTimer.start();
			comandoTimer.start();
			atualizarSala();
		} else if (situacao == "vencido") {
			blog(LOG_INFO, "[NaveCast Studio] vínculo: o estúdio diz que o código venceu");
			codigo.clear();
			segredo.clear();
			caminhoCodigo.clear();
			conferirTimer.stop();
			ultimoErro = QString::fromUtf8("O código venceu. Clique para pedir outro.");
			desenhar();
		}
	});
}

void NaveCastPainel::desvincular()
{
	auto r = QMessageBox::question(this, QString::fromUtf8("Desvincular o OBS"),
				       QString::fromUtf8("Este OBS deixa de ser atualizado pelo estúdio. A fonte Sala do podcast continua na cena. Desvincular?"),
				       QMessageBox::Yes | QMessageBox::No, QMessageBox::No);
	if (r != QMessageBox::Yes) {
		return;
	}
	requisitar("POST", "/api/obs/desvincular", "{}", [](long, obs_data_t *) {});
	token.clear();
	estudioNome.clear();
	ultimoLink.clear();
	ultimoErro.clear();
	salaTimer.stop();
	comandoTimer.stop();
	salvar();
	desenhar();
}

// ---------------- a fonte "Sala do podcast" ----------------

void NaveCastPainel::atualizarSala()
{
	if (token.empty()) {
		return;
	}
	requisitar("GET", "/api/obs/estado", "", [this](long status, obs_data_t *d) {
		if (status == 401) {
			// desvinculado pela conta (ou o estúdio mudou): volta para "não vinculado"
			token.clear();
			estudioNome.clear();
			salaTimer.stop();
			comandoTimer.stop();
			ultimoErro = QString::fromUtf8("Este OBS foi desconectado da conta.");
			salvar();
			desenhar();
			return;
		}
		if (status == 403) {
			ultimoErro = QString::fromUtf8(obs_data_get_string(d, "erro"));
			if (ultimoErro.isEmpty()) {
				ultimoErro = QString::fromUtf8("Estúdio pausado.");
			}
			desenhar();
			return;
		}
		if (status != 200) {
			return; // sem internet agora: tenta de novo daqui a pouco
		}
		ultimoErro.clear();
		obs_data_t *est = obs_data_get_obj(d, "estudio");
		if (est) {
			estudioNome = obs_data_get_string(est, "nome");
			obs_data_release(est);
			salvar();
		}
		std::string link = obs_data_get_string(d, "linkObs");
		if (caminhoSala(link)) {
			garantirFonte(servidor + link + "&nc=plugin"); // a página sabe que o plugin cuida da live
		} else if (!link.empty()) {
			blog(LOG_WARNING, "[NaveCast Studio] link da sala recusado (formato inesperado)");
		}
		desenhar();
	});
}

// Iniciar/Parar a live pedido pelo painel do diretor: o servidor guarda o comando e o plugin busca
// (canal autenticado com o token). Com o painel aberto, pergunta a cada 3 s; fechado, a cada minuto.
void NaveCastPainel::buscarComando()
{
	if (token.empty()) {
		return;
	}
	requisitar("GET", "/api/obs/comando", "", [this](long status, obs_data_t *d) {
		if (status != 200) {
			return; // desvinculado, pausado ou sem internet: atualizarSala() cuida do resto
		}
		int intervalo = obs_data_get_bool(d, "rapido") ? 3000 : 60 * 1000;
		if (comandoTimer.interval() != intervalo) {
			comandoTimer.setInterval(intervalo);
		}
		obs_data_t *c = obs_data_get_obj(d, "comando");
		if (!c) {
			return;
		}
		std::string acao = obs_data_get_string(c, "acao");
		obs_data_release(c);
		if (acao == "iniciar" && !obs_frontend_streaming_active()) {
			blog(LOG_INFO, "[NaveCast Studio] o painel pediu: iniciar a live");
			obs_frontend_streaming_start();
		} else if (acao == "parar" && obs_frontend_streaming_active()) {
			blog(LOG_INFO, "[NaveCast Studio] o painel pediu: parar a live");
			obs_frontend_streaming_stop();
		}
	});
}

void NaveCastPainel::garantirFonte(const std::string &url)
{
	ultimoLink = url;
	obs_source_t *fonte = obs_get_source_by_name(NOME_FONTE);
	if (fonte) {
		obs_data_t *s = obs_source_get_settings(fonte);
		// a versão anterior forçava "Acesso total" (5): agora a live vai pelo plugin, a página só lê
		bool nivelAntigo = obs_data_get_int(s, "webpage_control_level") == 5;
		bool mudou = url != obs_data_get_string(s, "url") || nivelAntigo;
		if (mudou) {
			obs_data_set_string(s, "url", url.c_str());
			if (nivelAntigo) {
				obs_data_set_int(s, "webpage_control_level", 1);
			}
			obs_source_update(fonte, s);
			blog(LOG_INFO, "[NaveCast Studio] fonte Sala do podcast atualizada com o link novo da sala");
		}
		obs_data_release(s);
		obs_source_release(fonte);
		return;
	}
	struct obs_video_info ovi = {};
	uint32_t largura = 1920;
	uint32_t altura = 1080;
	if (obs_get_video_info(&ovi) && ovi.base_width && ovi.base_height) {
		largura = ovi.base_width;
		altura = ovi.base_height;
	}
	obs_data_t *s = obs_data_create();
	obs_data_set_string(s, "url", url.c_str());
	obs_data_set_int(s, "width", largura);
	obs_data_set_int(s, "height", altura);
	obs_data_set_bool(s, "reroute_audio", true); // o som dos convidados entra no OBS (no mixer)
	obs_data_set_int(s, "webpage_control_level", 1); // só ler o estado (a live é iniciada e parada pelo plugin)
	obs_data_set_bool(s, "shutdown", false);
	obs_data_set_bool(s, "restart_when_active", false);
	fonte = obs_source_create("browser_source", NOME_FONTE, s, nullptr);
	obs_data_release(s);
	if (!fonte) {
		return;
	}
	obs_source_t *cenaFonte = obs_frontend_get_current_scene();
	if (cenaFonte) {
		obs_scene_t *cena = obs_scene_from_source(cenaFonte);
		obs_sceneitem_t *item = cena ? obs_scene_add(cena, fonte) : nullptr;
		if (item) {
			struct vec2 limites;
			vec2_set(&limites, (float)largura, (float)altura);
			obs_sceneitem_set_bounds_type(item, OBS_BOUNDS_SCALE_INNER);
			obs_sceneitem_set_bounds(item, &limites);
		}
		obs_source_release(cenaFonte);
	}
	obs_source_release(fonte);
	blog(LOG_INFO, "[NaveCast Studio] fonte Sala do podcast criada na cena atual");
}

// ---------------- Configurações > Transmissão ----------------

void NaveCastPainel::abrirAjustesTransmissao()
{
	auto principal = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	QAction *acao = principal ? principal->findChild<QAction *>("action_Settings") : nullptr;
	if (!acao) {
		return;
	}
	// a janela de configurações abre na página que estava; logo depois de abrir, vai para Transmissão
	for (int espera : {150, 400, 900}) {
		QTimer::singleShot(espera, qApp, [] {
			for (QWidget *w : QApplication::topLevelWidgets()) {
				if (w->objectName() == "OBSBasicSettings" && w->isVisible()) {
					auto lista = w->findChild<QListWidget *>("listWidget");
					if (!lista) {
						continue;
					}
					// procura a aba pelo nome traduzido do próprio OBS (a posição muda entre versões:
					// no OBS 31+ entrou "Aparência" antes de "Transmissão")
					const char *nomeAba = obs_frontend_get_locale_string("Basic.Settings.Stream");
					QString alvo = QString::fromUtf8(nomeAba ? nomeAba : "Stream");
					for (int i = 0; i < lista->count(); i++) {
						if (lista->item(i)->text() == alvo) {
							if (lista->currentRow() != i) {
								lista->setCurrentRow(i);
							}
							break;
						}
					}
				}
			}
		});
	}
	acao->trigger();
}

// ---------------- eventos do OBS ----------------

void NaveCastPainel::eventoFrontend(enum obs_frontend_event event, void *dados)
{
	auto eu = static_cast<NaveCastPainel *>(dados);
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING) {
		QTimer::singleShot(800, eu, [eu] { eu->mostrarDocaPrimeiraVez(); });
		// o assistente de configuração abre sozinho na primeira vez (no lugar do assistente do OBS)
		QTimer::singleShot(1600, eu, [] { NaveAssistente::talvezPrimeiraVez(); });
		QTimer::singleShot(4000, eu, [eu] { eu->conferirVersao(); });
		QTimer::singleShot(2000, eu, [] { visual::aoAbrirObs(); });
	}
	if (event == OBS_FRONTEND_EVENT_FINISHED_LOADING || event == OBS_FRONTEND_EVENT_SCENE_COLLECTION_CHANGED) {
		// OBS abriu ou trocou de coleção de cenas: confere se a fonte da sala está lá e com o link certo
		QTimer::singleShot(1500, eu, [eu] { eu->atualizarSala(); });
	}
}

// Na primeira vez que o OBS abre com o plugin, a doca NaveCast Studio aparece encaixada à direita.
// Depois disso, quem manda é a pessoa (se fechar a doca, ela volta pelo menu Painéis/Docks).
void NaveCastPainel::mostrarDocaPrimeiraVez()
{
	if (docaMostrada) {
		return;
	}
	auto janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	QDockWidget *doca = janela ? janela->findChild<QDockWidget *>(QStringLiteral("NaveCastStudioDock")) : nullptr;
	if (!doca) {
		return;
	}
	if (!doca->isVisible()) {
		doca->setFloating(false);
		janela->addDockWidget(Qt::RightDockWidgetArea, doca);
		doca->show();
		doca->raise();
	}
	docaMostrada = true;
	salvar();
	blog(LOG_INFO, "[NaveCast Studio] doca mostrada na primeira abertura");
}

// ---------------- versão nova ----------------
// O servidor da Nave diz qual é a versão atual do NaveCast Studio (GET /api/obs/versao, sem dados do PC).

static int numeroVersao(const std::string &v)
{
	int a = 0, b = 0, c = 0;
	if (sscanf(v.c_str(), "%d.%d.%d", &a, &b, &c) != 3) {
		return 0;
	}
	return a * 1000000 + b * 1000 + c;
}

void NaveCastPainel::conferirVersao()
{
	requisitar("GET", "/api/obs/versao", "", [this](long status, obs_data_t *d) {
		if (status != 200) {
			return;
		}
		std::string v = obs_data_get_string(d, "versao");
		if (numeroVersao(v) > numeroVersao(PROJECT_VERSION)) {
			avisoVersao->setText(QString::fromUtf8("Versão %1 disponível").arg(QString::fromStdString(v).toHtmlEscaped()));
			avisoVersao->setToolTip(QString::fromUtf8("Você tem a %1.").arg(QString::fromUtf8(PROJECT_VERSION)));
			faixaVersao->setVisible(true);
			blog(LOG_INFO, "[NaveCast Studio] versão nova disponível: %s", v.c_str());
		}
	});
}

