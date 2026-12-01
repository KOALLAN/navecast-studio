// NaveCast Studio — Assistente de configuração para live e gravação.
// Copyright (C) 2026 Estúdios Nave
//
// This program is free software; you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#include "assistente.hpp"
#include "navecast.hpp"
#include "version.h"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <obs.h>
#include <util/config-file.h>
#include <util/platform.h>
#include <media-io/video-io.h>

#include <QApplication>
#include <QCloseEvent>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QFrame>
#include <QGraphicsOpacityEffect>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QMainWindow>
#include <QPainter>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QUrl>
#include <QVBoxLayout>

#include <curl/curl.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <random>
#include <mutex>
#include <thread>

// ---------------- tabelas ----------------

// qualidades (da melhor para a mais leve)
static const Qualidade QUALIDADES[] = {
	{1920, 1080, 60, 8000, "1080p 60 fps"},
	{1920, 1080, 30, 6000, "1080p 30 fps"},
	{1280, 720, 60, 5000, "720p 60 fps"},
	{1280, 720, 30, 4000, "720p 30 fps"},
};
static const int N_QUALIDADES = 4;
static const int AUDIO_KBPS = 160;
static const char *SERVIDOR_PADRAO_ASSISTENTE = "https://podcast.estudiosnave.com.br";

struct PlataformaDef {
	const char *id;
	const char *nome;
	const char *servicoObs;  // serviço da lista do OBS (rtmp_common) ou nullptr (servidor próprio)
	const char *servidor;    // servidor padrão (para saída extra ou servidor próprio)
	const char *paginaChave; // onde a pessoa pega a chave
	const char *paginaLive;  // onde muda título, descrição e vê o chat
	const char *comoChave;   // o passo a passo da chave
	bool login;              // dá para conectar a conta dentro do OBS (YouTube, Twitch)
	bool pedeServidor;       // a pessoa precisa copiar o servidor também
	int maxKbps;             // limite de bitrate da plataforma (0 = sem limite prático)
};

static const PlataformaDef PLATAFORMAS[] = {
	{"youtube", "YouTube", "YouTube - RTMPS", "rtmps://a.rtmps.youtube.com:443/live2", "https://studio.youtube.com/channel/UC/livestreaming/stream",
	 "https://studio.youtube.com/channel/UC/livestreaming",
	 "No YouTube Studio, clique em <b>Criar &gt; Transmitir ao vivo</b>, abra a aba <b>Stream</b> e copie a <b>Chave de transmissão</b>.",
	 true, false, 0},
	{"twitch", "Twitch", "Twitch", "rtmp://live.twitch.tv/app", "https://dashboard.twitch.tv/settings/stream", "https://dashboard.twitch.tv/stream-manager",
	 "No painel da Twitch, abra <b>Configurações &gt; Transmissão</b> e copie a <b>Chave de transmissão principal</b>.", true, false, 6000},
	{"kick", "Kick", nullptr, "rtmps://fa723fc1b171.global-contribute.live-video.net/app", "https://kick.com/dashboard/settings/stream",
	 "https://kick.com/dashboard/stream",
	 "No painel da Kick, abra <b>Configurações &gt; Stream</b> e copie a <b>URL do stream</b> e a <b>Chave do stream</b>.", false, true, 8000},
	{"facebook", "Facebook", "Facebook Live", "rtmps://rtmp-api.facebook.com:443/rtmp/", "https://www.facebook.com/live/producer",
	 "https://www.facebook.com/live/producer",
	 "No Facebook, abra o <b>Live Producer</b>, escolha <b>Software de transmissão</b> e copie a <b>Chave de transmissão</b>.", false, false, 9000},
	{"trovo", "Trovo", "Trovo", "rtmp://livepush.trovo.live/live/", "https://studio.trovo.live/stream", "https://studio.trovo.live/stream",
	 "No Trovo Studio, abra <b>Transmitir</b> e copie a <b>Chave de transmissão</b>.", false, false, 9000},
	{"rtmp", "Outra (RTMP)", nullptr, "", "", "",
	 "Na plataforma de destino, copie o <b>endereço do servidor</b> (começa com rtmp:// ou rtmps://) e a <b>chave de transmissão</b>.", false, true,
	 0},
};
static const int N_PLATAFORMAS = 6;

static QPointer<NaveAssistente> aberto;
static bool primeiraAberturaObs = false;

static const char *ESTILO = R"(
QDialog#naveAssistente { background: #070b09; }
#naveAssistente QLabel { color: #e9eeec; background: transparent; }
#naveAssistente QScrollArea, #naveAssistente QScrollArea > QWidget > QWidget { background: transparent; border: 0; }
#naveAssistente #aTopo { color: #8fa39a; font-size: 12px; font-weight: bold; letter-spacing: 1px; }
#naveAssistente #aTitulo { font-size: 25px; font-weight: 900; color: #ffffff; }
#naveAssistente #aSub { font-size: 14px; color: #aab4af; }
#naveAssistente #aTexto { font-size: 14px; color: #cfd8d4; }
#naveAssistente #aDica { font-size: 12px; color: #7d8c85; }
#naveAssistente #aSelo { background: rgba(31,255,169,0.12); color: #1fffa9; border: 1px solid rgba(31,255,169,0.35);
	border-radius: 11px; padding: 3px 12px; font-size: 12px; font-weight: bold; }
#naveAssistente #aOrdem { background: #1fffa9; color: #04140d; border-radius: 11px; padding: 2px 10px; font-size: 12px; font-weight: 900; }
#naveAssistente #aRecomendado { background: rgba(255,207,107,0.14); color: #ffcf6b; border-radius: 9px; padding: 1px 9px; font-size: 11px; font-weight: bold; }
#naveAssistente #aCartao { background: #0f1613; border: 1px solid #1f2b26; border-radius: 14px; }
#naveAssistente #aCartaoDestaque { background: qlineargradient(x1:0,y1:0,x2:1,y2:1, stop:0 #0d2a1f, stop:1 #0a1511);
	border: 1px solid #1fffa9; border-radius: 16px; }
#naveAssistente #aQualidade { font-size: 30px; font-weight: 900; color: #1fffa9; }
#naveAssistente #aEtapa { font-size: 14px; color: #cfd8d4; }
#naveAssistente #aEtapaFeita { font-size: 13px; color: #8fa39a; }
#naveAssistente #aResultado { font-size: 12px; color: #1fffa9; }
#naveAssistente #aAlerta { font-size: 13px; color: #ffcf6b; }
#naveAssistente QLineEdit { background: #0b110f; color: #e9eeec; border: 1px solid #2c3a34; border-radius: 10px; padding: 9px 12px; font-size: 14px; }
#naveAssistente QLineEdit:focus { border-color: #1fffa9; }
#naveAssistente QPushButton#aPrincipal { background: #1fffa9; color: #04140d; font-weight: 900; font-size: 15px;
	border: 0; border-radius: 22px; padding: 11px 28px; min-height: 22px; }
#naveAssistente QPushButton#aPrincipal:hover { background: #5bffc2; }
#naveAssistente QPushButton#aPrincipal:disabled { background: #24493b; color: #6f8a7f; }
#naveAssistente QPushButton#aSecundario { background: #141d19; color: #e9eeec; border: 1px solid #2c3a34;
	border-radius: 20px; padding: 9px 20px; font-size: 14px; }
#naveAssistente QPushButton#aSecundario:hover { border-color: #1fffa9; }
#naveAssistente QPushButton#aSecundario:disabled { color: #56645e; border-color: #1c2622; }
#naveAssistente QPushButton#aOpcao { background: #0f1613; color: #e9eeec; border: 1px solid #23302b; border-radius: 14px;
	padding: 13px 16px; font-size: 14px; text-align: left; }
#naveAssistente QPushButton#aOpcao:hover { border-color: #1fffa9; background: #12201a; }
#naveAssistente QPushButton#aOpcao:checked { border: 2px solid #1fffa9; background: #0f241b; }
#naveAssistente QPushButton#aLink { background: transparent; color: #8fa39a; border: 0; font-size: 13px; text-decoration: underline; padding: 4px; }
#naveAssistente QPushButton#aLink:hover { color: #e9eeec; }
)";

static QString t(const char *s)
{
	return QString::fromUtf8(s);
}

static QLabel *rotulo(const QString &texto, const char *id, bool quebra = true)
{
	auto l = new QLabel(texto);
	l->setObjectName(id);
	l->setWordWrap(quebra);
	l->setTextFormat(Qt::RichText);
	return l;
}

static QPushButton *botao(const QString &texto, const char *id)
{
	auto b = new QPushButton(texto);
	b->setObjectName(id);
	b->setCursor(Qt::PointingHandCursor);
	b->setAutoDefault(false);
	return b;
}

// um cartão clicável com título e uma descrição (que quebra linha): as opções "conta" ou "chave"
static QPushButton *opcao(const QString &titulo, const QString &descricao)
{
	auto b = botao("", "aOpcao");
	b->setCheckable(true);
	auto v = new QVBoxLayout(b);
	v->setContentsMargins(16, 11, 16, 11);
	v->setSpacing(3);
	auto t1 = rotulo(titulo, "aTexto");
	auto t2 = rotulo(descricao, "aDica");
	t1->setAttribute(Qt::WA_TransparentForMouseEvents);
	t2->setAttribute(Qt::WA_TransparentForMouseEvents);
	v->addWidget(t1);
	v->addWidget(t2);
	b->setMinimumHeight(74);
	return b;
}

static QString gb(unsigned long long mb)
{
	return QString::number(mb / 1024.0, 'f', mb >= 10240 ? 0 : 1).replace('.', ',') + " GB";
}

static QString mbps(double v)
{
	return QString::number(v, 'f', 1).replace('.', ',');
}

static void limpar(QLayout *l)
{
	while (QLayoutItem *it = l->takeAt(0)) {
		if (it->widget()) {
			it->widget()->deleteLater();
		} else if (it->layout()) {
			limpar(it->layout());
		}
		delete it;
	}
}

static void abrirUrl(const char *u)
{
	if (u && *u) {
		QDesktopServices::openUrl(QUrl(QString::fromUtf8(u)));
	}
}

// ---------------- o que fica guardado (assistente.json) ----------------
// { visto, maxPc, plataformas: [{ id, nome, principal, login, ativa }] } — as chaves NÃO ficam aqui
// (a da principal fica no próprio OBS; as das outras, nas saídas do NaveCast Studio)

static std::string caminhoConfig(const char *arquivo)
{
	char *c = obs_module_config_path(arquivo);
	std::string s = c ? c : "";
	bfree(c);
	return s;
}

static bool jaVisto()
{
	obs_data_t *d = obs_data_create_from_json_file_safe(caminhoConfig("assistente.json").c_str(), "bak");
	bool v = d && obs_data_get_bool(d, "visto");
	obs_data_release(d);
	return v;
}

static int defPorId(const char *id)
{
	for (int i = 0; i < N_PLATAFORMAS; i++) {
		if (strcmp(PLATAFORMAS[i].id, id) == 0) {
			return i;
		}
	}
	return -1;
}

// Uma plataforma já configurada antes: a chave e o servidor vêm de onde estão guardados (a principal no
// próprio OBS, as outras nas saídas do NaveCast Studio). O assistente.json não guarda chaves.
static void completarChave(Escolha &e)
{
	const PlataformaDef &d = PLATAFORMAS[e.def];
	if (!e.chave.empty() || e.login) {
		return;
	}
	if (e.principal) {
		obs_service_t *svc = obs_frontend_get_streaming_service();
		obs_data_t *st = svc ? obs_service_get_settings(svc) : nullptr;
		if (st) {
			const char *servico = obs_data_get_string(st, "service");
			const char *serv = obs_data_get_string(st, "server");
			bool mesma = (d.servicoObs && strcmp(servico, d.servicoObs) == 0) ||
				     (!d.servicoObs && strcmp(obs_service_get_type(svc), "rtmp_custom") == 0 &&
				      (strcmp(d.id, "rtmp") == 0 || strstr(serv, "live-video.net")));
			if (mesma) {
				e.chave = obs_data_get_string(st, "key");
				if (d.pedeServidor) {
					e.servidor = serv;
				}
			}
			obs_data_release(st);
		}
	} else {
		std::string nome = strcmp(d.id, "rtmp") == 0 && !e.nome.empty() ? e.nome : d.nome;
		std::string serv, chave;
		if (navecast_ler_saida_assistente(nome.c_str(), serv, chave)) {
			e.chave = chave;
			e.servidor = serv;
		}
	}
}

void NaveAssistente::carregarSalvo()
{
	obs_data_t *d = obs_data_create_from_json_file_safe(caminhoConfig("assistente.json").c_str(), "bak");
	if (!d) {
		return;
	}
	if (obs_data_has_user_value(d, "maxPc")) {
		maxPc = (int)obs_data_get_int(d, "maxPc");
	}
	escolhas.clear();
	obs_data_array_t *a = obs_data_get_array(d, "plataformas");
	for (size_t i = 0; i < obs_data_array_count(a); i++) {
		obs_data_t *p = obs_data_array_item(a, i);
		int def = defPorId(obs_data_get_string(p, "id"));
		if (def >= 0) {
			Escolha e;
			e.def = def;
			e.nome = obs_data_get_string(p, "nome");
			e.principal = obs_data_get_bool(p, "principal");
			e.login = obs_data_get_bool(p, "login");
			e.ativa = !obs_data_has_user_value(p, "ativa") || obs_data_get_bool(p, "ativa");
			completarChave(e);
			escolhas.push_back(e);
		}
		obs_data_release(p);
	}
	obs_data_array_release(a);
	obs_data_release(d);
}

void NaveAssistente::salvar(bool visto)
{
	char *pasta = obs_module_config_path("");
	if (pasta) {
		os_mkdirs(pasta);
		bfree(pasta);
	}
	std::string c = caminhoConfig("assistente.json");
	obs_data_t *d = obs_data_create_from_json_file_safe(c.c_str(), "bak");
	if (!d) {
		d = obs_data_create();
	}
	if (visto) {
		obs_data_set_bool(d, "visto", true);
	}
	if (maxPc >= 0) {
		obs_data_set_int(d, "maxPc", maxPc);
	}
	obs_data_array_t *a = obs_data_array_create();
	for (auto &e : escolhas) {
		obs_data_t *p = obs_data_create();
		obs_data_set_string(p, "id", PLATAFORMAS[e.def].id);
		obs_data_set_string(p, "nome", e.nome.c_str());
		obs_data_set_bool(p, "principal", e.principal);
		obs_data_set_bool(p, "login", e.login);
		obs_data_set_bool(p, "ativa", e.ativa);
		obs_data_array_push_back(a, p);
		obs_data_release(p);
	}
	obs_data_set_array(d, "plataformas", a);
	obs_data_array_release(a);
	obs_data_save_json_safe(d, c.c_str(), "tmp", "bak");
	obs_data_release(d);
}

static std::string servidorNave()
{
	obs_data_t *d = obs_data_create_from_json_file_safe(caminhoConfig("navecast.json").c_str(), "bak");
	std::string s = d ? obs_data_get_string(d, "servidor") : "";
	obs_data_release(d);
	return s.empty() ? SERVIDOR_PADRAO_ASSISTENTE : s;
}

// ---------------- animação ----------------

CarregadorNave::CarregadorNave(QWidget *parent) : QWidget(parent)
{
	setFixedSize(150, 150);
	logo = QPixmap(":/navecast/media/nave.png").scaledToHeight(54, Qt::SmoothTransformation);
	tique.setInterval(16);
	connect(&tique, &QTimer::timeout, this, [this] {
		fase += 0.016;
		update();
	});
	tique.start();
}

void CarregadorNave::setPronto(bool p)
{
	pronto = p;
	update();
}

void CarregadorNave::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	QPointF c(width() / 2.0, height() / 2.0);
	QColor verde(31, 255, 169);
	double pulso = 0.5 + 0.5 * std::sin(fase * 3.2);
	QRadialGradient g(c, 62);
	QColor v1 = verde;
	v1.setAlphaF(pronto ? 0.35 : 0.10 + 0.16 * pulso);
	QColor v0 = verde;
	v0.setAlphaF(0);
	g.setColorAt(0, v1);
	g.setColorAt(1, v0);
	p.setPen(Qt::NoPen);
	p.setBrush(g);
	p.drawEllipse(c, 70, 70);
	struct Anel {
		double raio, vel, tam, largura, alfa;
	} aneis[] = {{64, 1.6, 110, 4, 1.0}, {52, -2.3, 70, 3, 0.75}, {41, 3.1, 40, 2.5, 0.5}};
	for (auto &a : aneis) {
		QColor cor = verde;
		cor.setAlphaF(pronto ? 0.9 : a.alfa);
		p.setPen(QPen(cor, a.largura, Qt::SolidLine, Qt::RoundCap));
		p.setBrush(Qt::NoBrush);
		QRectF r(c.x() - a.raio, c.y() - a.raio, a.raio * 2, a.raio * 2);
		if (pronto) {
			p.drawEllipse(r);
		} else {
			int ini = (int)(std::fmod(fase * a.vel * 160.0, 360.0) * 16);
			p.drawArc(r, ini, (int)(a.tam * 16));
			p.drawArc(r, ini + 180 * 16, (int)(a.tam * 0.35 * 16));
		}
	}
	if (!pronto) {
		for (int i = 0; i < 3; i++) {
			double ang = fase * 2.2 + i * 2.094;
			QPointF pt(c.x() + std::cos(ang) * 72, c.y() + std::sin(ang) * 72);
			QColor cor = verde;
			cor.setAlphaF(0.4 + 0.6 * ((i + 1) / 3.0));
			p.setPen(Qt::NoPen);
			p.setBrush(cor);
			p.drawEllipse(pt, 3.2, 3.2);
		}
	}
	p.setBrush(QColor(5, 8, 7));
	p.setPen(QPen(QColor(31, 255, 169, 120), 1.5));
	p.drawEllipse(c, 33, 33);
	if (!logo.isNull()) {
		double esc = (1.0 + (pronto ? 0 : 0.04 * pulso)) * 0.78;
		QSizeF ts(logo.width() * esc, logo.height() * esc);
		p.drawPixmap(QRectF(c.x() - ts.width() / 2, c.y() - ts.height() / 2, ts.width(), ts.height()), logo, logo.rect());
	}
}

// ---------------- abrir ----------------

void NaveAssistente::marcarPrimeiraAberturaObs()
{
	primeiraAberturaObs = true;
}

void NaveAssistente::abrir(Modo modo)
{
	if (aberto) {
		aberto->show();
		aberto->raise();
		aberto->activateWindow();
		return;
	}
	auto janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	aberto = new NaveAssistente(modo, janela);
	aberto->setAttribute(Qt::WA_DeleteOnClose);
	aberto->show();
	aberto->raise();
	aberto->activateWindow();
}

void NaveAssistente::talvezPrimeiraVez()
{
	if (jaVisto()) {
		return;
	}
	blog(LOG_INFO, "[NaveCast Studio] assistente de configuração: primeira vez (OBS recém-instalado: %s)",
	     primeiraAberturaObs ? "sim" : "não");
	abrir(Completo);
}

enum { P_BOAS, P_ESCOLHA, P_PLATAFORMA, P_ANALISE, P_RESULTADO, P_GRAVACAO, P_ORIENTACOES };

// troca de página com um "fade" curtinho
static void irPara(QStackedWidget *p, int i)
{
	p->setCurrentIndex(i);
	auto w = p->currentWidget();
	auto ef = new QGraphicsOpacityEffect(w);
	w->setGraphicsEffect(ef);
	auto an = new QPropertyAnimation(ef, "opacity", w);
	an->setDuration(260);
	an->setStartValue(0.0);
	an->setEndValue(1.0);
	QObject::connect(an, &QPropertyAnimation::finished, w, [w] { w->setGraphicsEffect(nullptr); });
	an->start(QAbstractAnimation::DeleteWhenStopped);
}

NaveAssistente::NaveAssistente(Modo m, QWidget *parent) : QDialog(parent), modo(m), vivo(std::make_shared<std::atomic<bool>>(true))
{
	setObjectName("naveAssistente");
	setWindowTitle(t("Assistente de configuração — NaveCast Studio"));
	setWindowFlags(windowFlags() & ~Qt::WindowContextHelpButtonHint);
	setStyleSheet(t(ESTILO));
	resize(780, 680);
	setMinimumSize(660, 600);
	carregarSalvo();

	auto raiz = new QVBoxLayout(this);
	raiz->setContentsMargins(34, 22, 34, 24);
	raiz->setSpacing(10);
	auto topo = new QHBoxLayout;
	auto logo = new QLabel;
	logo->setPixmap(QPixmap(":/navecast/media/nave.png").scaledToHeight(22, Qt::SmoothTransformation));
	topo->addWidget(logo);
	topo->addWidget(rotulo(t("NAVECAST STUDIO · ASSISTENTE DE CONFIGURAÇÃO"), "aTopo", false), 1);
	raiz->addLayout(topo);

	paginas = new QStackedWidget;
	paginas->addWidget(paginaBoasVindas());
	paginas->addWidget(paginaEscolha());
	paginas->addWidget(paginaPlataforma());
	paginas->addWidget(paginaAnalise());
	paginas->addWidget(paginaResultado());
	paginas->addWidget(paginaGravacao());
	paginas->addWidget(paginaOrientacoes());
	raiz->addWidget(paginas, 1);

	if (modo == Reanalisar) {
		setWindowTitle(t("Reanalisar a qualidade — NaveCast Studio"));
		QTimer::singleShot(0, this, [this] {
			if (obs_frontend_streaming_active() || obs_frontend_recording_active()) {
				paginas->setCurrentIndex(P_BOAS);
			} else {
				comecarAnalise(false);
			}
		});
	} else if (modo == Plataformas) {
		setWindowTitle(t("Configurar as plataformas — NaveCast Studio"));
		// já vem com as plataformas de antes marcadas, na mesma ordem
		ordem.clear();
		for (auto &e : escolhas) {
			ordem.push_back(e.def);
		}
		atualizarEscolha();
		paginas->setCurrentIndex(P_ESCOLHA);
	}
}

NaveAssistente::~NaveAssistente()
{
	vivo->store(false);
	encerrarTeste(false);
	if (!chuvisco.empty()) {
		// fechou no meio do teste (ex.: o OBS saindo): tira o chuvisco da tela
		obs_remove_main_render_callback(desenharChuvisco, this);
		obs_enter_graphics();
		for (auto tex : chuvisco) {
			gs_texture_destroy(tex);
		}
		obs_leave_graphics();
		chuvisco.clear();
	}
}

void NaveAssistente::keyPressEvent(QKeyEvent *e)
{
	if (e->key() == Qt::Key_Escape && testando) {
		return; // no meio do teste, Esc não fecha
	}
	QDialog::keyPressEvent(e);
}

void NaveAssistente::closeEvent(QCloseEvent *e)
{
	if (testando) {
		cancelado = true;
		encerrarTeste(true); // volta o vídeo do OBS como estava
		testando = false;
	}
	salvar(true);
	vivo->store(false);
	e->accept();
}

// ---------------- 1. boas-vindas ----------------

QWidget *NaveAssistente::paginaBoasVindas()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(14);
	l->addStretch(1);
	auto anim = new CarregadorNave;
	anim->setPronto(true);
	l->addWidget(anim, 0, Qt::AlignHCenter);
	l->addWidget(rotulo(t("Live e gravação"), "aSelo", false), 0, Qt::AlignHCenter);
	auto tit = rotulo(t("Assistente de configuração para live e gravação"), "aTitulo");
	tit->setAlignment(Qt::AlignCenter);
	l->addWidget(tit);
	auto sub = rotulo(t("Vamos configurar as plataformas onde você vai transmitir o seu podcast e, depois, deixar o OBS "
			    "na melhor qualidade que o seu PC e a sua internet aguentam."),
			  "aSub");
	sub->setAlignment(Qt::AlignCenter);
	l->addWidget(sub);
	auto dica = rotulo(t("Leva poucos minutos. Durante o teste do PC, a tela do OBS mostra um chuvisco: é normal."), "aDica");
	dica->setAlignment(Qt::AlignCenter);
	l->addWidget(dica);
	avisoAtivo = rotulo(t("Pare a live e a gravação antes de começar."), "aAlerta");
	avisoAtivo->setAlignment(Qt::AlignCenter);
	avisoAtivo->setVisible(false);
	l->addWidget(avisoAtivo);
	l->addSpacing(6);
	auto linha = new QHBoxLayout;
	linha->addStretch(1);
	auto depois = botao(t("Agora não"), "aSecundario");
	botaoComecar = botao(t("Vamos lá!"), "aPrincipal");
	linha->addWidget(depois);
	linha->addSpacing(8);
	linha->addWidget(botaoComecar);
	linha->addStretch(1);
	l->addLayout(linha);
	l->addStretch(1);
	connect(depois, &QPushButton::clicked, this, [this] { close(); });
	connect(botaoComecar, &QPushButton::clicked, this, [this] {
		if (modo == Reanalisar) {
			comecarAnalise(false);
		} else {
			irPara(paginas, P_ESCOLHA);
		}
	});
	auto conferir = new QTimer(w);
	auto atualizar = [this] {
		bool ativo = obs_frontend_streaming_active() || obs_frontend_recording_active();
		avisoAtivo->setVisible(ativo);
		botaoComecar->setEnabled(!ativo);
	};
	connect(conferir, &QTimer::timeout, this, atualizar);
	conferir->start(700);
	QTimer::singleShot(0, this, atualizar);
	return w;
}

// ---------------- 2. escolher as plataformas ----------------

QWidget *NaveAssistente::paginaEscolha()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(10);
	l->addWidget(rotulo(t("Etapa 1 · Plataformas"), "aSelo", false), 0, Qt::AlignLeft);
	l->addWidget(rotulo(t("Onde você vai transmitir o seu podcast?"), "aTitulo"));
	l->addWidget(rotulo(t("Marque as plataformas. A <b>primeira que você marcar é a principal</b> (fica dentro do OBS); as outras "
			       "recebem a mesma live ao mesmo tempo. Recomendamos o <b>YouTube</b> como principal."),
			     "aSub"));
	auto grade = new QVBoxLayout;
	grade->setSpacing(8);
	for (int i = 0; i < N_PLATAFORMAS; i++) {
		auto b = botao("", "aOpcao");
		b->setCheckable(true);
		b->setMinimumHeight(48);
		auto h = new QHBoxLayout(b);
		h->setContentsMargins(16, 0, 14, 0);
		auto nome = rotulo(t("<b>%1</b>").arg(t(PLATAFORMAS[i].nome)), "aTexto", false);
		nome->setAttribute(Qt::WA_TransparentForMouseEvents);
		h->addWidget(nome, 0, Qt::AlignVCenter);
		if (i == 0) {
			auto rec = rotulo(t("recomendado como principal"), "aRecomendado", false);
			rec->setAttribute(Qt::WA_TransparentForMouseEvents);
			h->addWidget(rec, 0, Qt::AlignVCenter);
		}
		h->addStretch(1);
		auto selo = rotulo("", "aOrdem", false);
		selo->setAttribute(Qt::WA_TransparentForMouseEvents);
		selo->setVisible(false);
		h->addWidget(selo, 0, Qt::AlignVCenter);
		grade->addWidget(b);
		botoesPlataforma.push_back(b);
		selosOrdem.push_back(selo);
		connect(b, &QPushButton::clicked, this, [this, i](bool marcado) {
			auto it = std::find(ordem.begin(), ordem.end(), i);
			if (marcado && it == ordem.end()) {
				ordem.push_back(i);
			} else if (!marcado && it != ordem.end()) {
				ordem.erase(it);
			}
			atualizarEscolha();
		});
	}
	l->addLayout(grade);
	l->addStretch(1);
	auto linha = new QHBoxLayout;
	auto pular = botao(t("Configurar depois"), "aLink");
	avancarEscolha = botao(t("Avançar"), "aPrincipal");
	avancarEscolha->setEnabled(false);
	linha->addWidget(pular);
	linha->addStretch(1);
	linha->addWidget(avancarEscolha);
	l->addLayout(linha);
	connect(pular, &QPushButton::clicked, this, [this] {
		if (modo == Plataformas) {
			close();
			return;
		}
		escolhas.clear();
		comecarAnalise(false);
	});
	connect(avancarEscolha, &QPushButton::clicked, this, [this] { comecarPlataformas(); });
	return w;
}

void NaveAssistente::atualizarEscolha()
{
	for (int i = 0; i < (int)botoesPlataforma.size(); i++) {
		auto it = std::find(ordem.begin(), ordem.end(), i);
		bool marcado = it != ordem.end();
		botoesPlataforma[i]->setChecked(marcado);
		selosOrdem[i]->setVisible(marcado);
		if (marcado) {
			int n = (int)(it - ordem.begin());
			selosOrdem[i]->setText(n == 0 ? t("1 · principal") : QString::number(n + 1));
		}
	}
	if (avancarEscolha) {
		avancarEscolha->setEnabled(!ordem.empty());
	}
}

// ---------------- 3. configurar cada plataforma ----------------

QWidget *NaveAssistente::paginaPlataforma()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(10);
	platContador = rotulo("", "aSelo", false);
	l->addWidget(platContador, 0, Qt::AlignLeft);
	platTitulo = rotulo("", "aTitulo");
	l->addWidget(platTitulo);
	auto rolagem = new QScrollArea;
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	auto dentro = new QWidget;
	auto dl = new QVBoxLayout(dentro);
	dl->setContentsMargins(0, 0, 8, 0);
	platCorpo = new QVBoxLayout;
	platCorpo->setSpacing(10);
	dl->addLayout(platCorpo);
	dl->addStretch(1);
	rolagem->setWidget(dentro);
	l->addWidget(rolagem, 1);
	auto linha = new QHBoxLayout;
	auto voltar = botao(t("Voltar"), "aSecundario");
	platAvancar = botao(t("Avançar"), "aPrincipal");
	linha->addWidget(voltar);
	linha->addStretch(1);
	linha->addWidget(platAvancar);
	l->addLayout(linha);
	connect(voltar, &QPushButton::clicked, this, [this] {
		if (platAtual == 0) {
			irPara(paginas, P_ESCOLHA);
		} else {
			mostrarPlataforma(platAtual - 1);
		}
	});
	connect(platAvancar, &QPushButton::clicked, this, [this] {
		if (!guardarPlataforma()) {
			return;
		}
		if (platAtual + 1 < (int)escolhas.size()) {
			mostrarPlataforma(platAtual + 1);
			return;
		}
		gravarSaidasExtras();
		salvar(false);
		// plataformas prontas: agora a qualidade (no modo Plataformas, só a internet se o PC já foi testado)
		comecarAnalise(modo == Plataformas && maxPc >= 0);
	});
	return w;
}

void NaveAssistente::comecarPlataformas()
{
	// monta a lista na ordem marcada (mantém o que já foi digitado, se a pessoa voltou)
	std::vector<Escolha> novas;
	for (size_t k = 0; k < ordem.size(); k++) {
		Escolha e;
		for (auto &velha : escolhas) {
			if (velha.def == ordem[k]) {
				e = velha;
				break;
			}
		}
		e.def = ordem[k];
		e.principal = k == 0;
		e.ativa = true;
		if (!e.principal) {
			e.login = false;
		}
		novas.push_back(e);
	}
	escolhas = novas;
	mostrarPlataforma(0);
	irPara(paginas, P_PLATAFORMA);
}

// conectou a conta no OBS? (Configurações > Transmissão > Conectar conta grava o tipo em [Auth])
static bool contaConectada(const PlataformaDef &d)
{
	config_t *c = obs_frontend_get_profile_config();
	const char *tipo = c ? config_get_string(c, "Auth", "Type") : nullptr;
	return tipo && d.servicoObs && strcmp(tipo, d.servicoObs) == 0;
}

// a plataforma principal vai para Configurações > Transmissão do OBS
static void definirServicoPrincipal(const PlataformaDef &d, const std::string &servidor, const std::string &chave)
{
	obs_data_t *s = obs_data_create();
	const char *tipo = "rtmp_custom";
	if (d.servicoObs && servidor.empty()) {
		tipo = "rtmp_common";
		obs_data_set_string(s, "service", d.servicoObs);
		obs_data_set_string(s, "server", strcmp(d.id, "twitch") == 0 ? "auto" : d.servidor);
	} else {
		obs_data_set_string(s, "server", servidor.empty() ? d.servidor : servidor.c_str());
	}
	obs_data_set_string(s, "key", chave.c_str());
	obs_service_t *svc = obs_service_create(tipo, "default_service", s, nullptr);
	if (svc) {
		obs_frontend_set_streaming_service(svc);
		obs_frontend_save_streaming_service();
		obs_service_release(svc);
	}
	obs_data_release(s);
}

void NaveAssistente::mostrarPlataforma(int i)
{
	platAtual = i;
	Escolha &e = escolhas[i];
	const PlataformaDef &d = PLATAFORMAS[e.def];
	limpar(platCorpo);
	campoNome = campoServidor = campoChave = nullptr;
	platEstado = nullptr;
	platLoginEscolhido = e.login;
	completarChave(e);
	platContador->setText(t("Etapa 1 · Plataforma %1 de %2").arg(i + 1).arg(escolhas.size()));
	platTitulo->setText(e.principal ? t("%1 <span style='color:#1fffa9'>· principal</span>").arg(t(d.nome)) : t(d.nome));
	if (e.principal) {
		platCorpo->addWidget(rotulo(t("A plataforma principal fica dentro do OBS (Configurações &gt; Transmissão)."), "aSub"));
	} else {
		platCorpo->addWidget(rotulo(t("Esta recebe a mesma live ao mesmo tempo, pelo NaveCast Studio."), "aSub"));
	}

	// o formulário da chave (e do servidor, quando a plataforma pede)
	auto formChave = new QWidget;
	auto fl = new QVBoxLayout(formChave);
	fl->setContentsMargins(0, 0, 0, 0);
	fl->setSpacing(8);
	auto cartao = new QFrame;
	cartao->setObjectName("aCartao");
	auto cl = new QVBoxLayout(cartao);
	cl->setContentsMargins(18, 14, 18, 14);
	cl->setSpacing(8);
	cl->addWidget(rotulo(t("<b>Onde pegar a chave:</b> ") + t(d.comoChave), "aTexto"));
	if (d.paginaChave && *d.paginaChave) {
		auto abrirPg = botao(t("Abrir a página da chave no navegador ↗"), "aSecundario");
		const char *url = d.paginaChave;
		connect(abrirPg, &QPushButton::clicked, this, [url] { abrirUrl(url); });
		cl->addWidget(abrirPg, 0, Qt::AlignLeft);
	}
	fl->addWidget(cartao);
	if (strcmp(d.id, "rtmp") == 0) {
		campoNome = new QLineEdit(QString::fromStdString(e.nome));
		campoNome->setPlaceholderText(t("Nome da plataforma (ex.: Instagram, LinkedIn…)"));
		fl->addWidget(campoNome);
	}
	if (d.pedeServidor) {
		fl->addWidget(rotulo(strcmp(d.id, "kick") == 0 ? t("<b>URL do stream</b> (servidor)") : t("<b>Servidor</b>"), "aTexto"));
		campoServidor = new QLineEdit(QString::fromStdString(e.servidor.empty() ? d.servidor : e.servidor));
		campoServidor->setPlaceholderText(t("Servidor (rtmp://… ou rtmps://…)"));
		fl->addWidget(campoServidor);
	}
	fl->addWidget(rotulo(strcmp(d.id, "kick") == 0 ? t("<b>Chave do stream</b>") : t("<b>Chave de transmissão</b>"), "aTexto"));
	campoChave = new QLineEdit(QString::fromStdString(e.chave));
	campoChave->setEchoMode(QLineEdit::Password);
	campoChave->setPlaceholderText(t("Cole aqui a chave de transmissão"));
	auto linhaChave = new QHBoxLayout;
	linhaChave->addWidget(campoChave, 1);
	auto ver = botao(t("Mostrar"), "aSecundario");
	auto campo = campoChave;
	connect(ver, &QPushButton::clicked, this, [campo, ver] {
		bool oculto = campo->echoMode() == QLineEdit::Password;
		campo->setEchoMode(oculto ? QLineEdit::Normal : QLineEdit::Password);
		ver->setText(oculto ? t("Ocultar") : t("Mostrar"));
	});
	linhaChave->addWidget(ver);
	fl->addLayout(linhaChave);
	fl->addWidget(rotulo(t("🔒 A chave é como uma senha: não mostre para ninguém. Ela fica só no seu OBS."), "aDica"));

	if (e.principal && d.login) {
		// YouTube ou Twitch como principal: conectar a conta (recomendado) ou colar a chave
		auto opLogin = opcao(t("🔑  <b>Entrar com a conta do %1</b> (recomendado)").arg(t(d.nome)),
				     t("O OBS abre Configurações &gt; Transmissão: clique em <b>Conectar conta</b> e faça o login. Assim dá para mudar "
				       "título e descrição de dentro do OBS."));
		auto opChave = opcao(t("⌨  <b>Colar a chave manualmente</b>"), t("Copie a chave de transmissão no site e cole aqui embaixo."));
		platCorpo->addWidget(opLogin);
		platCorpo->addWidget(opChave);
		platEstado = rotulo("", "aResultado");
		platCorpo->addWidget(platEstado);
		platCorpo->addWidget(formChave);
		auto marcar = [this, opLogin, opChave, formChave](bool login) {
			platLoginEscolhido = login;
			opLogin->setChecked(login);
			opChave->setChecked(!login);
			formChave->setVisible(!login);
		};
		connect(opChave, &QPushButton::clicked, this, [marcar] { marcar(false); });
		const PlataformaDef *dp = &d;
		connect(opLogin, &QPushButton::clicked, this, [this, marcar, dp] {
			marcar(true);
			definirServicoPrincipal(*dp, "", "");
			NaveCastPainel::abrirAjustesTransmissao(); // volta quando a pessoa fecha as configurações
			bool ok = contaConectada(*dp);
			platEstado->setText(ok ? t("✓ Conta do %1 conectada no OBS.").arg(t(dp->nome))
					       : t("Não vimos a conta conectada ainda. Se conectou, clique em Avançar; senão, clique de novo acima."));
			platEstado->setStyleSheet(ok ? "" : "color: #ffcf6b;");
		});
		bool jaConectada = contaConectada(d);
		if (e.login || (jaConectada && e.chave.empty())) {
			marcar(true);
			if (jaConectada) {
				platEstado->setText(t("✓ Conta do %1 conectada no OBS.").arg(t(d.nome)));
			}
		} else {
			marcar(false);
		}
	} else {
		platCorpo->addWidget(formChave);
	}
	platAvancar->setText(i + 1 < (int)escolhas.size() ? t("Avançar") : t("Avançar para a análise"));
}

bool NaveAssistente::guardarPlataforma()
{
	Escolha &e = escolhas[platAtual];
	const PlataformaDef &d = PLATAFORMAS[e.def];
	e.login = e.principal && d.login && platLoginEscolhido;
	if (!e.login) {
		QString chave = campoChave ? campoChave->text().trimmed() : QString();
		QString serv = campoServidor ? campoServidor->text().trimmed() : QString();
		if (campoNome && campoNome->text().trimmed().isEmpty()) {
			campoNome->setFocus();
			campoNome->setPlaceholderText(t("Escreva o nome da plataforma"));
			return false;
		}
		if (campoServidor && !serv.startsWith("rtmp://") && !serv.startsWith("rtmps://")) {
			campoServidor->setFocus();
			campoServidor->selectAll();
			return false;
		}
		if (chave.isEmpty()) {
			campoChave->setFocus();
			campoChave->setPlaceholderText(t("Cole a chave aqui para continuar"));
			return false;
		}
		e.chave = chave.toStdString();
		e.servidor = serv.toStdString();
		if (campoNome) {
			e.nome = campoNome->text().trimmed().toStdString();
		}
	}
	if (e.principal) {
		if (e.login) {
			definirServicoPrincipal(d, "", "");
		} else {
			definirServicoPrincipal(d, d.pedeServidor ? e.servidor : "", e.chave);
		}
		blog(LOG_INFO, "[NaveCast Studio] assistente: plataforma principal %s (%s)", d.id, e.login ? "conta" : "chave");
	}
	return true;
}

int NaveAssistente::plataformasAtivas() const
{
	int n = 0;
	for (auto &e : escolhas) {
		n += e.ativa ? 1 : 0;
	}
	// saídas que a pessoa criou à mão no NaveCast Studio também contam
	n += navecast_contar_saidas(false);
	return std::max(1, n);
}

bool NaveAssistente::temTwitch() const
{
	for (auto &e : escolhas) {
		if (e.ativa && strcmp(PLATAFORMAS[e.def].id, "twitch") == 0) {
			return true;
		}
	}
	return false;
}

// as outras plataformas viram saídas do NaveCast Studio (usam o mesmo codificador da principal)
void NaveAssistente::gravarSaidasExtras()
{
	obs_data_array_t *novas = obs_data_array_create();
	for (auto &e : escolhas) {
		if (e.principal || !e.ativa) {
			continue;
		}
		const PlataformaDef &d = PLATAFORMAS[e.def];
		obs_data_t *s = obs_data_create();
		std::string nome = strcmp(d.id, "rtmp") == 0 && !e.nome.empty() ? e.nome : d.nome;
		obs_data_set_string(s, "name", nome.c_str());
		std::string serv = !e.servidor.empty() ? e.servidor : d.servidor;
		obs_data_set_string(s, "stream_server", serv.c_str());
		std::string chave = e.chave;
		if (chave.empty()) {
			std::string sv, ch;
			if (navecast_ler_saida_assistente(nome.c_str(), sv, ch)) {
				chave = ch;
				if (e.servidor.empty()) {
					serv = sv;
					obs_data_set_string(s, "stream_server", serv.c_str());
				}
			}
		}
		obs_data_set_string(s, "stream_key", chave.c_str());
		obs_data_set_bool(s, "nave_assistente", true);
		obs_data_array_push_back(novas, s);
		obs_data_release(s);
	}
	navecast_trocar_saidas_assistente(novas);
	obs_data_array_release(novas);
}

// ---------------- 4. análise ----------------

QWidget *NaveAssistente::paginaAnalise()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(10);
	auto cima = new QHBoxLayout;
	carregador = new CarregadorNave;
	cima->addWidget(carregador);
	auto txt = new QVBoxLayout;
	txt->addStretch(1);
	analiseTitulo = rotulo(t("Analisando o seu PC…"), "aTitulo");
	txt->addWidget(analiseTitulo);
	analiseDica = rotulo(t("Não feche o OBS. Isso leva cerca de 1 minuto."), "aSub");
	txt->addWidget(analiseDica);
	txt->addStretch(1);
	cima->addSpacing(10);
	cima->addLayout(txt, 1);
	l->addLayout(cima);
	auto cartao = new QFrame;
	cartao->setObjectName("aCartao");
	listaEtapas = new QVBoxLayout(cartao);
	listaEtapas->setContentsMargins(18, 14, 18, 14);
	listaEtapas->setSpacing(7);
	l->addWidget(cartao);
	l->addStretch(1);
	return w;
}

void NaveAssistente::novaEtapa(const QString &texto)
{
	auto linha = new QWidget;
	auto h = new QHBoxLayout(linha);
	h->setContentsMargins(0, 0, 0, 0);
	h->setSpacing(10);
	etapaIcone = rotulo(t("●"), "aResultado", false);
	etapaIcone->setFixedWidth(18);
	h->addWidget(etapaIcone);
	h->addWidget(rotulo(texto, "aEtapa"), 1);
	etapaResultado = rotulo("", "aResultado", false);
	etapaResultado->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
	h->addWidget(etapaResultado);
	listaEtapas->addWidget(linha);
	analiseTitulo->setText(texto);
	auto icone = etapaIcone;
	auto pisca = new QTimer(linha);
	connect(pisca, &QTimer::timeout, icone, [icone] {
		if (icone->text() == t("●") || icone->text() == t("○")) {
			icone->setText(icone->text() == t("●") ? t("○") : t("●"));
		}
	});
	pisca->start(350);
}

void NaveAssistente::fimEtapa(const QString &resultado, bool ok)
{
	if (etapaIcone) {
		etapaIcone->setText(ok ? t("✓") : t("!"));
		etapaIcone->setStyleSheet(ok ? "" : "color: #ffcf6b;");
	}
	if (etapaResultado) {
		etapaResultado->setText(resultado);
		etapaResultado->setStyleSheet(ok ? "" : "color: #ffcf6b;");
	}
}

void NaveAssistente::comecarAnalise(bool somenteInternet)
{
	if (obs_frontend_streaming_active() || obs_frontend_recording_active()) {
		irPara(paginas, P_BOAS);
		return;
	}
	limpar(listaEtapas);
	soInternet = somenteInternet && maxPc >= 0;
	if (!soInternet) {
		info = InfoPC();
		maxPc = -1;
	}
	uploadMbps = 0;
	cancelado = false;
	carregador->setPronto(false);
	analiseDica->setText(soInternet ? t("Medindo de novo, com %1 plataforma(s).").arg(plataformasAtivas())
				       : t("Não feche o OBS. Isso leva cerca de 1 minuto."));
	irPara(paginas, P_ANALISE);
	if (soInternet) {
		escolherCodificador();
		QTimer::singleShot(400, this, [this] { etapaInternet(); });
	} else {
		QTimer::singleShot(400, this, [this] { etapaProcessador(); });
	}
}

// roda "trabalho" fora da interface e chama "depois" na interface (mínimo de "ms" para a animação aparecer)
template<typename F, typename G> static void emSegundoPlano(std::shared_ptr<std::atomic<bool>> vivo, int ms, F trabalho, G depois)
{
	auto inicio = std::chrono::steady_clock::now();
	std::thread([vivo, ms, trabalho, depois, inicio]() mutable {
		trabalho();
		auto passou = std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now() - inicio).count();
		if (passou < ms) {
			std::this_thread::sleep_for(std::chrono::milliseconds(ms - passou));
		}
		if (!vivo->load()) {
			return;
		}
		QMetaObject::invokeMethod(
			qApp,
			[vivo, depois]() mutable {
				if (vivo->load()) {
					depois();
				}
			},
			Qt::QueuedConnection);
	}).detach();
}

void NaveAssistente::etapaProcessador()
{
	novaEtapa(t("Analisando o seu processador…"));
	auto r = std::make_shared<InfoPC>();
	emSegundoPlano(vivo, 1400, [r] { hardware::lerProcessador(*r); },
		       [this, r] {
			       info.processador = r->processador;
			       info.nucleos = r->nucleos;
			       info.threads = r->threads;
			       QString nome = QString::fromStdString(info.processador);
			       if (nome.isEmpty()) {
				       nome = t("Processador");
			       }
			       fimEtapa(t("%1 · %2 núcleos").arg(nome.toHtmlEscaped()).arg(info.nucleos));
			       etapaMemoria();
		       });
}

void NaveAssistente::etapaMemoria()
{
	novaEtapa(t("Analisando a sua memória…"));
	auto r = std::make_shared<InfoPC>();
	emSegundoPlano(vivo, 1200, [r] { hardware::lerMemoria(*r); },
		       [this, r] {
			       info.memoriaTotalMB = r->memoriaTotalMB;
			       info.memoriaLivreMB = r->memoriaLivreMB;
			       fimEtapa(t("%1 (%2 livres)").arg(gb(info.memoriaTotalMB)).arg(gb(info.memoriaLivreMB)),
					info.memoriaTotalMB >= 7 * 1024);
			       etapaPlaca();
		       });
}

// o codificador: a placa de vídeo primeiro (NVIDIA, AMD), depois o gráfico do processador (Intel), senão x264
void NaveAssistente::escolherCodificador()
{
	auto tem = [](const char *id) {
		const char *tipo = nullptr;
		for (size_t i = 0; obs_enum_encoder_types(i, &tipo); i++) {
			if (strcmp(tipo, id) == 0) {
				return true;
			}
		}
		return false;
	};
	if (tem("obs_nvenc_h264_tex")) {
		encoderId = "obs_nvenc_h264_tex";
		encoderSimples = "nvenc";
		encoderNome = "NVIDIA NVENC H.264";
	} else if (tem("h264_texture_amf")) {
		encoderId = "h264_texture_amf";
		encoderSimples = "amd";
		encoderNome = "AMD H.264 (AMF)";
	} else if (tem("obs_qsv11_v2")) {
		encoderId = "obs_qsv11_v2";
		encoderSimples = "qsv";
		encoderNome = "Intel Quick Sync H.264";
	} else {
		encoderId = "obs_x264";
		encoderSimples = "x264";
		encoderNome = "x264 (processador)";
	}
}

void NaveAssistente::etapaPlaca()
{
	auto r = std::make_shared<InfoPC>();
	novaEtapa(t("Inspecionando a sua placa de vídeo…"));
	emSegundoPlano(vivo, 1400, [r] { hardware::lerPlacas(*r); },
		       [this, r] {
			       info.placas = r->placas;
			       escolherCodificador();
			       if (info.placas.empty()) {
				       fimEtapa(t("não encontrada"), false);
			       } else {
				       auto &p = info.placas.front();
				       QString mem = p.memoriaMB >= 512 ? t(" · %1").arg(gb(p.memoriaMB)) : t(" · integrada");
				       fimEtapa(QString::fromStdString(p.nome).toHtmlEscaped() + mem);
			       }
			       novaEtapa(t("Escolhendo o codificador de vídeo…"));
			       QTimer::singleShot(700, this, [this] {
				       bool hw = encoderSimples != "x264";
				       fimEtapa(t(encoderNome.c_str()) + (hw ? t(" (placa de vídeo)") : QString()), hw);
				       etapaProgramas();
			       });
		       });
}

void NaveAssistente::etapaProgramas()
{
	novaEtapa(t("Verificando a performance do PC agora…"));
	auto r = std::make_shared<InfoPC>();
	int threads = info.threads;
	emSegundoPlano(vivo, 1800,
		       [r, threads] {
			       r->threads = threads;
			       hardware::medirProgramas(*r, 1600);
		       },
		       [this, r] {
			       info.usoCpu = r->usoCpu;
			       info.usoGpu = r->usoGpu;
			       info.pesados = r->pesados;
			       if (r->memoriaLivreMB) {
				       info.memoriaLivreMB = r->memoriaLivreMB;
			       }
			       bool ocupado = info.usoCpu > 60 || info.usoGpu > 60 ||
					      (info.memoriaTotalMB && info.memoriaLivreMB * 100 / info.memoriaTotalMB < 15);
			       fimEtapa(t("processador %1% · placa %2% em uso").arg((int)std::round(info.usoCpu)).arg((int)std::round(info.usoGpu)),
					!ocupado);
			       etapaGravacao();
		       });
}

// ---------------- teste de gravação (o que o PC aguenta) ----------------
// Como o assistente do próprio OBS: muda a resolução, desenha um chuvisco (difícil de comprimir) por cima
// da cena e grava para lugar nenhum ("null_output") por alguns segundos; se perder quadros, não aguenta.

void NaveAssistente::desenharChuvisco(void *param, uint32_t cx, uint32_t cy)
{
	auto eu = static_cast<NaveAssistente *>(param);
	if (eu->chuvisco.empty()) {
		return;
	}
	gs_texture_t *tex = eu->chuvisco[eu->quadroChuvisco++ % eu->chuvisco.size()];
	gs_effect_t *ef = obs_get_base_effect(OBS_EFFECT_DEFAULT);
	gs_effect_set_texture(gs_effect_get_param_by_name(ef, "image"), tex);
	while (gs_effect_loop(ef, "Draw")) {
		gs_draw_sprite(tex, 0, cx, cy);
	}
}

void NaveAssistente::etapaGravacao()
{
	novaEtapa(t("Testando a gravação no seu PC…"));
	analiseDica->setText(t("A tela do OBS mostra um chuvisco durante o teste: é normal."));
	testando = true;
	testeIndice = 0;
	linhasTeste.clear();
	const uint32_t L = 1920, A = 1080;
	std::vector<uint8_t> px((size_t)L * A * 4);
	std::mt19937 rnd(12345);
	obs_enter_graphics();
	for (int i = 0; i < 4; i++) {
		uint32_t *p32 = reinterpret_cast<uint32_t *>(px.data());
		for (size_t k = 0; k < (size_t)L * A; k++) {
			p32[k] = rnd() | 0xFF000000u;
		}
		const uint8_t *dados = px.data();
		gs_texture_t *tex = gs_texture_create(L, A, GS_RGBA, 1, &dados, 0);
		if (tex) {
			chuvisco.push_back(tex);
		}
	}
	obs_leave_graphics();
	obs_add_main_render_callback(desenharChuvisco, this);
	QTimer::singleShot(300, this, [this] { testarQualidade(); });
}

void NaveAssistente::testarQualidade()
{
	if (cancelado) {
		return;
	}
	const Qualidade &q = QUALIDADES[testeIndice];
	auto linha = rotulo(t("      %1 …").arg(t(q.nome)), "aEtapaFeita");
	listaEtapas->addWidget(linha);
	linhasTeste.push_back(linha);
	analiseTitulo->setText(t("Testando a gravação em %1…").arg(t(q.nome)));

	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi)) {
		maxPc = N_QUALIDADES - 1;
		encerrarTeste(true);
		testando = false;
		etapaInternet();
		return;
	}
	ovi.base_width = ovi.output_width = q.cx;
	ovi.base_height = ovi.output_height = q.cy;
	ovi.fps_num = q.fps;
	ovi.fps_den = 1;
	int r = obs_reset_video(&ovi);
	if (r != OBS_VIDEO_SUCCESS) {
		blog(LOG_WARNING, "[NaveCast Studio] assistente: não deu para mudar o vídeo para o teste (%d)", r);
		linha->setText(t("      %1 — não deu para testar").arg(t(q.nome)));
		maxPc = N_QUALIDADES - 1;
		encerrarTeste(true);
		testando = false;
		fimEtapa(t("não deu para testar"), false);
		etapaInternet();
		return;
	}
	obs_data_t *vs = obs_data_create();
	obs_data_set_string(vs, "rate_control", "CBR");
	obs_data_set_int(vs, "bitrate", q.kbps);
	if (encoderSimples == "x264") {
		obs_data_set_string(vs, "preset", "veryfast");
	}
	videoTeste = obs_video_encoder_create(encoderId.c_str(), "nave-assistente-video", vs, nullptr);
	obs_data_release(vs);
	obs_data_t *as = obs_data_create();
	obs_data_set_int(as, "bitrate", AUDIO_KBPS);
	audioTeste = obs_audio_encoder_create("ffmpeg_aac", "nave-assistente-audio", as, 0, nullptr);
	obs_data_release(as);
	saidaTeste = obs_output_create("null_output", "nave-assistente-teste", nullptr, nullptr);
	bool comecou = false;
	if (videoTeste && audioTeste && saidaTeste) {
		obs_encoder_set_video(videoTeste, obs_get_video());
		obs_encoder_set_audio(audioTeste, obs_get_audio());
		obs_output_set_video_encoder(saidaTeste, videoTeste);
		obs_output_set_audio_encoder(saidaTeste, audioTeste, 0);
		comecou = obs_output_start(saidaTeste);
	}
	if (!comecou) {
		blog(LOG_WARNING, "[NaveCast Studio] assistente: o codificador %s não abriu no teste", encoderId.c_str());
		encerrarTeste(false);
		if (encoderSimples != "x264") {
			// o codificador da placa não abriu: segue com o processador (x264)
			encoderId = "obs_x264";
			encoderSimples = "x264";
			encoderNome = "x264 (processador)";
			linha->deleteLater();
			linhasTeste.pop_back();
			QTimer::singleShot(300, this, [this] { testarQualidade(); });
			return;
		}
		linha->setText(t("      %1 — não deu para testar").arg(t(q.nome)));
		maxPc = N_QUALIDADES - 1;
		encerrarTeste(true);
		testando = false;
		fimEtapa(t("não deu para testar"), false);
		etapaInternet();
		return;
	}
	QTimer::singleShot(1500, this, [this] {
		if (cancelado) {
			return;
		}
		pulados0 = video_output_get_skipped_frames(obs_get_video());
		atrasados0 = obs_get_lagged_frames();
		QTimer::singleShot(4000, this, [this] { medirQualidade(); });
	});
}

void NaveAssistente::medirQualidade()
{
	if (cancelado) {
		return;
	}
	const Qualidade &q = QUALIDADES[testeIndice];
	uint64_t pulados = video_output_get_skipped_frames(obs_get_video()) - pulados0;
	uint32_t atrasados = obs_get_lagged_frames() - atrasados0;
	double total = q.fps * 4.0;
	double perdidos = (double)pulados + (double)atrasados;
	bool passou = perdidos <= total * 0.03;
	blog(LOG_INFO, "[NaveCast Studio] assistente: teste %s com %s: %.0f de %.0f quadros perdidos -> %s", q.nome, encoderId.c_str(),
	     perdidos, total, passou ? "aguenta" : "não aguenta");
	QLabel *linha = linhasTeste.back();
	linha->setText(passou ? t("      ✓ %1 — aguenta").arg(t(q.nome)) : t("      ✗ %1 — perdeu quadros").arg(t(q.nome)));
	linha->setStyleSheet(passou ? "color: #1fffa9;" : "color: #ffcf6b;");
	encerrarTeste(false);
	if (passou || testeIndice == N_QUALIDADES - 1) {
		maxPc = testeIndice;
		encerrarTeste(true);
		fimEtapa(passou ? t("aguenta até %1").arg(t(QUALIDADES[maxPc].nome)) : t("no limite: %1").arg(t(QUALIDADES[maxPc].nome)), passou);
		testando = false;
		analiseDica->setText(t("Não feche o OBS. Falta pouco."));
		QTimer::singleShot(500, this, [this] { etapaInternet(); });
		return;
	}
	testeIndice++;
	QTimer::singleShot(400, this, [this] { testarQualidade(); });
}

void NaveAssistente::encerrarTeste(bool restaurarVideo)
{
	if (saidaTeste) {
		obs_output_force_stop(saidaTeste);
		obs_output_release(saidaTeste);
		saidaTeste = nullptr;
	}
	if (videoTeste) {
		obs_encoder_release(videoTeste);
		videoTeste = nullptr;
	}
	if (audioTeste) {
		obs_encoder_release(audioTeste);
		audioTeste = nullptr;
	}
	if (restaurarVideo) {
		if (!chuvisco.empty()) {
			obs_remove_main_render_callback(desenharChuvisco, this);
			obs_enter_graphics();
			for (auto tex : chuvisco) {
				gs_texture_destroy(tex);
			}
			obs_leave_graphics();
			chuvisco.clear();
		}
		obs_frontend_reset_video(); // volta para o que está nas configurações do OBS
	}
}

// ---------------- internet (upload) ----------------
// Três conexões ao mesmo tempo mandam pacotes de dados aleatórios para o servidor da Nave (que só lê e
// descarta), um atrás do outro, por ~8 s; os pacotes crescem (512 KB, 1 MB, 2 MB… até 8 MB; no máximo ~60 MB no total) para a
// internet rápida não ficar esperando. Só conta o que o servidor CONFIRMOU ter recebido, e o primeiro
// segundo fica de fora (o começo de toda conexão é mais lento).

struct Pacote {
	const std::vector<char> *bloco = nullptr;
	size_t pos = 0;
	long long enviado = 0;
	long long tamanho = 0;
	std::chrono::steady_clock::time_point fim;
};

static size_t lerBloco(char *destino, size_t tam, size_t n, void *dados)
{
	auto s = static_cast<Pacote *>(dados);
	long long falta = s->tamanho - s->enviado;
	if (falta <= 0) {
		return 0;
	}
	size_t dar = (size_t)std::min<long long>((long long)(tam * n), falta);
	size_t feito = 0;
	while (feito < dar) {
		size_t parte = std::min(dar - feito, s->bloco->size() - s->pos);
		memcpy(destino + feito, s->bloco->data() + s->pos, parte);
		s->pos = (s->pos + parte) % s->bloco->size();
		feito += parte;
	}
	s->enviado += (long long)dar;
	return dar;
}

static int progresso(void *dados, curl_off_t, curl_off_t, curl_off_t, curl_off_t)
{
	auto s = static_cast<Pacote *>(dados);
	return std::chrono::steady_clock::now() > s->fim ? 1 : 0; // passou do tempo: para
}

static size_t descartar(char *, size_t s, size_t n, void *)
{
	return s * n;
}

struct Entrega {
	double inicio; // segundos desde o começo do teste
	double fim;
	long long bytes;
};

static double medirUpload(const std::string &url)
{
	const int CONEXOES = 3;
	std::vector<char> bloco(1024 * 1024);
	std::mt19937 rnd((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
	for (auto &c : bloco) {
		c = (char)(rnd() & 0xFF);
	}
	auto t0 = std::chrono::steady_clock::now();
	auto fim = t0 + std::chrono::milliseconds(8500);
	std::mutex trava;
	std::vector<Entrega> entregas;
	// no máximo ~60 MB no teste todo (internet muito rápida termina antes dos 8 s: já basta para decidir)
	std::atomic<long long> total{0};
	const long long LIMITE_TOTAL = 60LL * 1024 * 1024;
	std::vector<std::thread> fios;
	for (int i = 0; i < CONEXOES; i++) {
		fios.emplace_back([&, i] {
			CURL *c = curl_easy_init();
			if (!c) {
				return;
			}
			struct curl_slist *cab = nullptr;
			cab = curl_slist_append(cab, "Content-Type: application/octet-stream");
			cab = curl_slist_append(cab, "User-Agent: NaveCast-Studio/" PROJECT_VERSION);
			cab = curl_slist_append(cab, "Expect:");
			Pacote pac;
			pac.bloco = &bloco;
			pac.pos = (size_t)i * 333333 % bloco.size();
			pac.fim = fim;
			long long tamanho = 512 * 1024;
			while (std::chrono::steady_clock::now() < fim && total.load() < LIMITE_TOTAL) {
				total += tamanho;
				pac.enviado = 0;
				pac.tamanho = tamanho;
				curl_easy_setopt(c, CURLOPT_URL, url.c_str());
				curl_easy_setopt(c, CURLOPT_HTTPHEADER, cab);
				curl_easy_setopt(c, CURLOPT_POST, 1L);
				curl_easy_setopt(c, CURLOPT_READFUNCTION, lerBloco);
				curl_easy_setopt(c, CURLOPT_READDATA, &pac);
				curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)tamanho);
				curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, descartar);
				curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
				curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progresso);
				curl_easy_setopt(c, CURLOPT_XFERINFODATA, &pac);
				curl_easy_setopt(c, CURLOPT_TIMEOUT, 12L);
#if defined(_WIN32) && defined(CURLSSLOPT_REVOKE_BEST_EFFORT)
				curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_REVOKE_BEST_EFFORT);
#elif defined(_WIN32)
				curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NO_REVOKE);
#endif
				double ini = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
				CURLcode r = curl_easy_perform(c);
				long status = 0;
				curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
				double fimP = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
				if (r != CURLE_OK || status != 200) {
					break; // tempo esgotado, servidor recusou (429) ou sem internet
				}
				{
					std::lock_guard<std::mutex> g(trava);
					entregas.push_back({ini, fimP, tamanho});
				}
				if (fimP - ini < 1.2 && tamanho < 8LL * 1024 * 1024) {
					tamanho *= 2; // rápido: pacote maior
				}
			}
			curl_slist_free_all(cab);
			curl_easy_cleanup(c);
		});
	}
	for (auto &f : fios) {
		f.join();
	}
	if (entregas.empty()) {
		return 0;
	}
	// a partir de 1 s (ou de tudo, se a internet é tão lenta que nada começou depois de 1 s)
	double desde = 1.0;
	long long bytes = 0;
	double ultimo = 0;
	for (auto &e : entregas) {
		if (e.inicio >= desde) {
			bytes += e.bytes;
			ultimo = std::max(ultimo, e.fim);
		}
	}
	if (!bytes || ultimo - desde < 0.3) {
		desde = 0;
		bytes = 0;
		for (auto &e : entregas) {
			bytes += e.bytes;
			ultimo = std::max(ultimo, e.fim);
		}
	}
	double segundos = ultimo - desde;
	if (segundos <= 0.05) {
		return 0;
	}
	blog(LOG_INFO, "[NaveCast Studio] assistente: internet: %lld bytes em %.2f s (%d pacotes)", bytes, segundos, (int)entregas.size());
	return (double)bytes * 8.0 / segundos / 1e6;
}

void NaveAssistente::etapaInternet()
{
	novaEtapa(t("Medindo a velocidade da sua internet (envio)…"));
	analiseTitulo->setText(t("Medindo a sua internet…"));
	auto r = std::make_shared<double>(0);
	std::string url = servidorNave() + "/api/obs/velocidade";
	emSegundoPlano(vivo, 2000, [r, url] { *r = medirUpload(url); },
		       [this, r] {
			       uploadMbps = *r;
			       if (uploadMbps <= 0.05) {
				       fimEtapa(t("não deu para medir"), false);
			       } else {
				       fimEtapa(t("upload de %1 Mbps").arg(mbps(uploadMbps)), uploadMbps >= 6);
			       }
			       decidir();
		       });
}

// ---------------- decisão ----------------
// Cada plataforma recebe a live inteira (vídeo + áudio), então a internet precisa aguentar N vezes o bitrate.
// Folga: a live usa no máximo 70% do upload, como o próprio OBS.

void NaveAssistente::decidir()
{
	int n = plataformasAtivas();
	double util = uploadMbps * 0.7 * 1000; // kbps que dá para usar
	bool medido = uploadMbps > 0.05;
	int maxNet = -1;
	for (int i = 0; i < N_QUALIDADES; i++) {
		if (!medido || n * (QUALIDADES[i].kbps + AUDIO_KBPS) <= util) {
			maxNet = medido ? i : 1; // sem medida: não arrisca o máximo
			break;
		}
	}
	if (maxPc < 0) {
		maxPc = N_QUALIDADES - 1;
	}
	int teto = temTwitch() ? 1 : 0; // a Twitch aceita até 6000 kbps (1080p 30 fps)
	bool netFraca = maxNet < 0;
	int limiteNet = netFraca ? N_QUALIDADES - 1 : maxNet;
	escolhida = std::max({maxPc, limiteNet, teto});
	kbpsFinal = QUALIDADES[escolhida].kbps;
	if (netFraca) {
		kbpsFinal = std::max(1500, (int)(util / n) - AUDIO_KBPS) / 100 * 100;
	}
	const Qualidade &q = QUALIDADES[escolhida];
	// quantas plataformas cabem nesta qualidade
	int cabem = medido ? std::max(1, (int)(util / (q.kbps + AUDIO_KBPS))) : n;
	QString plats = n == 1 ? t("1 plataforma") : t("%1 plataformas").arg(n);
	QString texto;
	bool pcLimitou = maxPc > 0 && maxPc >= limiteNet && maxPc >= teto;
	bool netLimitou = (limiteNet > 0 && limiteNet >= maxPc && limiteNet >= teto) || netFraca;
	if (escolhida == 0) {
		texto = t("Seu PC tem potência e a sua internet tem folga para %1: configuramos a <b>qualidade máxima</b>.").arg(plats);
	} else if (pcLimitou && netLimitou) {
		texto = t("O PC e a internet (upload de %1 Mbps, para %2) estão no limite. Configuramos <b>%3</b> para a live não travar.")
				.arg(mbps(uploadMbps))
				.arg(plats)
				.arg(t(q.nome));
	} else if (pcLimitou) {
		texto = t("Sua internet aguentaria mais, mas o PC não tem potência para gravar acima de <b>%1</b> sem perder quadros.")
				.arg(t(q.nome));
	} else if (!medido) {
		texto = t("Não deu para medir a sua internet agora, então configuramos <b>%1</b> por segurança (o seu PC aguenta %2). "
			  "Clique em <b>Testar novamente</b> para medir de novo.")
				.arg(t(q.nome))
				.arg(t(QUALIDADES[maxPc].nome));
	} else if (netLimitou) {
		texto = t("Seu PC aguenta %1, mas a sua internet (upload de %2 Mbps) comporta com folga <b>%3</b> transmitindo para %4.")
				.arg(t(QUALIDADES[maxPc].nome))
				.arg(mbps(uploadMbps))
				.arg(t(q.nome))
				.arg(plats);
	} else {
		texto = t("A Twitch aceita até 6000 kbps, então configuramos <b>%1</b>. Para 1080p 60 fps, desmarque a Twitch abaixo e "
			  "clique em <b>Testar novamente</b>.")
				.arg(t(q.nome));
	}
	bool soTwitch = !(escolhida == 0 || (pcLimitou && netLimitou) || pcLimitou || !medido || netLimitou);
	if (medido && !netFraca) {
		if (cabem >= n + 3) {
			texto += t("<br>Sua internet tem folga de sobra para transmitir em todas elas ao mesmo tempo.");
		} else {
			texto += t("<br>Com a sua internet, indicamos live em <b>até %1 %2</b> ao mesmo tempo nesta qualidade.")
					 .arg(cabem)
					 .arg(cabem == 1 ? t("plataforma") : t("plataformas"));
		}
	}
	if (netFraca) {
		int sugestao = std::max(1, (int)(util / (QUALIDADES[N_QUALIDADES - 1].kbps + AUDIO_KBPS)));
		texto += t("<br><br>⚠ A internet está fraca para %1: o vídeo vai a %2 kbps. Recomendamos <b>no máximo %3</b>. "
			   "Desmarque alguma plataforma abaixo e clique em <b>Testar novamente</b>.")
				 .arg(plats)
				 .arg(kbpsFinal)
				 .arg(sugestao == 1 ? t("1 plataforma") : t("%1 plataformas").arg(sugestao));
	} else if (escolhida > 0 && n > 1 && medido && !soTwitch) {
		texto += t("<br>Quer mais qualidade? Desmarque alguma plataforma abaixo e clique em <b>Testar novamente</b>.");
	}
	resumoQualidade->setText(t("%1 · %2 kbps").arg(t(q.nome)).arg(kbpsFinal));
	resumoTexto->setText(texto);

	QString placa = info.placas.empty() ? t("não encontrada") : QString::fromStdString(info.placas.front().nome).toHtmlEscaped();
	if (!soInternet || !info.processador.empty()) {
		resumoPc->setText(
			t("<b>Processador:</b> %1<br><b>Memória:</b> %2<br><b>Placa de vídeo:</b> %3<br><b>Codificador:</b> %4 · CBR · áudio %5 kbps<br><b>Internet:</b> %6")
				.arg(QString::fromStdString(info.processador).toHtmlEscaped())
				.arg(gb(info.memoriaTotalMB))
				.arg(placa)
				.arg(t(encoderNome.c_str()))
				.arg(AUDIO_KBPS)
				.arg(uploadMbps > 0.05 ? t("upload de %1 Mbps").arg(mbps(uploadMbps)) : t("não medida")));
	} else {
		resumoPc->setText(t("<b>Codificador:</b> %1 · CBR · áudio %2 kbps<br><b>Internet:</b> %3")
					  .arg(t(encoderNome.c_str()))
					  .arg(AUDIO_KBPS)
					  .arg(uploadMbps > 0.05 ? t("upload de %1 Mbps").arg(mbps(uploadMbps)) : t("não medida")));
	}
	QStringList nomes;
	for (auto &p : info.pesados) {
		QStringList oque;
		if (p.cpu >= 8) {
			oque << t("%1% do processador").arg((int)std::round(p.cpu));
		}
		if (p.gpu >= 10) {
			oque << t("%1% da placa de vídeo").arg((int)std::round(p.gpu));
		}
		if (p.memoriaMB >= 1000) {
			oque << gb((unsigned long long)p.memoriaMB) + t(" de memória");
		}
		if (!oque.isEmpty()) {
			nomes << t("<b>%1</b> (%2)").arg(QString::fromStdString(p.nome).toHtmlEscaped()).arg(oque.join(", "));
		}
		if (nomes.size() >= 4) {
			break;
		}
	}
	bool ocupado = info.usoCpu > 60 || info.usoGpu > 60;
	if (soInternet && info.processador.empty()) {
		resumoPesados->setVisible(false);
	} else if (!nomes.isEmpty()) {
		resumoPesados->setText(t("⚠ %1 Antes da live, feche o que não for usar: %2.")
					       .arg(ocupado ? t("O PC está bem ocupado agora.") : t("Programas pesando agora:"))
					       .arg(nomes.join(", ")));
		resumoPesados->setStyleSheet("");
		resumoPesados->setVisible(true);
	} else {
		resumoPesados->setText(t("✓ Nenhum programa pesando no PC agora."));
		resumoPesados->setStyleSheet("color: #1fffa9;");
		resumoPesados->setVisible(true);
	}
	montarAtivas();
	salvar(false);
	carregador->setPronto(true);
	analiseTitulo->setText(t("Análise concluída!"));
	QTimer::singleShot(900, this, [this] { irPara(paginas, P_RESULTADO); });
}

// ---------------- 5. resultado ----------------

QWidget *NaveAssistente::paginaResultado()
{
	auto w = new QWidget;
	auto fora = new QVBoxLayout(w);
	fora->setContentsMargins(0, 0, 0, 0);
	auto rolagem = new QScrollArea;
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	auto dentro = new QWidget;
	auto l = new QVBoxLayout(dentro);
	l->setContentsMargins(0, 0, 8, 0);
	l->setSpacing(12);
	l->addWidget(rotulo(t("Etapa 2 · Qualidade"), "aSelo", false), 0, Qt::AlignLeft);
	l->addWidget(rotulo(t("A qualidade ideal para você"), "aTitulo"));
	auto destaque = new QFrame;
	destaque->setObjectName("aCartaoDestaque");
	auto dl = new QVBoxLayout(destaque);
	dl->setContentsMargins(20, 16, 20, 16);
	resumoQualidade = rotulo("", "aQualidade");
	dl->addWidget(resumoQualidade);
	resumoTexto = rotulo("", "aTexto");
	dl->addWidget(resumoTexto);
	l->addWidget(destaque);
	// as plataformas da live (dá para desmarcar e testar de novo)
	auto cartaoP = new QFrame;
	cartaoP->setObjectName("aCartao");
	auto pl = new QVBoxLayout(cartaoP);
	pl->setContentsMargins(18, 12, 18, 12);
	resumoPlataformas = rotulo(t("<b>Plataformas desta live</b>"), "aTexto");
	pl->addWidget(resumoPlataformas);
	listaAtivas = new QVBoxLayout;
	listaAtivas->setSpacing(4);
	pl->addLayout(listaAtivas);
	botaoTestarDeNovo = botao(t("Testar novamente"), "aSecundario");
	botaoTestarDeNovo->setEnabled(false);
	pl->addWidget(botaoTestarDeNovo, 0, Qt::AlignLeft);
	l->addWidget(cartaoP);
	auto cartao = new QFrame;
	cartao->setObjectName("aCartao");
	auto cl = new QVBoxLayout(cartao);
	cl->setContentsMargins(18, 14, 18, 14);
	resumoPc = rotulo("", "aTexto");
	cl->addWidget(resumoPc);
	resumoPesados = rotulo("", "aAlerta");
	cl->addWidget(resumoPesados);
	l->addWidget(cartao);
	l->addStretch(1);
	rolagem->setWidget(dentro);
	fora->addWidget(rolagem, 1);
	auto linha = new QHBoxLayout;
	auto refazer = botao(t("Analisar tudo de novo"), "aLink");
	auto confirmar = botao(t("Confirmar e aplicar"), "aPrincipal");
	linha->addWidget(refazer);
	linha->addStretch(1);
	linha->addWidget(confirmar);
	fora->addLayout(linha);
	connect(refazer, &QPushButton::clicked, this, [this] { comecarAnalise(false); });
	connect(botaoTestarDeNovo, &QPushButton::clicked, this, [this] {
		gravarSaidasExtras();
		comecarAnalise(true);
	});
	connect(confirmar, &QPushButton::clicked, this, [this] {
		gravarSaidasExtras();
		aplicar();
		depoisDoResultado();
	});
	return w;
}

void NaveAssistente::montarAtivas()
{
	limpar(listaAtivas);
	botaoTestarDeNovo->setEnabled(false);
	if (escolhas.empty()) {
		resumoPlataformas->setText(t("<b>Plataformas:</b> nenhuma escolhida agora (dá para configurar depois pelo botão "
					     "<b>Plataformas</b> no painel NaveCast Studio)."));
		botaoTestarDeNovo->setVisible(false);
		int extras = navecast_contar_saidas(false);
		if (extras) {
			resumoPlataformas->setText(resumoPlataformas->text() +
						   t("<br>Contamos também %1 saída(s) que já estavam no NaveCast Studio.").arg(extras));
		}
		return;
	}
	resumoPlataformas->setText(t("<b>Plataformas desta live</b> (desmarque para tirar e melhorar a qualidade):"));
	botaoTestarDeNovo->setVisible(true);
	botaoTestarDeNovo->setEnabled(uploadMbps <= 0.05);
	for (size_t i = 0; i < escolhas.size(); i++) {
		Escolha &e = escolhas[i];
		const PlataformaDef &d = PLATAFORMAS[e.def];
		QString nome = strcmp(d.id, "rtmp") == 0 && !e.nome.empty() ? QString::fromStdString(e.nome) : t(d.nome);
		auto b = botao(e.principal ? t("✓  %1 · principal").arg(nome) : (e.ativa ? t("✓  %1") : t("○  %1")).arg(nome), "aOpcao");
		b->setCheckable(true);
		b->setChecked(e.ativa);
		b->setEnabled(!e.principal);
		b->setMinimumHeight(38);
		if (e.principal) {
			b->setToolTip(t("A principal fica sempre (para trocar, use o botão Plataformas no painel)."));
		}
		connect(b, &QPushButton::clicked, this, [this, i, b, nome](bool marcado) {
			escolhas[i].ativa = marcado;
			b->setText((marcado ? t("✓  %1") : t("○  %1")).arg(nome));
			botaoTestarDeNovo->setEnabled(true);
		});
		listaAtivas->addWidget(b);
	}
	int extras = navecast_contar_saidas(false);
	if (extras) {
		listaAtivas->addWidget(rotulo(t("+ %1 saída(s) que você criou no NaveCast Studio (também contam).").arg(extras), "aDica"));
	}
}

// ---------------- aplicar no OBS ----------------

void NaveAssistente::aplicar()
{
	config_t *c = obs_frontend_get_profile_config();
	if (!c) {
		return;
	}
	const Qualidade &q = QUALIDADES[escolhida];
	config_set_string(c, "Output", "Mode", "Simple");
	config_set_string(c, "SimpleOutput", "StreamEncoder", encoderSimples.c_str());
	config_set_string(c, "SimpleOutput", "RecEncoder", encoderSimples.c_str());
	config_set_int(c, "SimpleOutput", "VBitrate", kbpsFinal);
	config_set_int(c, "SimpleOutput", "ABitrate", AUDIO_KBPS);
	config_set_string(c, "SimpleOutput", "RecQuality", "Stream");
	config_set_string(c, "SimpleOutput", "RecFormat2", "hybrid_mp4");
	config_remove_value(c, "SimpleOutput", "UseAdvanced");
	// a tela base: na primeira abertura do OBS (ainda sem cenas), 1920x1080; senão fica a da pessoa
	if (primeiraAberturaObs) {
		config_set_uint(c, "Video", "BaseCX", 1920);
		config_set_uint(c, "Video", "BaseCY", 1080);
	}
	uint64_t bx = config_get_uint(c, "Video", "BaseCX");
	uint64_t by = config_get_uint(c, "Video", "BaseCY");
	uint32_t ox = (uint32_t)q.cx;
	uint32_t oy = (uint32_t)q.cy;
	if (bx && by && bx * 9 != by * 16) {
		oy = (uint32_t)((double)ox * (double)by / (double)bx) & ~1u; // tela fora do 16:9: mantém a proporção
	}
	if (bx && bx < ox) {
		ox = (uint32_t)bx;
		oy = (uint32_t)by;
	}
	config_set_uint(c, "Video", "OutputCX", ox);
	config_set_uint(c, "Video", "OutputCY", oy);
	config_set_uint(c, "Video", "FPSType", 0);
	config_set_string(c, "Video", "FPSCommon", q.fps == 60 ? "60" : "30");
	config_save_safe(c, "tmp", nullptr);
	obs_frontend_reset_video();
	reiniciarSaidas();
	salvar(true);
	// o perfil foi recarregado: a configuração antiga não vale mais (pega a nova)
	c = obs_frontend_get_profile_config();
	const char *pasta = c ? config_get_string(c, "SimpleOutput", "FilePath") : nullptr;
	pastaEscolhida = QDir::toNativeSeparators(QString::fromUtf8(pasta ? pasta : ""));
	pastaRotulo->setText(pastaEscolhida.isEmpty() ? t("Nenhuma pasta escolhida") : t("📁 <b>%1</b>").arg(pastaEscolhida.toHtmlEscaped()));
	blog(LOG_INFO, "[NaveCast Studio] assistente aplicou: %s, %d kbps, %s (%ux%u), %d plataforma(s)", q.nome, kbpsFinal,
	     encoderSimples.c_str(), ox, oy, plataformasAtivas());
}

// O OBS só relê o codificador ao recriar as saídas. Pela API dos plugins, isso acontece ao trocar de
// perfil: duplicamos o perfil atual (já com as configurações novas), voltamos para ele (o OBS recarrega
// tudo) e apagamos a cópia.
void NaveAssistente::reiniciarSaidas()
{
	if (obs_frontend_streaming_active() || obs_frontend_recording_active() || obs_frontend_replay_buffer_active() ||
	    obs_frontend_virtualcam_active()) {
		return;
	}
	char *atual = obs_frontend_get_current_profile();
	if (!atual) {
		return;
	}
	std::string original = atual;
	bfree(atual);
	std::string copia = "NaveCast (temporario)";
	obs_frontend_duplicate_profile(copia.c_str());
	char *agora = obs_frontend_get_current_profile();
	bool trocou = agora && copia == agora;
	bfree(agora);
	if (trocou) {
		obs_frontend_set_current_profile(original.c_str());
		obs_frontend_delete_profile(copia.c_str());
		navecast_esquecer_perfil(copia.c_str());
		blog(LOG_INFO, "[NaveCast Studio] assistente: saídas do OBS recarregadas com o codificador novo");
	} else {
		blog(LOG_WARNING, "[NaveCast Studio] assistente: não deu para recarregar as saídas (vale ao reiniciar o OBS)");
	}
}

void NaveAssistente::depoisDoResultado()
{
	if (modo == Plataformas) {
		montarOrientacoes();
		irPara(paginas, P_ORIENTACOES);
	} else {
		irPara(paginas, P_GRAVACAO);
	}
}

// ---------------- 6. pasta das gravações ----------------

QWidget *NaveAssistente::paginaGravacao()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(12);
	l->addWidget(rotulo(t("Configurações aplicadas ✓"), "aSelo", false), 0, Qt::AlignLeft);
	l->addWidget(rotulo(t("Onde salvar as gravações?"), "aTitulo"));
	l->addWidget(rotulo(t("Escolha a pasta onde o OBS vai guardar os vídeos quando você clicar em <b>Iniciar gravação</b>. "
			       "É <b>opcional</b>: gravar não é obrigatório, e dá para mudar depois em Configurações &gt; Saída."),
			     "aSub"));
	auto cartao = new QFrame;
	cartao->setObjectName("aCartao");
	auto cl = new QHBoxLayout(cartao);
	cl->setContentsMargins(18, 14, 18, 14);
	pastaRotulo = rotulo("", "aTexto");
	cl->addWidget(pastaRotulo, 1);
	auto trocar = botao(t("Escolher pasta…"), "aSecundario");
	cl->addWidget(trocar);
	l->addWidget(cartao);
	l->addWidget(rotulo(t("As gravações saem na mesma qualidade da live, em MP4 (protegido contra queda de energia)."), "aDica"));
	l->addStretch(1);
	auto linha = new QHBoxLayout;
	auto pular = botao(t("Pular"), "aSecundario");
	auto continuar = botao(t("Continuar"), "aPrincipal");
	linha->addWidget(pular);
	linha->addStretch(1);
	linha->addWidget(continuar);
	l->addLayout(linha);
	connect(trocar, &QPushButton::clicked, this, [this] {
		QString atual = pastaEscolhida.isEmpty() ? QStandardPaths::writableLocation(QStandardPaths::MoviesLocation) : pastaEscolhida;
		QString p = QFileDialog::getExistingDirectory(this, t("Pasta das gravações"), atual);
		if (!p.isEmpty()) {
			pastaEscolhida = QDir::toNativeSeparators(p);
			pastaRotulo->setText(t("📁 <b>%1</b>").arg(pastaEscolhida.toHtmlEscaped()));
		}
	});
	auto seguir = [this](bool salvarPasta) {
		if (salvarPasta && !pastaEscolhida.isEmpty()) {
			config_t *c = obs_frontend_get_profile_config();
			QByteArray p = QDir::fromNativeSeparators(pastaEscolhida).toUtf8();
			config_set_string(c, "SimpleOutput", "FilePath", p.constData());
			config_set_string(c, "AdvOut", "RecFilePath", p.constData());
			config_save_safe(c, "tmp", nullptr);
		}
		if (modo == Reanalisar || escolhas.empty()) {
			close();
			return;
		}
		montarOrientacoes();
		irPara(paginas, P_ORIENTACOES);
	};
	connect(pular, &QPushButton::clicked, this, [seguir] { seguir(false); });
	connect(continuar, &QPushButton::clicked, this, [seguir] { seguir(true); });
	return w;
}

// ---------------- 7. orientações de cada plataforma ----------------

QWidget *NaveAssistente::paginaOrientacoes()
{
	auto w = new QWidget;
	auto fora = new QVBoxLayout(w);
	fora->setContentsMargins(0, 0, 0, 0);
	fora->setSpacing(10);
	fora->addWidget(rotulo(t("Tudo pronto"), "aSelo", false), 0, Qt::AlignLeft);
	fora->addWidget(rotulo(t("Como mudar o título e acompanhar cada live"), "aTitulo"));
	auto rolagem = new QScrollArea;
	rolagem->setWidgetResizable(true);
	rolagem->setFrameShape(QFrame::NoFrame);
	auto dentro = new QWidget;
	listaOrientacoes = new QVBoxLayout(dentro);
	listaOrientacoes->setContentsMargins(0, 0, 8, 0);
	listaOrientacoes->setSpacing(10);
	rolagem->setWidget(dentro);
	fora->addWidget(rolagem, 1);
	auto linha = new QHBoxLayout;
	linha->addStretch(1);
	auto fim = botao(t("Concluir"), "aPrincipal");
	linha->addWidget(fim);
	fora->addLayout(linha);
	connect(fim, &QPushButton::clicked, this, [this] { close(); });
	return w;
}

// abre o "Gerenciar transmissão" do OBS (YouTube com a conta conectada)
static bool abrirGerenciarTransmissao()
{
	auto janela = static_cast<QMainWindow *>(obs_frontend_get_main_window());
	auto b = janela ? janela->findChild<QPushButton *>(QStringLiteral("broadcastButton")) : nullptr;
	if (b && b->isVisible() && b->isEnabled()) {
		b->click();
		return true;
	}
	return false;
}

void NaveAssistente::montarOrientacoes()
{
	limpar(listaOrientacoes);
	for (auto &e : escolhas) {
		if (!e.ativa) {
			continue;
		}
		const PlataformaDef &d = PLATAFORMAS[e.def];
		auto cartao = new QFrame;
		cartao->setObjectName("aCartao");
		auto cl = new QVBoxLayout(cartao);
		cl->setContentsMargins(18, 14, 18, 14);
		cl->setSpacing(8);
		QString nome = strcmp(d.id, "rtmp") == 0 && !e.nome.empty() ? QString::fromStdString(e.nome) : t(d.nome);
		cl->addWidget(rotulo(t("<b>%1</b>%2").arg(nome.toHtmlEscaped()).arg(e.principal ? t(" · principal") : QString()), "aTexto"));
		QString como;
		QPushButton *acao = nullptr;
		if (strcmp(d.id, "youtube") == 0 && e.principal && e.login) {
			como = t("Antes de iniciar a live, clique em <b>Gerenciar transmissão</b> (no painel <b>Controles</b> do OBS) para mudar "
				 "título, descrição, miniatura e quem pode assistir. O chat aparece no OBS e no YouTube Studio.");
			acao = botao(t("Abrir Gerenciar transmissão"), "aSecundario");
			connect(acao, &QPushButton::clicked, this, [url = d.paginaLive] {
				if (!abrirGerenciarTransmissao()) {
					abrirUrl(url);
				}
			});
		} else if (strcmp(d.id, "youtube") == 0) {
			como = t("Mude título, descrição e miniatura no <b>YouTube Studio &gt; Transmitir ao vivo</b>, antes de iniciar. "
				 "O chat fica na mesma página.");
		} else if (strcmp(d.id, "twitch") == 0) {
			como = t("Mude o título, a categoria e as tags no <b>Gerenciador de transmissão</b> da Twitch. O chat também fica lá.");
			acao = botao(t("Abrir o Gerenciador de transmissão da Twitch ↗"), "aSecundario");
		} else if (strcmp(d.id, "kick") == 0) {
			como = t("Título, categoria e outras informações ficam no <b>painel da Kick &gt; Stream</b>. O chat também.");
		} else if (strcmp(d.id, "facebook") == 0) {
			como = t("No <b>Live Producer</b> do Facebook, escreva o título e a descrição e escolha onde publicar (perfil, página "
				 "ou grupo). Os comentários aparecem lá.");
		} else if (strcmp(d.id, "trovo") == 0) {
			como = t("Título e categoria ficam no <b>Trovo Studio</b>. O chat também.");
		} else {
			como = t("Título, descrição e chat ficam na própria plataforma.");
		}
		cl->addWidget(rotulo(como, "aSub"));
		if (!acao && d.paginaLive && *d.paginaLive) {
			acao = botao(t("Abrir o painel da live ↗"), "aSecundario");
		}
		if (acao) {
			if (!(strcmp(d.id, "youtube") == 0 && e.principal && e.login)) {
				const char *url = d.paginaLive;
				connect(acao, &QPushButton::clicked, this, [url] { abrirUrl(url); });
			}
			cl->addWidget(acao, 0, Qt::AlignLeft);
		}
		listaOrientacoes->addWidget(cartao);
	}
	auto chat = new QFrame;
	chat->setObjectName("aCartaoDestaque");
	auto chl = new QVBoxLayout(chat);
	chl->setContentsMargins(18, 14, 18, 14);
	chl->addWidget(rotulo(t("💬 <b>Deixe o chat de cada plataforma aberto durante a live</b> para responder o público em todas."), "aTexto"));
	chl->addWidget(rotulo(t("Até sair o chat simultâneo no painel do Podcast Virtual."), "aDica"));
	listaOrientacoes->addWidget(chat);
	auto refazer = new QFrame;
	refazer->setObjectName("aCartao");
	auto rl = new QVBoxLayout(refazer);
	rl->setContentsMargins(18, 12, 18, 12);
	rl->addWidget(rotulo(t("🔄 No painel <b>NaveCast Studio</b> (à direita no OBS): <b>Reanalisar</b> testa o PC e a internet de novo "
			       "(trocou de PC, de internet ou a live travou?) e <b>Plataformas</b> refaz este passo a passo das plataformas."),
			     "aTexto"));
	listaOrientacoes->addWidget(refazer);
	listaOrientacoes->addStretch(1);
}
