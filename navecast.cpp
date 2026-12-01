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

NaveCastPainel::NaveCastPainel(QWidget *parent) : QFrame(parent)
{
	setObjectName("navecastPainel");
	setStyleSheet(QString::fromUtf8(
		"#navecastPainel { background: #070b09; border: 1px solid #1fffa9; border-radius: 10px; }"
		"#navecastPainel QLabel { color: #e9eeec; background: transparent; }"
		"#ncTitulo { font-weight: bold; font-size: 14px; }"
		"#ncEstado { color: #1fffa9; font-weight: bold; }"
		"#ncDetalhe { color: #aab4af; }"
		"#ncAviso { color: #ffcf6b; font-weight: bold; }"
		"#ncPrincipal { background: #1fffa9; color: #04140d; font-weight: bold; border: 0; border-radius: 8px; padding: 6px 12px; }"
		"#ncPrincipal:hover { background: #5bffc2; }"
		"#ncSecundario { background: #17211d; color: #e9eeec; border: 1px solid #2c3a34; border-radius: 8px; padding: 5px 10px; }"
		"#ncSecundario:hover { border-color: #1fffa9; }"
		"#ncLink { background: transparent; color: #8fa39a; border: 0; text-decoration: underline; padding: 2px; }"
		"#ncLink:hover { color: #e9eeec; }"));
	auto layout = new QVBoxLayout;
	layout->setContentsMargins(10, 8, 10, 10);
	layout->setSpacing(6);

	auto topo = new QHBoxLayout;
	auto logo = new QLabel;
	logo->setPixmap(QPixmap(":/navecast/media/nave.png").scaledToHeight(26, Qt::SmoothTransformation));
	topo->addWidget(logo);
	titulo = new QLabel(QString::fromUtf8("NaveCast Studio"));
	titulo->setObjectName("ncTitulo");
	topo->addWidget(titulo, 1);
	layout->addLayout(topo);

	estado = new QLabel;
	estado->setObjectName("ncEstado");
	estado->setWordWrap(true);
	layout->addWidget(estado);
	detalhe = new QLabel;
	detalhe->setObjectName("ncDetalhe");
	detalhe->setWordWrap(true);
	detalhe->setTextFormat(Qt::RichText);
	layout->addWidget(detalhe);

	botaoPrincipal = new QPushButton;
	botaoPrincipal->setObjectName("ncPrincipal");
	botaoPrincipal->setCursor(Qt::PointingHandCursor);
	layout->addWidget(botaoPrincipal);

	auto linha = new QHBoxLayout;
	botaoPainel = new QPushButton(QString::fromUtf8("Abrir o estúdio"));
	botaoPainel->setObjectName("ncSecundario");
	botaoPainel->setCursor(Qt::PointingHandCursor);
	botaoDesvincular = new QPushButton(QString::fromUtf8("Desvincular"));
	botaoDesvincular->setObjectName("ncSecundario");
	botaoDesvincular->setCursor(Qt::PointingHandCursor);
	linha->addWidget(botaoPainel, 1);
	linha->addWidget(botaoDesvincular, 1);
	layout->addLayout(linha);

	// assistente de configuração: refazer a análise (qualidade da live e da gravação) ou só as plataformas
	auto linhaAssistente = new QHBoxLayout;
	botaoReanalisar = new QPushButton(QString::fromUtf8("Reanalisar"));
	botaoReanalisar->setObjectName("ncSecundario");
	botaoReanalisar->setCursor(Qt::PointingHandCursor);
	botaoReanalisar->setToolTip(QString::fromUtf8("Testa o PC e a internet de novo e ajusta a qualidade da live e da gravação"));
	botaoPlataformas = new QPushButton(QString::fromUtf8("Plataformas"));
	botaoPlataformas->setObjectName("ncSecundario");
	botaoPlataformas->setCursor(Qt::PointingHandCursor);
	botaoPlataformas->setToolTip(QString::fromUtf8("Passo a passo para configurar onde a live vai (YouTube, Twitch, Kick, Facebook…)"));
	linhaAssistente->addWidget(botaoReanalisar, 1);
	linhaAssistente->addWidget(botaoPlataformas, 1);
	layout->addLayout(linhaAssistente);
	// visual simples (só o que a live do podcast usa) ou completo (Cenas, Fontes, Mixer, Transições)
	botaoVisual = new QPushButton;
	botaoVisual->setObjectName("ncLink");
	botaoVisual->setCursor(Qt::PointingHandCursor);
	auto textoVisual = [this] {
		botaoVisual->setText(visual::simplesAtivo() ? QString::fromUtf8("Mostrar cenas, fontes e mixer do OBS")
							    : QString::fromUtf8("Deixar o OBS no visual simples"));
	};
	textoVisual();
	visual::aoMudar(textoVisual);
	layout->addWidget(botaoVisual, 0, Qt::AlignHCenter);
	connect(botaoVisual, &QPushButton::clicked, [] {
		if (visual::simplesAtivo()) {
			visual::mostrarCompleto();
		} else {
			visual::aplicarSimples();
		}
	});

	// versão nova do NaveCast Studio
	avisoVersao = new QLabel;
	avisoVersao->setObjectName("ncAviso");
	avisoVersao->setWordWrap(true);
	avisoVersao->setVisible(false);
	layout->addWidget(avisoVersao);
	botaoAtualizar = new QPushButton(QString::fromUtf8("Baixar a atualização"));
	botaoAtualizar->setObjectName("ncPrincipal");
	botaoAtualizar->setCursor(Qt::PointingHandCursor);
	botaoAtualizar->setVisible(false);
	layout->addWidget(botaoAtualizar);
	setLayout(layout);
	connect(botaoReanalisar, &QPushButton::clicked, [] { NaveAssistente::abrir(NaveAssistente::Reanalisar); });
	connect(botaoPlataformas, &QPushButton::clicked, [] { NaveAssistente::abrir(NaveAssistente::Plataformas); });
	connect(botaoAtualizar, &QPushButton::clicked, [this] { QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + "/baixar/navecast-studio"))); });

	connect(botaoPrincipal, &QPushButton::clicked, [this] {
		if (token.empty()) {
			if (codigo.empty()) {
				comecarVinculo();
			} else {
				// cancelar o vínculo em andamento
				codigo.clear();
				segredo.clear();
				conferirTimer.stop();
				desenhar();
			}
		} else {
			atualizarSala();
		}
	});
	connect(botaoPainel, &QPushButton::clicked, [this] { QDesktopServices::openUrl(QUrl(QString::fromStdString(servidor + "/diretor"))); });
	connect(botaoDesvincular, &QPushButton::clicked, [this] { desvincular(); });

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
	if (!token.empty()) {
		estado->setText(QString::fromUtf8("Vinculado ao estúdio"));
		detalhe->setText(QString::fromUtf8("<b>%1</b><br>A fonte <b>Sala do podcast</b> fica sempre com o link certo.")
					 .arg(QString::fromStdString(estudioNome).toHtmlEscaped()));
		botaoPrincipal->setText(QString::fromUtf8("Atualizar a sala agora"));
		botaoPainel->setVisible(true);
		botaoDesvincular->setVisible(true);
	} else if (!codigo.empty()) {
		estado->setText(QString::fromUtf8("Confirme no navegador"));
		detalhe->setText(QString::fromUtf8("Código: <b style='color:#1fffa9;font-size:15px'>%1</b><br>Entre na sua conta na página que abriu e "
						   "clique em <b>Vincular este OBS</b>.")
					 .arg(QString::fromStdString(codigo).toHtmlEscaped()));
		botaoPrincipal->setText(QString::fromUtf8("Cancelar"));
		botaoPainel->setVisible(false);
		botaoDesvincular->setVisible(false);
	} else {
		estado->setText(QString::fromUtf8("OBS não vinculado"));
		detalhe->setText(QString::fromUtf8("Vincule ao seu estúdio virtual: a fonte <b>Sala do podcast</b> é criada sozinha e o "
						   "botão Iniciar live do painel passa a funcionar."));
		botaoPrincipal->setText(QString::fromUtf8("Vincular ao meu estúdio"));
		botaoPainel->setVisible(false);
		botaoDesvincular->setVisible(false);
	}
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

void NaveCastPainel::comecarVinculo()
{
	obs_data_t *corpo = obs_data_create();
	obs_data_set_string(corpo, "nomePc", QSysInfo::machineHostName().toUtf8().constData());
	std::string json = obs_data_get_json(corpo);
	obs_data_release(corpo);
	botaoPrincipal->setEnabled(false);
	requisitar("POST", "/api/obs/vincular", json, [this](long status, obs_data_t *d) {
		botaoPrincipal->setEnabled(true);
		if (status != 200) {
			estado->setText(QString::fromUtf8("Sem conexão com o estúdio"));
			detalhe->setText(QString::fromUtf8("Confira a internet e tente de novo."));
			return;
		}
		std::string caminho = obs_data_get_string(d, "caminho");
		if (!caminhoVincular(caminho)) {
			estado->setText(QString::fromUtf8("Resposta estranha do estúdio"));
			detalhe->setText(QString::fromUtf8("Por segurança, o vínculo foi cancelado. Tente de novo mais tarde."));
			blog(LOG_WARNING, "[NaveCast Studio] caminho de vínculo recusado");
			return;
		}
		codigo = obs_data_get_string(d, "codigo");
		segredo = obs_data_get_string(d, "segredo");
		codigoExpira = QDateTime::currentMSecsSinceEpoch() + 10 * 60 * 1000;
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
		codigo.clear();
		segredo.clear();
		conferirTimer.stop();
		desenhar();
		estado->setText(QString::fromUtf8("O código venceu"));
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
			token = obs_data_get_string(d, "token");
			obs_data_t *est = obs_data_get_obj(d, "estudio");
			if (est) {
				estudioNome = obs_data_get_string(est, "nome");
				obs_data_release(est);
			}
			codigo.clear();
			segredo.clear();
			conferirTimer.stop();
			salvar();
			desenhar();
			salaTimer.start();
			comandoTimer.start();
			atualizarSala();
		} else if (situacao == "vencido") {
			codigo.clear();
			segredo.clear();
			conferirTimer.stop();
			desenhar();
			estado->setText(QString::fromUtf8("O código venceu"));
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
			salvar();
			desenhar();
			estado->setText(QString::fromUtf8("O OBS foi desvinculado"));
			return;
		}
		if (status == 403) {
			estado->setText(QString::fromUtf8("Estúdio pausado"));
			detalhe->setText(QString::fromUtf8(obs_data_get_string(d, "erro")).toHtmlEscaped());
			return;
		}
		if (status != 200) {
			return; // sem internet agora: tenta de novo daqui a pouco
		}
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
			avisoVersao->setText(QString::fromUtf8("Nova versão do NaveCast Studio: %1 (você tem a %2).")
						     .arg(QString::fromStdString(v).toHtmlEscaped())
						     .arg(QString::fromUtf8(PROJECT_VERSION)));
			avisoVersao->setVisible(true);
			botaoAtualizar->setVisible(true);
			blog(LOG_INFO, "[NaveCast Studio] versão nova disponível: %s", v.c_str());
		}
	});
}

