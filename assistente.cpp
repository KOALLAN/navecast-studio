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
#include "visual.hpp"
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
#include <QGridLayout>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QLabel>
#include <QLineEdit>
#include <QLocale>
#include <QMainWindow>
#include <QPainter>
#include <QProgressBar>
#include <QPropertyAnimation>
#include <QPushButton>
#include <QScrollArea>
#include <QStackedWidget>
#include <QStandardPaths>
#include <QStyle>
#include <QUrl>
#include <QVBoxLayout>

#include <curl/curl.h>
#include <algorithm>
#include <chrono>
#include <climits>
#include <deque>
#include <cmath>
#include <cstring>
#include <random>
#include <mutex>
#include <thread>

// ---------------- tabelas ----------------

// qualidades (da melhor para a mais leve). A taxa de cada uma é a da tabela da Nave e vale como a taxa
// MÍNIMA daquela qualidade: abaixo dela, a qualidade desce para a próxima.
static const Qualidade QUALIDADES[] = {
	{1920, 1080, 60, 8000, "1080p 60 fps"},
	{1920, 1080, 30, 6000, "1080p 30 fps"},
	{1280, 720, 60, 5000, "720p 60 fps"},
	{1280, 720, 30, 4000, "720p 30 fps"},
};
static const int AUDIO_KBPS = 160;
static const int MINIMO_KBPS = 4000;          // a menor taxa de vídeo que indicamos para uma plataforma
static const int GRAVACAO_KBPS = 12000;       // a gravação sai sempre nesta taxa (só grava quem quiser)
static const double FOLGA_INTERNET = 0.70;    // a live usa no máximo 70% do upload medido
// teste de velocidade: o servidor público da Cloudflare (o mesmo do speed.cloudflare.com), não o da Nave
static const char *TESTE_DOWN = "https://speed.cloudflare.com/__down?bytes=";
static const char *TESTE_UP = "https://speed.cloudflare.com/__up";

struct PlataformaDef {
	const char *id;
	const char *nome;
	const char *logo;        // imagem (recurso do plugin)
	const char *servicoObs;  // serviço da lista do OBS (rtmp_common) ou nullptr (servidor próprio)
	const char *servidor;    // servidor padrão (para saída extra ou servidor próprio)
	const char *paginaChave; // onde a pessoa pega a chave
	const char *paginaLive;  // onde muda título, descrição e vê o chat
	const char *comoChave;   // o passo a passo da chave
	bool login;              // dá para conectar a conta dentro do OBS (YouTube, Twitch)
	bool pedeServidor;       // a pessoa precisa copiar o servidor também
	// a taxa ideal de vídeo (kbps) em cada qualidade, pelo que a própria plataforma indica:
	//   YouTube: recomenda até 17.000/14.000/8.000/8.000 (mínimo 6.000/5.000/3.000/3.000); usamos até 12.000
	//   Twitch: guia oficial 6.000 (1080p60), 4.500 (1080p30 e 720p60), 3.000 (720p30; usamos a mínima de 4.000)
	//   Kick: aceita até 8.000 · Facebook: até 9.000 (1080p60), 6.000 (1080p30 e 720p60), 4.000 (720p30)
	int ideal[N_QUALIDADES];
	const char *nota; // de onde vem a taxa ideal (aparece no resultado)
};

static const PlataformaDef PLATAFORMAS[] = {
	{"youtube", "YouTube", ":/aitum/media/youtube.png", "YouTube - RTMPS", "rtmps://a.rtmps.youtube.com:443/live2",
	 "https://studio.youtube.com/channel/UC/livestreaming/stream", "https://studio.youtube.com/channel/UC/livestreaming",
	 "YouTube Studio › <b>Criar › Transmitir ao vivo</b> › copie a <b>Chave de transmissão</b>.",
	 true, false, {12000, 10000, 7500, 6000}, "ideal do YouTube"},
	{"twitch", "Twitch", ":/aitum/media/twitch.png", "Twitch", "rtmp://live.twitch.tv/app", "https://dashboard.twitch.tv/settings/stream",
	 "https://dashboard.twitch.tv/stream-manager",
	 "Painel da Twitch › <b>Configurações › Transmissão</b> › copie a <b>Chave principal</b>.", true, false,
	 {6000, 4500, 4500, 4000}, "máximo da Twitch"},
	{"kick", "Kick", ":/aitum/media/kick.png", nullptr, "rtmps://fa723fc1b171.global-contribute.live-video.net/app",
	 "https://kick.com/dashboard/settings/stream", "https://kick.com/dashboard/stream",
	 "Painel da Kick › <b>Configurações › Stream</b> › copie a <b>URL</b> e a <b>Chave</b>.", false, true,
	 {8000, 6000, 5000, 4000}, "máximo da Kick"},
	{"facebook", "Facebook", ":/aitum/media/facebook.png", "Facebook Live", "rtmps://rtmp-api.facebook.com:443/rtmp/",
	 "https://www.facebook.com/live/producer", "https://www.facebook.com/live/producer",
	 "<b>Live Producer</b> › <b>Software de transmissão</b> › copie a <b>Chave</b>.", false,
	 false, {9000, 6000, 6000, 4000}, "máximo do Facebook"},
	{"rtmp", "Outra (RTMP)", ":/aitum/media/unknown.png", nullptr, "", "", "",
	 "Na plataforma, copie o <b>servidor</b> (rtmp://…) e a <b>chave</b>.", false,
	 true, {8000, 6000, 5000, 4000}, "taxa padrão"},
};
static const int N_PLATAFORMAS = 5;

// "a conta do YouTube", "a conta da Twitch"
static QString doDa(const PlataformaDef &d)
{
	return QString::fromUtf8(strcmp(d.id, "twitch") == 0 || strcmp(d.id, "kick") == 0 ? "da" : "do");
}

static int idealDe(const PlataformaDef &d, int q)
{
	return d.ideal[q];
}

// a taxa mínima da plataforma naquela qualidade: a da tabela, sem passar do ideal da plataforma e nunca abaixo de 4.000
static int minimoDe(const PlataformaDef &d, int q)
{
	return std::max(MINIMO_KBPS, std::min(QUALIDADES[q].kbps, d.ideal[q]));
}

static QPointer<NaveAssistente> aberto;
static bool primeiraAberturaObs = false;

static const char *ESTILO = R"(
QDialog#naveAssistente { background: #070b09; }
#naveAssistente QLabel { color: #e9eeec; background: transparent; }
#naveAssistente QScrollArea, #naveAssistente QScrollArea > QWidget > QWidget { background: transparent; border: 0; }
#naveAssistente #aTopo { color: #8fa39a; font-size: 12px; font-weight: bold; letter-spacing: 1px; }
#naveAssistente #aEtapaTopo { color: #1fffa9; font-size: 12px; font-weight: bold; letter-spacing: 1px; }
#naveAssistente QProgressBar#aBarra { background: #16201c; border: 0; border-radius: 2px; max-height: 4px; }
#naveAssistente QProgressBar#aBarra::chunk { background: #1fffa9; border-radius: 2px; }
#naveAssistente #aTitulo { font-size: 25px; font-weight: 900; color: #ffffff; }
#naveAssistente #aSub { font-size: 14px; color: #aab4af; }
#naveAssistente #aTexto { font-size: 14px; color: #cfd8d4; }
#naveAssistente #aDica { font-size: 12px; color: #7d8c85; }
#naveAssistente #aSelo { background: rgba(31,255,169,0.12); color: #1fffa9; border: 1px solid rgba(31,255,169,0.35);
	border-radius: 11px; padding: 3px 12px; font-size: 12px; font-weight: bold; }
#naveAssistente #aOrdem { background: #1fffa9; color: #04140d; border-radius: 9px; padding: 1px 9px; font-size: 12px; font-weight: 900; }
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
#naveAssistente QPushButton#aPlat { background: #0f1613; border: 1px solid #23302b; border-radius: 18px; }
#naveAssistente QPushButton#aPlat:hover { border-color: #1fffa9; background: #12201a; }
#naveAssistente QPushButton#aPlat:checked { border: 2px solid #1fffa9; background: qlineargradient(x1:0,y1:0,x2:0,y2:1, stop:0 #10301f, stop:1 #0a1511); }
#naveAssistente #aPlatNome { font-size: 15px; font-weight: 800; color: #e9eeec; }
#naveAssistente #aKbps { font-size: 16px; font-weight: 900; color: #1fffa9; }
#naveAssistente QFrame#aAvisoVerde { background: rgba(31,255,169,0.07); border: 1px solid rgba(31,255,169,0.45); border-radius: 12px; }
#naveAssistente QFrame#aAvisoAmarelo { background: rgba(255,176,32,0.10); border: 1px solid rgba(255,176,32,0.65); border-radius: 12px; }
#naveAssistente QFrame#aAvisoVermelho { background: rgba(255,92,92,0.11); border: 1px solid rgba(255,92,92,0.75); border-radius: 12px; }
#naveAssistente QFrame#aChip { background: #0f1613; border: 1px solid #1f2b26; border-radius: 14px; }
#naveAssistente #aChipValor { font-size: 21px; font-weight: 900; color: #ffffff; }
#naveAssistente #aChipRotulo { font-size: 11px; font-weight: bold; color: #8fa39a; }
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

// o teste de velocidade (a thread mede; a interface lê)
struct TesteVelocidade {
	std::atomic<int> fase{0};         // 0 ping, 1 download, 2 upload, 3 fim
	std::atomic<long long> bytes{0};  // da fase atual (ao vivo, para o velocímetro)
	std::atomic<bool> parar{false};
	std::atomic<double> ping{0}, down{0}, up{0};
};

static QString kbpsTxt(int k)
{
	return QLocale(QLocale::Portuguese, QLocale::Brazil).toString(k) + QString::fromUtf8(" kbps");
}

// a logo da plataforma (apagada = ainda não marcada)
static QPixmap logoPlataforma(const PlataformaDef &d, int tam, bool apagada = false)
{
	qreal dpr = qApp ? qApp->devicePixelRatio() : 1.0;
	QPixmap p = QPixmap(QString::fromUtf8(d.logo))
			    .scaled((int)(tam * dpr), (int)(tam * dpr), Qt::KeepAspectRatio, Qt::SmoothTransformation);
	p.setDevicePixelRatio(dpr);
	if (!apagada || p.isNull()) {
		return p;
	}
	QPixmap q(p.size());
	q.setDevicePixelRatio(dpr);
	q.fill(Qt::transparent);
	QPainter pt(&q);
	pt.setOpacity(0.38);
	pt.drawPixmap(0, 0, p);
	pt.end();
	return q;
}

static void abrirUrl(const char *u)
{
	if (u && *u) {
		QDesktopServices::openUrl(QUrl(QString::fromUtf8(u)));
	}
}

// ---------------- o que fica guardado (assistente.json) ----------------
// { visto, plataformas: [{ id, nome, principal, login, ativa }] } — as chaves NÃO ficam aqui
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

enum { P_BOAS, P_ESCOLHA, P_PLATAFORMA, P_VELOCIDADE, P_ANALISE, P_RESULTADO, P_GRAVACAO, P_ORIENTACOES };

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
	topo->addWidget(rotulo(t("NAVECAST STUDIO"), "aTopo", false), 1);
	etapaRotulo = rotulo("", "aEtapaTopo", false);
	topo->addWidget(etapaRotulo);
	raiz->addLayout(topo);
	barraEtapas = new QProgressBar;
	barraEtapas->setObjectName("aBarra");
	barraEtapas->setTextVisible(false);
	barraEtapas->setRange(0, 100);
	barraEtapas->setFixedHeight(4);
	raiz->addWidget(barraEtapas);

	paginas = new QStackedWidget;
	paginas->addWidget(paginaBoasVindas());
	paginas->addWidget(paginaEscolha());
	paginas->addWidget(paginaPlataforma());
	paginas->addWidget(paginaVelocidade());
	paginas->addWidget(paginaAnalise());
	paginas->addWidget(paginaResultado());
	paginas->addWidget(paginaGravacao());
	paginas->addWidget(paginaOrientacoes());
	raiz->addWidget(paginas, 1);
	connect(paginas, &QStackedWidget::currentChanged, this, [this](int) { atualizarEtapa(); });
	atualizarEtapa();

	if (modo == Reanalisar) {
		setWindowTitle(t("Reanalisar a qualidade — NaveCast Studio"));
		QTimer::singleShot(0, this, [this] {
			if (obs_frontend_streaming_active() || obs_frontend_recording_active()) {
				paginas->setCurrentIndex(P_BOAS);
			} else {
				comecarAnalise(true, true);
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
	if (velocidade) {
		velocidade->parar = true;
	}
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

// "ETAPA 2 DE 6 · INTERNET" no canto, com a barrinha: mostra que o assistente acaba logo
void NaveAssistente::atualizarEtapa()
{
	struct Etapa {
		std::vector<int> paginas;
		const char *nome;
	};
	std::vector<Etapa> etapas;
	if (modo == Reanalisar) {
		etapas = {{{P_VELOCIDADE}, "INTERNET"}, {{P_ANALISE}, "SEU PC"}, {{P_RESULTADO}, "QUALIDADE"}, {{P_GRAVACAO}, "GRAVAÇÕES"}};
	} else if (modo == Plataformas) {
		etapas = {{{P_ESCOLHA, P_PLATAFORMA}, "PLATAFORMAS"}, {{P_VELOCIDADE}, "INTERNET"}, {{P_ANALISE}, "SEU PC"},
			  {{P_RESULTADO}, "QUALIDADE"}, {{P_ORIENTACOES}, "PRONTO"}};
	} else {
		etapas = {{{P_ESCOLHA, P_PLATAFORMA}, "PLATAFORMAS"}, {{P_VELOCIDADE}, "INTERNET"}, {{P_ANALISE}, "SEU PC"},
			  {{P_RESULTADO}, "QUALIDADE"}, {{P_GRAVACAO}, "GRAVAÇÕES"}, {{P_ORIENTACOES}, "PRONTO"}};
	}
	int atual = paginas ? paginas->currentIndex() : P_BOAS;
	for (size_t k = 0; k < etapas.size(); k++) {
		for (int pg : etapas[k].paginas) {
			if (pg == atual) {
				etapaRotulo->setText(t("ETAPA %1 DE %2 · %3").arg(k + 1).arg(etapas.size()).arg(t(etapas[k].nome)));
				barraEtapas->setValue((int)((k + 1) * 100 / etapas.size()));
				etapaRotulo->setVisible(true);
				barraEtapas->setVisible(true);
				return;
			}
		}
	}
	etapaRotulo->setVisible(false);
	barraEtapas->setVisible(false);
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
	if (velocidade) {
		velocidade->parar = true;
	}
	cancelado = true;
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
	auto tit = rotulo(t("Vamos deixar a sua live pronta"), "aTitulo");
	tit->setAlignment(Qt::AlignCenter);
	l->addWidget(tit);
	auto sub = rotulo(t("Você escolhe onde transmitir. A gente testa a internet e o PC e deixa o OBS configurado."), "aSub");
	sub->setAlignment(Qt::AlignCenter);
	l->addWidget(sub);
	auto dica = rotulo(t("Leva uns 3 minutos. No teste do PC, a tela do OBS mostra um chuvisco: é normal."), "aDica");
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
			comecarAnalise(true, true);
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
	l->addWidget(rotulo(t("Onde você vai transmitir?"), "aTitulo"));
	l->addWidget(rotulo(t("Clique nas plataformas. A <b>primeira</b> é a principal."), "aSub"));
	l->addSpacing(6);
	auto grade = new QGridLayout;
	grade->setHorizontalSpacing(14);
	grade->setVerticalSpacing(14);
	for (int i = 0; i < N_PLATAFORMAS; i++) {
		const PlataformaDef &d = PLATAFORMAS[i];
		auto b = botao("", "aPlat");
		b->setCheckable(true);
		b->setFixedSize(196, 150);
		auto v = new QVBoxLayout(b);
		v->setContentsMargins(10, 9, 10, 10);
		v->setSpacing(4);
		// em cima, à direita: a ordem (1 · principal, 2, 3…)
		auto topo = new QHBoxLayout;
		topo->addStretch(1);
		auto selo = rotulo("", "aOrdem", false);
		selo->setAttribute(Qt::WA_TransparentForMouseEvents);
		QSizePolicy sp = selo->sizePolicy();
		sp.setRetainSizeWhenHidden(true);
		selo->setSizePolicy(sp);
		selo->setText(t("1"));
		selo->setVisible(false);
		topo->addWidget(selo, 0, Qt::AlignRight | Qt::AlignTop);
		v->addLayout(topo);
		auto logo = new QLabel;
		logo->setAlignment(Qt::AlignCenter);
		logo->setAttribute(Qt::WA_TransparentForMouseEvents);
		logo->setPixmap(logoPlataforma(d, 54, true));
		v->addWidget(logo, 1, Qt::AlignCenter);
		auto nome = rotulo(t(d.nome), "aPlatNome", false);
		nome->setAlignment(Qt::AlignCenter);
		nome->setAttribute(Qt::WA_TransparentForMouseEvents);
		v->addWidget(nome);
		auto rec = rotulo(i == 0 ? t("recomendado") : QString(), "aRecomendado", false);
		rec->setAlignment(Qt::AlignCenter);
		rec->setAttribute(Qt::WA_TransparentForMouseEvents);
		if (i != 0) {
			rec->setStyleSheet("background: transparent;");
		}
		v->addWidget(rec, 0, Qt::AlignHCenter);
		grade->addWidget(b, i / 3, i % 3, Qt::AlignCenter);
		botoesPlataforma.push_back(b);
		selosOrdem.push_back(selo);
		logosPlataforma.push_back(logo);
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
	auto centro = new QHBoxLayout;
	centro->addStretch(1);
	centro->addLayout(grade);
	centro->addStretch(1);
	l->addLayout(centro);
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
		comecarAnalise(true, true);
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
		logosPlataforma[i]->setPixmap(logoPlataforma(PLATAFORMAS[i], 54, !marcado));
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
	auto cab = new QHBoxLayout;
	cab->setSpacing(12);
	platLogo = new QLabel;
	platLogo->setFixedSize(42, 42);
	cab->addWidget(platLogo, 0, Qt::AlignVCenter);
	platTitulo = rotulo("", "aTitulo");
	cab->addWidget(platTitulo, 1, Qt::AlignVCenter);
	l->addLayout(cab);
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
		// plataformas prontas: agora a internet e o PC
		comecarAnalise(true, modo != Plataformas);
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
// O OBS grava o tipo do YouTube como "YouTube - RTMP" mesmo com o serviço "YouTube - RTMPS" (as três
// variantes do YouTube usam o mesmo login): compara pelo nome da plataforma, não pelo serviço exato.
static bool contaConectada(const PlataformaDef &d)
{
	config_t *c = obs_frontend_get_profile_config();
	const char *tipo = c ? config_get_string(c, "Auth", "Type") : nullptr;
	if (!tipo || !*tipo || !d.servicoObs) {
		return false;
	}
	if (strcmp(tipo, d.servicoObs) == 0) {
		return true;
	}
	return strcmp(d.id, "youtube") == 0 && strncmp(tipo, "YouTube", 7) == 0;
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
	platContador->setText(t("Plataforma %1 de %2").arg(i + 1).arg(escolhas.size()));
	platTitulo->setText(e.principal ? t("%1 <span style='color:#1fffa9'>· principal</span>").arg(t(d.nome)) : t(d.nome));
	platLogo->setPixmap(logoPlataforma(d, 42));
	if (e.principal) {
		platCorpo->addWidget(rotulo(t("A principal fica dentro do OBS."), "aSub"));
	} else {
		platCorpo->addWidget(rotulo(t("Recebe a mesma live, ao mesmo tempo."), "aSub"));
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
	cl->addWidget(rotulo(t("<b>Onde pegar:</b> ") + t(d.comoChave), "aTexto"));
	if (d.paginaChave && *d.paginaChave) {
		auto abrirPg = botao(t("Abrir a página da chave ↗"), "aSecundario");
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
	fl->addWidget(rotulo(t("🔒 A chave é secreta, como uma senha."), "aDica"));

	if (e.principal && d.login) {
		// YouTube ou Twitch como principal: conectar a conta (recomendado) ou colar a chave
		auto opLogin = opcao(t("🔑  <b>Entrar com a conta %1 %2</b> (recomendado)").arg(doDa(d)).arg(t(d.nome)),
				     t("Abre o login. Depois, o chat aparece dentro do OBS."));
		auto opChave = opcao(t("⌨  <b>Colar a chave</b>"), t("Copie a chave no site e cole aqui."));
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
			platEstado->setText(t("Abrindo o login %1 %2…").arg(doDa(*dp)).arg(t(dp->nome)));
			platEstado->setStyleSheet("");
			QPointer<NaveAssistente> eu = this;
			// abre direto a janela de login do OBS (sem a janela de Configurações) e volta quando ela fecha
			visual::conectarConta(dp->servicoObs, [eu, dp](bool conectou) {
				if (!eu) {
					return;
				}
				bool ok = conectou || contaConectada(*dp);
				eu->platEstado->setText(ok ? t("✓ Conta conectada! O chat vai aparecer no OBS.")
							   : t("Login não concluído. Clique de novo ou cole a chave."));
				eu->platEstado->setStyleSheet(ok ? "" : "color: #ffcf6b;");
			});
		});
		bool jaConectada = contaConectada(d);
		if (e.login || (jaConectada && e.chave.empty())) {
			marcar(true);
			if (jaConectada) {
				platEstado->setText(t("✓ Conta %1 %2 conectada no OBS.").arg(doDa(d)).arg(t(d.nome)));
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

// a configuração do codificador de vídeo (live, plataforma extra ou gravação)
obs_data_t *NaveAssistente::configuracaoCodificador(int kbps) const
{
	obs_data_t *s = obs_data_create();
	obs_data_set_string(s, "rate_control", "CBR");
	obs_data_set_int(s, "bitrate", kbps);
	obs_data_set_int(s, "keyint_sec", 2);
	if (encoderSimples == "x264") {
		obs_data_set_string(s, "preset", "veryfast");
	}
	return s;
}

// a taxa da live principal (a do OBS) num plano
static int kbpsPrincipalDe(const Plano &p, const std::vector<Escolha> &escolhas)
{
	for (size_t i = 0; i < escolhas.size() && i < p.kbps.size(); i++) {
		if (escolhas[i].principal && escolhas[i].ativa && p.kbps[i] > 0) {
			return p.kbps[i];
		}
	}
	return p.kbpsOutras;
}

int NaveAssistente::kbpsPrincipal() const
{
	return temPlano ? kbpsPrincipalDe(plano, escolhas) : 0;
}

// as outras plataformas viram saídas do NaveCast Studio. A que tem a mesma taxa da principal usa o mesmo
// codificador dela; a que tem outra taxa ganha um codificador só dela (mesma placa de vídeo, CBR).
void NaveAssistente::gravarSaidasExtras()
{
	int principal = kbpsPrincipal();
	obs_data_array_t *novas = obs_data_array_create();
	for (size_t i = 0; i < escolhas.size(); i++) {
		Escolha &e = escolhas[i];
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
		int k = temPlano && i < plano.kbps.size() ? plano.kbps[i] : 0;
		if (k > 0 && principal > 0 && k != principal && !plano.compartilhado && !encoderId.empty()) {
			obs_data_set_bool(s, "advanced", true);
			obs_data_set_string(s, "video_encoder", encoderId.c_str());
			obs_data_t *ves = configuracaoCodificador(k);
			obs_data_set_obj(s, "video_encoder_settings", ves);
			obs_data_release(ves);
			obs_data_set_string(s, "audio_encoder", ""); // o áudio é o mesmo da principal
			obs_data_set_int(s, "audio_encoder_index", 0);
		}
		obs_data_array_push_back(novas, s);
		obs_data_release(s);
	}
	navecast_trocar_saidas_assistente(novas);
	obs_data_array_release(novas);
}

// ---------------- o plano: a taxa de cada plataforma ----------------
// Numa qualidade q, cada plataforma começa na taxa mínima dela (a da tabela, sem passar do ideal da
// plataforma) e a sobra da internet sobe todas juntas até o ideal de cada uma. Se nem as mínimas cabem,
// a qualidade desce. Se nem em 720p 30 fps cabe 4.000 kbps em cada, o plano fica vermelho.

double NaveAssistente::usavelKbps() const
{
	return uploadMbps > 0.05 ? uploadMbps * 1000.0 * FOLGA_INTERNET : -1;
}

Plano NaveAssistente::planoNoTier(int q) const
{
	Plano p;
	p.qualidade = q;
	p.kbps.assign(escolhas.size(), 0);
	int ativas = 0;
	for (auto &e : escolhas) {
		ativas += e.ativa ? 1 : 0;
	}
	// saídas criadas à mão no NaveCast Studio (e a live do próprio OBS, se nenhuma plataforma foi escolhida)
	// contam com a taxa da tabela
	p.outras = navecast_contar_saidas(false) + (ativas == 0 ? 1 : 0);
	p.kbpsOutras = QUALIDADES[q].kbps;
	double u = usavelKbps();
	double precisa = p.outras * (double)(QUALIDADES[q].kbps + AUDIO_KBPS);
	for (size_t i = 0; i < escolhas.size(); i++) {
		if (escolhas[i].ativa) {
			p.kbps[i] = minimoDe(PLATAFORMAS[escolhas[i].def], q);
			precisa += p.kbps[i] + AUDIO_KBPS;
		}
	}
	int destinos = ativas + p.outras;
	p.cabem = u > 0 ? (int)(u / (QUALIDADES[q].kbps + AUDIO_KBPS)) : destinos;
	p.cabemMinimo = u > 0 ? (int)(u / (MINIMO_KBPS + AUDIO_KBPS)) : destinos;
	if (u < 0) {
		p.estado = 1; // internet não medida: fica a taxa da tabela
	} else if (precisa > u) {
		p.estado = 2; // nem a mínima cabe: divide o que tem (a live vai sofrer)
		if (ativas > 0) {
			double sobra = u - p.outras * (double)(QUALIDADES[q].kbps + AUDIO_KBPS);
			int cada = std::max(1000, ((int)(sobra / ativas) - AUDIO_KBPS) / 100 * 100);
			for (size_t i = 0; i < escolhas.size(); i++) {
				if (escolhas[i].ativa) {
					p.kbps[i] = std::min(p.kbps[i], cada);
				}
			}
		}
	} else {
		double sobra = u - precisa;
		for (int volta = 0; volta < 30 && sobra >= 100; volta++) {
			std::vector<size_t> abertas;
			for (size_t i = 0; i < escolhas.size(); i++) {
				if (escolhas[i].ativa && p.kbps[i] < idealDe(PLATAFORMAS[escolhas[i].def], q)) {
					abertas.push_back(i);
				}
			}
			if (abertas.empty()) {
				break;
			}
			double parte = sobra / (double)abertas.size();
			double gasto = 0;
			for (auto i : abertas) {
				int falta = idealDe(PLATAFORMAS[escolhas[i].def], q) - p.kbps[i];
				int sobe = std::min(falta, (int)parte) / 100 * 100;
				p.kbps[i] += sobe;
				gasto += sobe;
			}
			if (gasto <= 0) {
				break;
			}
			sobra -= gasto;
		}
	}
	if (compartilhar && ativas > 1) {
		// a placa de vídeo não abre um codificador por plataforma: todas usam o da principal, com a menor taxa
		int menor = INT_MAX;
		for (size_t i = 0; i < escolhas.size(); i++) {
			if (escolhas[i].ativa) {
				menor = std::min(menor, p.kbps[i]);
			}
		}
		for (size_t i = 0; i < escolhas.size(); i++) {
			if (escolhas[i].ativa) {
				p.kbps[i] = menor;
			}
		}
		p.compartilhado = true;
	}
	return p;
}

// alguma plataforma ficou na taxa mínima (4.000) por causa da internet? (abaixo do ideal dela, ou porque a
// internet baixou a qualidade até 720p 30 fps) -> aviso amarelo
static bool naMinima(const Plano &p, const Escolha &e, size_t i)
{
	return e.ativa && i < p.kbps.size() && p.kbps[i] <= MINIMO_KBPS &&
	       (idealDe(PLATAFORMAS[e.def], p.qualidade) > MINIMO_KBPS || p.netLimitou);
}

void NaveAssistente::marcarMinimo(Plano &p) const
{
	if (p.estado == 2) {
		return;
	}
	p.minimo = false;
	for (size_t i = 0; i < escolhas.size(); i++) {
		p.minimo = p.minimo || naMinima(p, escolhas[i], i);
	}
	if (p.estado == 0 && (p.netLimitou || p.minimo)) {
		p.estado = 1;
	}
}

// a melhor qualidade (a partir de maxQ) que a internet comporta
Plano NaveAssistente::planejar(int maxQ) const
{
	Plano p;
	for (int q = std::max(0, maxQ); q < N_QUALIDADES; q++) {
		p = planoNoTier(q);
		if (p.estado != 2) {
			p.netLimitou = q > maxQ;
			break;
		}
	}
	marcarMinimo(p);
	return p;
}

// os codificadores que rodam ao mesmo tempo numa qualidade: o da live principal, um para cada plataforma
// com taxa diferente da principal e o da gravação (12.000 kbps)
std::vector<int> NaveAssistente::codificadoresNoTier(int q) const
{
	Plano p = planoNoTier(q);
	std::vector<int> taxas;
	int principal = kbpsPrincipalDe(p, escolhas);
	taxas.push_back(principal);
	if (!p.compartilhado) {
		for (size_t i = 0; i < escolhas.size(); i++) {
			if (escolhas[i].ativa && !escolhas[i].principal && p.kbps[i] > 0 && p.kbps[i] != principal) {
				taxas.push_back(p.kbps[i]);
			}
		}
	}
	taxas.push_back(GRAVACAO_KBPS);
	return taxas;
}

// ---------------- 4. internet: teste de velocidade ----------------

static const double PI_NAVE = 3.14159265358979;
static const double MARCAS[] = {0, 5, 10, 25, 50, 100, 250, 500, 1000};
static const int N_MARCAS = 9;

static double posicaoNaEscala(double v)
{
	if (v <= 0) {
		return 0;
	}
	for (int i = 0; i < N_MARCAS - 1; i++) {
		if (v < MARCAS[i + 1]) {
			return (i + (v - MARCAS[i]) / (MARCAS[i + 1] - MARCAS[i])) / (N_MARCAS - 1);
		}
	}
	return 1;
}

Velocimetro::Velocimetro(QWidget *parent) : QWidget(parent)
{
	setFixedSize(320, 236);
	tique.setInterval(16);
	connect(&tique, &QTimer::timeout, this, [this] {
		mostrado += (alvo - mostrado) * 0.10;
		giro += 0.016;
		update();
	});
	tique.start();
}

void Velocimetro::setFase(Fase f)
{
	fase = f;
	if (f == Ping || f == Download || f == Upload) {
		alvo = 0;
	}
	update();
}

void Velocimetro::setValor(double v)
{
	alvo = std::max(0.0, v);
}

void Velocimetro::paintEvent(QPaintEvent *)
{
	QPainter p(this);
	p.setRenderHint(QPainter::Antialiasing);
	const double INICIO = 225, VARREDURA = 270; // graus (no Qt: anti-horário, a partir das 3 horas)
	QPointF c(width() / 2.0, 126);
	double raio = 104;
	QRectF arco(c.x() - raio, c.y() - raio, raio * 2, raio * 2);
	QColor cor = (fase == Upload || fase == Pronto) ? QColor(56, 189, 248) : QColor(31, 255, 169);
	// trilho
	p.setPen(QPen(QColor(24, 35, 30), 15, Qt::SolidLine, Qt::RoundCap));
	p.drawArc(arco, (int)(INICIO * 16), (int)(-VARREDURA * 16));
	// marcas (escala que cresce mais devagar no fim, como nos testes de velocidade)
	QFont f = font();
	f.setPixelSize(10);
	f.setBold(true);
	p.setFont(f);
	for (int i = 0; i < N_MARCAS; i++) {
		double ang = (INICIO - VARREDURA * i / (N_MARCAS - 1)) * PI_NAVE / 180.0;
		QPointF pt(c.x() + std::cos(ang) * (raio - 27), c.y() - std::sin(ang) * (raio - 27));
		p.setPen(QColor(111, 138, 127));
		QString s = MARCAS[i] >= 1000 ? QStringLiteral("1000") : QString::number((int)MARCAS[i]);
		p.drawText(QRectF(pt.x() - 18, pt.y() - 8, 36, 16), Qt::AlignCenter, s);
	}
	double pos = posicaoNaEscala(mostrado);
	if (fase == Ping) {
		QColor c2 = cor;
		c2.setAlphaF(0.85f);
		p.setPen(QPen(c2, 15, Qt::SolidLine, Qt::RoundCap));
		int ini = (int)((INICIO - std::fmod(giro * 260, VARREDURA - 30)) * 16);
		p.drawArc(arco, ini, -30 * 16);
	} else if (pos > 0.002) {
		QColor brilho = cor;
		brilho.setAlphaF(0.16f);
		p.setPen(QPen(brilho, 27, Qt::SolidLine, Qt::RoundCap));
		p.drawArc(arco, (int)(INICIO * 16), (int)(-VARREDURA * pos * 16));
		p.setPen(QPen(cor, 15, Qt::SolidLine, Qt::RoundCap));
		p.drawArc(arco, (int)(INICIO * 16), (int)(-VARREDURA * pos * 16));
	}
	// ponteiro
	if (fase != Parado && fase != Ping) {
		double ang = (INICIO - VARREDURA * pos) * PI_NAVE / 180.0;
		QPointF ponta(c.x() + std::cos(ang) * (raio - 44), c.y() - std::sin(ang) * (raio - 44));
		p.setPen(QPen(QColor(255, 255, 255, 235), 3.2, Qt::SolidLine, Qt::RoundCap));
		p.drawLine(c, ponta);
	}
	p.setPen(Qt::NoPen);
	p.setBrush(cor);
	p.drawEllipse(c, 8, 8);
	p.setBrush(QColor(5, 8, 7));
	p.drawEllipse(c, 3.5, 3.5);
	// o número
	QString valor;
	if (fase == Parado) {
		valor = QString::fromUtf8("—");
	} else if (fase == Ping) {
		valor = QString::fromUtf8("…");
	} else {
		valor = QString::number(mostrado, 'f', mostrado < 100 ? 1 : 0).replace('.', ',');
	}
	QFont g = font();
	g.setPixelSize(34);
	g.setWeight(QFont::Black);
	p.setFont(g);
	p.setPen(QColor(255, 255, 255));
	p.drawText(QRectF(c.x() - 110, c.y() + 26, 220, 42), Qt::AlignCenter, valor);
	QFont h = font();
	h.setPixelSize(12);
	h.setBold(true);
	p.setFont(h);
	p.setPen(cor);
	QString rotuloFase = fase == Ping ? QString::fromUtf8("medindo o ping")
				: fase == Download ? QString::fromUtf8("Mbps · ↓ download")
				: (fase == Upload || fase == Pronto) ? QString::fromUtf8("Mbps · ↑ upload (envio)")
								      : QString();
	p.drawText(QRectF(c.x() - 120, c.y() + 68, 240, 18), Qt::AlignCenter, rotuloFase);
}

static size_t descartar(char *, size_t s, size_t n, void *)
{
	return s * n;
}

static void configurarCurl(CURL *c)
{
	curl_easy_setopt(c, CURLOPT_USERAGENT, "NaveCast-Studio/" PROJECT_VERSION);
	curl_easy_setopt(c, CURLOPT_CONNECTTIMEOUT, 8L);
	curl_easy_setopt(c, CURLOPT_NOSIGNAL, 1L);
#if defined(_WIN32) && defined(CURLSSLOPT_REVOKE_BEST_EFFORT)
	curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_REVOKE_BEST_EFFORT);
#elif defined(_WIN32)
	curl_easy_setopt(c, CURLOPT_SSL_OPTIONS, CURLSSLOPT_NO_REVOKE);
#endif
}

struct Conexao {
	TesteVelocidade *v = nullptr;
	std::chrono::steady_clock::time_point fim;
	// upload
	const std::vector<char> *bloco = nullptr;
	size_t pos = 0;
	long long enviado = 0;
	long long tamanho = 0;
	curl_off_t ultimoUp = 0;
};

static int progressoTeste(void *dados, curl_off_t, curl_off_t, curl_off_t, curl_off_t ulnow)
{
	auto s = static_cast<Conexao *>(dados);
	if (ulnow > s->ultimoUp) {
		s->v->bytes += (long long)(ulnow - s->ultimoUp);
		s->ultimoUp = ulnow;
	}
	return (std::chrono::steady_clock::now() > s->fim || s->v->parar.load()) ? 1 : 0;
}

// no upload, a fila de envio do Windows cresce sozinha e engole vários MB antes de sair de verdade: o
// velocímetro mostraria mais do que a internet manda. Com uma fila de 512 KB por conexão, o que sai é o que conta.
static int filaPequena(void *, curl_socket_t s, curlsocktype tipo)
{
	if (tipo == CURLSOCKTYPE_IPCXN) {
		int tam = 512 * 1024;
		setsockopt(s, SOL_SOCKET, SO_SNDBUF, (const char *)&tam, sizeof(tam));
	}
	return CURL_SOCKOPT_OK;
}

static size_t contarRecebido(char *, size_t s, size_t n, void *dados)
{
	static_cast<Conexao *>(dados)->v->bytes += (long long)(s * n);
	return s * n;
}

static double segundosDesde(std::chrono::steady_clock::time_point t0)
{
	return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

// ping: a menor espera entre pedir e começar a receber (a 1ª conexão fica de fora: tem o TLS)
static double medirPing(TesteVelocidade &v)
{
	CURL *c = curl_easy_init();
	if (!c) {
		return 0;
	}
	configurarCurl(c);
	std::string url = std::string(TESTE_DOWN) + "0";
	Conexao cx;
	cx.v = &v;
	cx.fim = std::chrono::steady_clock::now() + std::chrono::seconds(12);
	curl_easy_setopt(c, CURLOPT_URL, url.c_str());
	curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, descartar);
	curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
	curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progressoTeste);
	curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cx);
	curl_easy_setopt(c, CURLOPT_TIMEOUT, 6L);
	double melhor = 0;
	for (int i = 0; i < 6 && !v.parar.load(); i++) {
		if (curl_easy_perform(c) != CURLE_OK) {
			break;
		}
		if (i == 0) {
			continue;
		}
		curl_off_t pre = 0, ini = 0;
		curl_easy_getinfo(c, CURLINFO_PRETRANSFER_TIME_T, &pre);
		curl_easy_getinfo(c, CURLINFO_STARTTRANSFER_TIME_T, &ini);
		double ms = (double)(ini - pre) / 1000.0;
		if (ms > 0 && (melhor == 0 || ms < melhor)) {
			melhor = ms;
		}
	}
	curl_easy_cleanup(c);
	return melhor;
}

// download: 4 conexões baixando pacotes que crescem (1 MB… 25 MB) por ~7 s (no máximo ~250 MB);
// conta do 1º segundo até o fim (o começo de toda conexão é mais lento)
static double medirDownload(TesteVelocidade &v)
{
	const int CONEXOES = 4;
	const long long LIMITE = 250LL * 1024 * 1024;
	v.bytes = 0;
	auto t0 = std::chrono::steady_clock::now();
	auto fim = t0 + std::chrono::milliseconds(7000);
	std::atomic<int> vivos{CONEXOES};
	std::vector<std::thread> fios;
	for (int i = 0; i < CONEXOES; i++) {
		fios.emplace_back([&] {
			CURL *c = curl_easy_init();
			if (c) {
				configurarCurl(c);
				Conexao cx;
				cx.v = &v;
				cx.fim = fim;
				long long tam = 1024 * 1024;
				while (std::chrono::steady_clock::now() < fim && !v.parar.load() && v.bytes.load() < LIMITE) {
					std::string url = std::string(TESTE_DOWN) + std::to_string(tam);
					cx.ultimoUp = 0;
					curl_easy_setopt(c, CURLOPT_URL, url.c_str());
					curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, contarRecebido);
					curl_easy_setopt(c, CURLOPT_WRITEDATA, &cx);
					curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
					curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progressoTeste);
					curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cx);
					curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
					auto ini = std::chrono::steady_clock::now();
					CURLcode r = curl_easy_perform(c);
					long status = 0;
					curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
					if (r != CURLE_OK || status != 200) {
						break;
					}
					if (segundosDesde(ini) < 1.0 && tam < 25LL * 1024 * 1024) {
						tam *= 2;
					}
				}
				curl_easy_cleanup(c);
			}
			vivos--;
		});
	}
	long long b1 = -1;
	double t1 = 0;
	while (vivos.load() > 0) {
		std::this_thread::sleep_for(std::chrono::milliseconds(20));
		double tt = segundosDesde(t0);
		if (b1 < 0 && tt >= 1.0) {
			b1 = v.bytes.load();
			t1 = tt;
		}
	}
	double tFim = segundosDesde(t0);
	for (auto &f : fios) {
		f.join();
	}
	long long total = v.bytes.load();
	if (b1 < 0 || tFim - t1 < 0.5) {
		b1 = 0; // internet tão rápida que acabou antes de 1 s: usa tudo
		t1 = 0;
	}
	if (total - b1 <= 0 || tFim - t1 <= 0.05) {
		return 0;
	}
	blog(LOG_INFO, "[NaveCast Studio] assistente: download %lld bytes em %.2f s", total - b1, tFim - t1);
	return (double)(total - b1) * 8.0 / (tFim - t1) / 1e6;
}

static size_t lerBloco(char *destino, size_t tam, size_t n, void *dados)
{
	auto s = static_cast<Conexao *>(dados);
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

struct Entrega {
	double inicio; // segundos desde o começo do teste
	double fim;
	long long bytes;
};

// upload: 4 conexões enviam pacotes de dados aleatórios (512 KB… 16 MB) por ~7 s (no máximo ~100 MB).
// O velocímetro mostra o que está saindo; o resultado só conta os pacotes que o servidor CONFIRMOU ter
// recebido, e o primeiro segundo fica de fora.
static double medirUpload(TesteVelocidade &v)
{
	const int CONEXOES = 4;
	v.bytes = 0;
	std::vector<char> bloco(1024 * 1024);
	std::mt19937 rnd((unsigned)std::chrono::steady_clock::now().time_since_epoch().count());
	for (auto &c : bloco) {
		c = (char)(rnd() & 0xFF);
	}
	auto t0 = std::chrono::steady_clock::now();
	auto fim = t0 + std::chrono::milliseconds(7000);
	std::mutex trava;
	std::vector<Entrega> entregas;
	std::atomic<long long> total{0};
	const long long LIMITE_TOTAL = 100LL * 1024 * 1024;
	std::vector<std::thread> fios;
	for (int i = 0; i < CONEXOES; i++) {
		fios.emplace_back([&, i] {
			CURL *c = curl_easy_init();
			if (!c) {
				return;
			}
			configurarCurl(c);
			struct curl_slist *cab = nullptr;
			cab = curl_slist_append(cab, "Content-Type: application/octet-stream");
			cab = curl_slist_append(cab, "Expect:");
			curl_easy_setopt(c, CURLOPT_SOCKOPTFUNCTION, filaPequena);
			Conexao cx;
			cx.v = &v;
			cx.bloco = &bloco;
			cx.pos = (size_t)i * 333333 % bloco.size();
			cx.fim = fim;
			long long tamanho = 512 * 1024;
			while (std::chrono::steady_clock::now() < fim && total.load() < LIMITE_TOTAL && !v.parar.load()) {
				total += tamanho;
				cx.enviado = 0;
				cx.tamanho = tamanho;
				cx.ultimoUp = 0;
				curl_easy_setopt(c, CURLOPT_URL, TESTE_UP);
				curl_easy_setopt(c, CURLOPT_HTTPHEADER, cab);
				curl_easy_setopt(c, CURLOPT_POST, 1L);
				curl_easy_setopt(c, CURLOPT_READFUNCTION, lerBloco);
				curl_easy_setopt(c, CURLOPT_READDATA, &cx);
				curl_easy_setopt(c, CURLOPT_POSTFIELDSIZE_LARGE, (curl_off_t)tamanho);
				curl_easy_setopt(c, CURLOPT_WRITEFUNCTION, descartar);
				curl_easy_setopt(c, CURLOPT_NOPROGRESS, 0L);
				curl_easy_setopt(c, CURLOPT_XFERINFOFUNCTION, progressoTeste);
				curl_easy_setopt(c, CURLOPT_XFERINFODATA, &cx);
				curl_easy_setopt(c, CURLOPT_TIMEOUT, 15L);
				double ini = segundosDesde(t0);
				CURLcode r = curl_easy_perform(c);
				long status = 0;
				curl_easy_getinfo(c, CURLINFO_RESPONSE_CODE, &status);
				double fimP = segundosDesde(t0);
				if (r != CURLE_OK || status != 200) {
					break; // tempo esgotado, servidor recusou ou sem internet
				}
				{
					std::lock_guard<std::mutex> g(trava);
					entregas.push_back({ini, fimP, tamanho});
				}
				if (fimP - ini < 1.2 && tamanho < 16LL * 1024 * 1024) {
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
	blog(LOG_INFO, "[NaveCast Studio] assistente: upload %lld bytes em %.2f s (%d pacotes)", bytes, segundos, (int)entregas.size());
	return (double)bytes * 8.0 / segundos / 1e6;
}

static QString valorMbps(double v)
{
	if (v <= 0.05) {
		return QString::fromUtf8("—");
	}
	return QString::number(v, 'f', v < 100 ? 1 : 0).replace('.', ',') +
	       QString::fromUtf8(" <span style='font-size:12px;color:#8fa39a'>Mbps</span>");
}

QWidget *NaveAssistente::paginaVelocidade()
{
	auto w = new QWidget;
	auto l = new QVBoxLayout(w);
	l->setSpacing(8);
	velocTitulo = rotulo(t("Testando a sua internet…"), "aTitulo");
	l->addWidget(velocTitulo);
	l->addWidget(rotulo(t("Para a live, o que importa é o <b>upload</b> (envio)."), "aSub"));
	velocimetro = new Velocimetro;
	l->addWidget(velocimetro, 0, Qt::AlignHCenter);
	auto chips = new QHBoxLayout;
	chips->setSpacing(12);
	auto chip = [&](const QString &rot, QLabel *&valor) {
		auto f = new QFrame;
		f->setObjectName("aChip");
		auto v = new QVBoxLayout(f);
		v->setContentsMargins(14, 9, 14, 9);
		v->setSpacing(1);
		auto r = rotulo(rot, "aChipRotulo", false);
		r->setAlignment(Qt::AlignCenter);
		v->addWidget(r);
		valor = rotulo(t("—"), "aChipValor", false);
		valor->setAlignment(Qt::AlignCenter);
		v->addWidget(valor);
		chips->addWidget(f, 1);
	};
	chip(t("PING"), chipPing);
	chip(t("↓ DOWNLOAD"), chipDown);
	chip(t("↑ UPLOAD"), chipUp);
	l->addLayout(chips);
	velocDica = rotulo("", "aDica");
	velocDica->setAlignment(Qt::AlignCenter);
	l->addWidget(velocDica);
	l->addStretch(1);
	return w;
}

void NaveAssistente::testeVelocidade()
{
	if (velocidade) {
		velocidade->parar = true;
	}
	auto v = std::make_shared<TesteVelocidade>();
	velocidade = v;
	uploadMbps = downloadMbps = pingMs = 0;
	chipPing->setText(t("…"));
	chipDown->setText(t("—"));
	chipUp->setText(t("—"));
	velocTitulo->setText(t("Testando a sua internet…"));
	velocDica->setText(t("Medindo o ping (o tempo de resposta)…"));
	velocimetro->setFase(Velocimetro::Ping);
	irPara(paginas, P_VELOCIDADE);
	std::thread([v] {
		// internet muito rápida termina a fase em 2 s: o resultado fica um pouco na tela antes da próxima
		auto segurar = [&v](std::chrono::steady_clock::time_point ini) {
			while (!v->parar.load() && segundosDesde(ini) < 3.6) {
				std::this_thread::sleep_for(std::chrono::milliseconds(50));
			}
		};
		v->ping = medirPing(*v);
		v->fase = 1;
		auto ini = std::chrono::steady_clock::now();
		v->down = v->parar.load() ? 0 : medirDownload(*v);
		segurar(ini);
		v->fase = 2;
		ini = std::chrono::steady_clock::now();
		v->up = v->parar.load() ? 0 : medirUpload(*v);
		segurar(ini);
		v->fase = 3;
	}).detach();
	auto amostras = std::make_shared<std::deque<std::pair<double, long long>>>();
	auto faseVista = std::make_shared<int>(0);
	auto inicioFase = std::make_shared<double>(0);
	auto t0 = std::chrono::steady_clock::now();
	if (!relogioVelocidade) {
		relogioVelocidade = new QTimer(this);
		relogioVelocidade->setInterval(100);
	}
	relogioVelocidade->disconnect();
	connect(relogioVelocidade, &QTimer::timeout, this, [this, v, amostras, faseVista, inicioFase, t0] {
		if (v != velocidade) {
			return;
		}
		int f = v->fase.load();
		double agora = segundosDesde(t0);
		if (f != *faseVista) {
			amostras->clear();
			*inicioFase = agora;
			if (f >= 1 && *faseVista < 1) {
				double p = v->ping.load();
				chipPing->setText(p > 0 ? t("%1 <span style='font-size:12px;color:#8fa39a'>ms</span>").arg((int)std::round(p)) : t("—"));
				chipDown->setText(t("…"));
				velocimetro->setFase(Velocimetro::Download);
				velocDica->setText(t("Medindo o download (o que você recebe)…"));
			}
			if (f >= 2 && *faseVista < 2) {
				chipDown->setText(valorMbps(v->down.load()));
				chipUp->setText(t("…"));
				velocimetro->setFase(Velocimetro::Upload);
				velocDica->setText(t("Medindo o upload (o que você envia: é o que a live usa)…"));
			}
			*faseVista = f;
			if (f >= 3) {
				relogioVelocidade->stop();
				uploadMbps = v->up.load();
				downloadMbps = v->down.load();
				pingMs = v->ping.load();
				// só para testes: simula outra internet (ex.: NAVECAST_TESTE_UPLOAD=12)
				QByteArray simula = qgetenv("NAVECAST_TESTE_UPLOAD");
				if (!simula.isEmpty()) {
					uploadMbps = simula.toDouble();
					blog(LOG_INFO, "[NaveCast Studio] assistente: upload simulado para teste: %.1f Mbps", uploadMbps);
				}
				chipUp->setText(valorMbps(uploadMbps));
				velocimetro->setFase(Velocimetro::Pronto);
				velocimetro->setValor(uploadMbps);
				bool ok = uploadMbps > 0.05;
				velocTitulo->setText(ok ? t("Internet medida!") : t("Não deu para medir a internet"));
				velocDica->setText(ok ? t("Para não travar, a live vai usar no máximo 70% do seu upload: %1 Mbps.")
								.arg(mbps(uploadMbps * FOLGA_INTERNET))
						      : t("Sem conexão com o servidor de teste agora. Seguimos com a taxa da tabela; no fim, dá para "
							  "medir de novo."));
				blog(LOG_INFO, "[NaveCast Studio] assistente: internet: ping %.0f ms, download %.1f Mbps, upload %.1f Mbps", pingMs,
				     downloadMbps, uploadMbps);
				QTimer::singleShot(ok ? 2200 : 3000, this, [this, v] {
					if (v == velocidade && !cancelado) {
						continuarAnalise();
					}
				});
				return;
			}
		}
		double pronto = f == 1 ? v->down.load() : f == 2 ? v->up.load() : 0;
		if (pronto > 0.05) {
			// a fase já tem o resultado (segurando na tela)
			velocimetro->setValor(pronto);
			(f == 1 ? chipDown : chipUp)->setText(valorMbps(pronto));
		} else if ((f == 1 || f == 2) && agora - *inicioFase >= 0.8) {
			long long b = v->bytes.load();
			amostras->push_back({agora, b});
			while (amostras->size() > 2 && agora - amostras->front().first > 1.2) {
				amostras->pop_front();
			}
			if (amostras->size() >= 2) {
				double dt = agora - amostras->front().first;
				long long db = b - amostras->front().second;
				if (dt > 0.15 && db >= 0) {
					velocimetro->setValor((double)db * 8.0 / dt / 1e6);
				}
			}
		}
	});
	relogioVelocidade->start();
}

// ---------------- 5. análise do PC ----------------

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

// internet: mede de novo (teste de velocidade) ou usa a medida de agora há pouco;
// hardware: lê processador, memória, placa e programas (senão vai direto ao teste de gravação)
void NaveAssistente::comecarAnalise(bool internet, bool hardware)
{
	if (obs_frontend_streaming_active() || obs_frontend_recording_active()) {
		irPara(paginas, P_BOAS);
		return;
	}
	cancelado = false;
	compartilhar = false;
	temPlano = false;
	maxPc = -1;
	lerHardware = hardware || info.processador.empty();
	if (lerHardware) {
		info = InfoPC();
	}
	if (internet || uploadMbps <= 0.05) {
		testeVelocidade();
	} else {
		continuarAnalise();
	}
}

void NaveAssistente::continuarAnalise()
{
	limpar(listaEtapas);
	carregador->setPronto(false);
	analiseDica->setText(t("Não feche o OBS. Isso leva cerca de 1 minuto."));
	irPara(paginas, P_ANALISE);
	novaEtapa(t("Internet"));
	if (uploadMbps > 0.05) {
		fimEtapa(t("↓ %1 · ↑ %2 Mbps").arg(mbps(downloadMbps)).arg(mbps(uploadMbps)), uploadMbps >= 6);
	} else {
		fimEtapa(t("não medida"), false);
	}
	if (lerHardware) {
		QTimer::singleShot(400, this, [this] { etapaProcessador(); });
	} else {
		escolherCodificador();
		QTimer::singleShot(400, this, [this] { etapaGravacao(); });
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

// ---------------- teste da live e da gravação (o que o PC aguenta) ----------------
// Como o assistente do próprio OBS: muda a resolução, desenha um chuvisco (difícil de comprimir) por cima
// da cena e liga, AO MESMO TEMPO, os codificadores que a live vai usar (um por taxa de plataforma) e o da
// gravação (12.000 kbps), mandando tudo para lugar nenhum ("null_output"): nenhum arquivo é salvo e nada
// vai para a internet. Se perder quadros, o PC não aguenta aquela qualidade.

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
	novaEtapa(t("Testando a live e a gravação ao mesmo tempo…"));
	analiseDica->setText(t("A tela do OBS mostra um chuvisco durante o teste: é normal. O teste não salva nada no seu PC."));
	testando = true;
	// começa na melhor qualidade que a internet comporta (acima disso não adianta o PC aguentar)
	testeInicio = testeIndice = planejar(0).qualidade;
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

void NaveAssistente::falhaNoTeste(QLabel *linha)
{
	const Qualidade &q = QUALIDADES[testeIndice];
	linha->setText(t("      %1 — não deu para testar").arg(t(q.nome)));
	maxPc = testeIndice;
	encerrarTeste(true);
	testando = false;
	fimEtapa(t("não deu para testar"), false);
	decidir();
}

void NaveAssistente::testarQualidade()
{
	if (cancelado) {
		return;
	}
	const Qualidade &q = QUALIDADES[testeIndice];
	std::vector<int> taxas = codificadoresNoTier(testeIndice);
	int nLive = (int)taxas.size() - 1;
	auto linha = rotulo(t("      %1 · live (%2) + gravação …")
				    .arg(t(q.nome))
				    .arg(nLive == 1 ? t("1 codificador") : t("%1 codificadores").arg(nLive)),
			    "aEtapaFeita");
	listaEtapas->addWidget(linha);
	linhasTeste.push_back(linha);
	analiseTitulo->setText(t("Testando a live e a gravação em %1…").arg(t(q.nome)));

	struct obs_video_info ovi;
	if (!obs_get_video_info(&ovi)) {
		falhaNoTeste(linha);
		return;
	}
	ovi.base_width = ovi.output_width = q.cx;
	ovi.base_height = ovi.output_height = q.cy;
	ovi.fps_num = q.fps;
	ovi.fps_den = 1;
	int r = obs_reset_video(&ovi);
	if (r != OBS_VIDEO_SUCCESS) {
		blog(LOG_WARNING, "[NaveCast Studio] assistente: não deu para mudar o vídeo para o teste (%d)", r);
		falhaNoTeste(linha);
		return;
	}
	obs_data_t *as = obs_data_create();
	obs_data_set_int(as, "bitrate", AUDIO_KBPS);
	audioTeste = obs_audio_encoder_create("ffmpeg_aac", "nave-assistente-audio", as, 0, nullptr);
	obs_data_release(as);
	bool ok = audioTeste != nullptr;
	if (ok) {
		obs_encoder_set_audio(audioTeste, obs_get_audio());
	}
	for (size_t k = 0; ok && k < taxas.size(); k++) {
		obs_data_t *vs = configuracaoCodificador(taxas[k]);
		std::string nomeV = "nave-assistente-video-" + std::to_string(k);
		obs_encoder_t *ve = obs_video_encoder_create(encoderId.c_str(), nomeV.c_str(), vs, nullptr);
		obs_data_release(vs);
		std::string nomeS = "nave-assistente-teste-" + std::to_string(k);
		obs_output_t *o = obs_output_create("null_output", nomeS.c_str(), nullptr, nullptr);
		if (ve) {
			videosTeste.push_back(ve);
		}
		if (o) {
			saidasTeste.push_back(o);
		}
		if (!ve || !o) {
			ok = false;
			break;
		}
		obs_encoder_set_video(ve, obs_get_video());
		obs_output_set_video_encoder(o, ve);
		obs_output_set_audio_encoder(o, audioTeste, 0);
		ok = obs_output_start(o);
	}
	if (!ok) {
		blog(LOG_WARNING, "[NaveCast Studio] assistente: o codificador %s não abriu %d ao mesmo tempo no teste", encoderId.c_str(),
		     (int)taxas.size());
		encerrarTeste(false);
		linha->deleteLater();
		linhasTeste.pop_back();
		if (taxas.size() > 2 && !compartilhar) {
			// a placa não abre tantos codificadores juntos: as plataformas passam a dividir o da principal
			compartilhar = true;
			QTimer::singleShot(300, this, [this] { testarQualidade(); });
			return;
		}
		if (encoderSimples != "x264") {
			// o codificador da placa não abriu: segue com o processador (x264)
			encoderId = "obs_x264";
			encoderSimples = "x264";
			encoderNome = "x264 (processador)";
			compartilhar = false;
			QTimer::singleShot(300, this, [this] { testarQualidade(); });
			return;
		}
		auto nova = rotulo(t("      %1 …").arg(t(q.nome)), "aEtapaFeita");
		listaEtapas->addWidget(nova);
		linhasTeste.push_back(nova);
		falhaNoTeste(nova);
		return;
	}
	QTimer::singleShot(1500, this, [this] {
		if (cancelado) {
			return;
		}
		pulados0 = video_output_get_skipped_frames(obs_get_video());
		atrasados0 = obs_get_lagged_frames();
		quadros0.clear();
		for (auto o : saidasTeste) {
			quadros0.push_back(obs_output_get_total_frames(o));
		}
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
	double esperado = q.fps * 4.0;
	double perdidos = (double)pulados + (double)atrasados;
	// cada codificador precisa ter entregado os quadros (se um não dá conta, fica para trás)
	int menor = INT_MAX;
	bool contou = false;
	for (size_t k = 0; k < saidasTeste.size() && k < quadros0.size(); k++) {
		int d = obs_output_get_total_frames(saidasTeste[k]) - quadros0[k];
		contou = contou || d > 0;
		menor = std::min(menor, d);
	}
	if (contou) {
		perdidos = std::max(perdidos, esperado - menor);
	}
	bool passou = perdidos <= std::max(3.0, esperado * 0.04);
	blog(LOG_INFO, "[NaveCast Studio] assistente: teste %s com %d x %s: %.0f de %.0f quadros perdidos -> %s", q.nome,
	     (int)saidasTeste.size(), encoderId.c_str(), perdidos, esperado, passou ? "aguenta" : "não aguenta");
	QLabel *linha = linhasTeste.back();
	linha->setText(passou ? t("      ✓ %1 — aguenta (live + gravação)").arg(t(q.nome)) : t("      ✗ %1 — perdeu quadros").arg(t(q.nome)));
	linha->setStyleSheet(passou ? "color: #1fffa9;" : "color: #ffcf6b;");
	encerrarTeste(false);
	if (passou || testeIndice == N_QUALIDADES - 1) {
		maxPc = testeIndice;
		encerrarTeste(true);
		fimEtapa(passou ? t("aguenta %1").arg(t(QUALIDADES[maxPc].nome)) : t("no limite: %1").arg(t(QUALIDADES[maxPc].nome)), passou);
		testando = false;
		QTimer::singleShot(500, this, [this] { decidir(); });
		return;
	}
	testeIndice++;
	QTimer::singleShot(400, this, [this] { testarQualidade(); });
}

void NaveAssistente::encerrarTeste(bool restaurarVideo)
{
	for (auto o : saidasTeste) {
		obs_output_force_stop(o);
		obs_output_release(o);
	}
	saidasTeste.clear();
	for (auto e : videosTeste) {
		obs_encoder_release(e);
	}
	videosTeste.clear();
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

// ---------------- decisão ----------------

static QString listaNomes(const QStringList &l)
{
	if (l.size() <= 1) {
		return l.join("");
	}
	return QStringList(l.mid(0, l.size() - 1)).join(", ") + QString::fromUtf8(" e ") + l.last();
}

QString NaveAssistente::nomeDe(const Escolha &e) const
{
	const PlataformaDef &d = PLATAFORMAS[e.def];
	return strcmp(d.id, "rtmp") == 0 && !e.nome.empty() ? QString::fromStdString(e.nome) : t(d.nome);
}

void NaveAssistente::decidir()
{
	if (maxPc < 0) {
		maxPc = N_QUALIDADES - 1;
	}
	plano = planejar(maxPc);
	temPlano = true;
	bool medido = uploadMbps > 0.05;
	if (medido && plano.estado != 2 && maxPc == testeInicio && testeInicio > 0) {
		// o PC aguentou de primeira a melhor qualidade que a internet comporta: quem limitou foi a internet
		plano.netLimitou = true;
		marcarMinimo(plano);
	}
	const Qualidade &q = QUALIDADES[plano.qualidade];
	int ativas = 0;
	for (auto &e : escolhas) {
		ativas += e.ativa ? 1 : 0;
	}
	int n = ativas + plano.outras;
	QString plats = n == 1 ? t("1 plataforma") : t("%1 plataformas").arg(n);
	bool pcLimitou = maxPc > testeInicio; // o PC não aguentou a qualidade que a internet permitia
	QString texto;
	if (plano.estado == 2) {
		texto = t("A mais leve, para tentar manter a live no ar.");
	} else if (pcLimitou) {
		texto = t("O máximo que o seu PC aguenta com a live e a gravação juntas.");
	} else if (!medido) {
		texto = t("A internet não foi medida: usamos a taxa padrão.");
	} else if (plano.qualidade == 0) {
		texto = t("Qualidade máxima: o seu PC e a sua internet dão conta.");
	} else {
		texto = t("O máximo que a sua internet aguenta para %1.").arg(plats);
	}
	if (medido && plano.estado != 2 && plano.cabem < n + 3) {
		texto += t(" Cabem até <b>%1 %2</b> nesta qualidade.")
				 .arg(std::max(1, plano.cabem))
				 .arg(plano.cabem <= 1 ? t("plataforma") : t("plataformas"));
	}
	resumoQualidade->setText(t(q.nome));
	resumoTexto->setText(texto);

	// o aviso colorido
	QString aviso;
	const char *idAviso = "aAvisoVerde";
	QStringList noMinimo;
	for (size_t i = 0; i < escolhas.size(); i++) {
		if (naMinima(plano, escolhas[i], i)) {
			noMinimo << t("<b>%1</b>").arg(nomeDe(escolhas[i]).toHtmlEscaped());
		}
	}
	QString maisQualidade = n > 1 ? t("Para melhorar, desmarque uma plataforma e clique em <b>Testar novamente</b>.")
				      : t("Para melhorar, só com mais upload (internet por cabo ajuda).");
	if (plano.estado == 2) {
		idAviso = "aAvisoVermelho";
		QString cabe = plano.cabemMinimo >= 1 ? t("Cabem até <b>%1</b>.")
								 .arg(plano.cabemMinimo == 1 ? t("1 plataforma") : t("%1 plataformas").arg(plano.cabemMinimo))
						      : t("Para a live não travar, o upload precisa de pelo menos 6 Mbps.");
		aviso = t("<b>⛔ Upload muito baixo.</b> Com %1 Mbps, não cabe a taxa mínima em %2: a live vai travar ou perder "
			  "qualidade. Use internet por cabo ou desmarque plataformas e clique em <b>Testar novamente</b>. %3")
				.arg(mbps(uploadMbps))
				.arg(plats)
				.arg(cabe);
	} else if (!medido) {
		idAviso = "aAvisoAmarelo";
		aviso = t("<b>⚠ Internet não medida.</b> Clique em <b>Testar novamente</b> para medir.");
	} else if (plano.minimo) {
		idAviso = "aAvisoAmarelo";
		aviso = t("<b>⚠ Taxa mínima aplicada</b> em %1, por causa da internet. Funciona, com menos nitidez. %2")
				.arg(listaNomes(noMinimo))
				.arg(maisQualidade);
	} else if (plano.netLimitou) {
		idAviso = "aAvisoAmarelo";
		aviso = t("<b>⚠ A internet limitou a qualidade.</b> %1").arg(maisQualidade);
	} else {
		aviso = t("<b>✓ Tudo certo.</b> A sua internet dá conta com folga.");
	}
	resumoAviso->setObjectName(idAviso);
	resumoAviso->style()->unpolish(resumoAviso);
	resumoAviso->style()->polish(resumoAviso);
	resumoAvisoTexto->setText(aviso);

	QString placa = info.placas.empty() ? t("não encontrada") : QString::fromStdString(info.placas.front().nome).toHtmlEscaped();
	QString internet = medido ? t("↓ %1 Mbps · ↑ %2 Mbps%3 (a live usa até %4 Mbps)")
					    .arg(mbps(downloadMbps))
					    .arg(mbps(uploadMbps))
					    .arg(pingMs > 0 ? t(" · ping %1 ms").arg((int)std::round(pingMs)) : QString())
					    .arg(mbps(uploadMbps * FOLGA_INTERNET))
				  : t("não medida");
	QString codif = t("%1 · CBR · áudio %2 kbps%3")
				.arg(t(encoderNome.c_str()))
				.arg(AUDIO_KBPS)
				.arg(plano.compartilhado ? t(" · um codificador para todas as plataformas") : QString());
	if (!info.processador.empty()) {
		resumoPc->setText(t("<b>Processador:</b> %1<br><b>Memória:</b> %2<br><b>Placa de vídeo:</b> %3<br><b>Codificador:</b> %4<br>"
				    "<b>Internet:</b> %5")
					  .arg(QString::fromStdString(info.processador).toHtmlEscaped())
					  .arg(gb(info.memoriaTotalMB))
					  .arg(placa)
					  .arg(codif)
					  .arg(internet));
	} else {
		resumoPc->setText(t("<b>Codificador:</b> %1<br><b>Internet:</b> %2").arg(codif).arg(internet));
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
	if (info.processador.empty() || !lerHardware) {
		resumoPesados->setVisible(false);
	} else if (!nomes.isEmpty()) {
		resumoPesados->setText(t("⚠ %1 feche antes da live: %2.")
					       .arg(ocupado ? t("PC ocupado:") : t("Pesando no PC,"))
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
	QString log;
	for (size_t i = 0; i < escolhas.size(); i++) {
		log += QString::fromUtf8(PLATAFORMAS[escolhas[i].def].id) + "=" + QString::number(plano.kbps[i]) + " ";
	}
	blog(LOG_INFO, "[NaveCast Studio] assistente: plano %s, estado %d, %s(PC até %s, internet até %s)", q.nome, plano.estado,
	     log.toUtf8().constData(), QUALIDADES[maxPc].nome, QUALIDADES[testeInicio].nome);
	QTimer::singleShot(900, this, [this] { irPara(paginas, P_RESULTADO); });
}

// ---------------- 6. resultado ----------------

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
	rolagem->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
	l->addWidget(rotulo(t("A melhor configuração para você"), "aTitulo"));
	auto destaque = new QFrame;
	destaque->setObjectName("aCartaoDestaque");
	auto dl = new QVBoxLayout(destaque);
	dl->setContentsMargins(20, 16, 20, 16);
	resumoQualidade = rotulo("", "aQualidade");
	dl->addWidget(resumoQualidade);
	resumoTexto = rotulo("", "aTexto");
	dl->addWidget(resumoTexto);
	l->addWidget(destaque);
	resumoAviso = new QFrame;
	resumoAviso->setObjectName("aAvisoVerde");
	auto al = new QVBoxLayout(resumoAviso);
	al->setContentsMargins(16, 12, 16, 12);
	resumoAvisoTexto = rotulo("", "aTexto");
	al->addWidget(resumoAvisoTexto);
	l->addWidget(resumoAviso);
	// a taxa de cada plataforma (dá para desmarcar e testar de novo)
	auto cartaoP = new QFrame;
	cartaoP->setObjectName("aCartao");
	auto pl = new QVBoxLayout(cartaoP);
	pl->setContentsMargins(18, 12, 18, 14);
	pl->setSpacing(8);
	resumoPlataformas = rotulo(t("<b>Taxa de bits de cada plataforma</b>"), "aTexto");
	pl->addWidget(resumoPlataformas);
	listaAtivas = new QVBoxLayout;
	listaAtivas->setSpacing(6);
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
	connect(refazer, &QPushButton::clicked, this, [this] { comecarAnalise(true, true); });
	connect(botaoTestarDeNovo, &QPushButton::clicked, this, [this] {
		// mesma internet (medida agora há pouco), só refaz o teste do PC com as plataformas marcadas
		comecarAnalise(uploadMbps <= 0.05, false);
	});
	connect(confirmar, &QPushButton::clicked, this, [this] {
		gravarSaidasExtras();
		aplicar();
		depoisDoResultado();
	});
	return w;
}

// uma linha da lista: logo, nome, observação e a taxa
static QWidget *linhaTaxa(QWidget *dono, const QPixmap &logo, const QString &nome, const QString &nota, const QString &taxa,
			  const QString &corTaxa, QLabel **rotLogo = nullptr, QLabel **rotNota = nullptr, QLabel **rotTaxa = nullptr)
{
	Q_UNUSED(dono);
	auto w = new QWidget;
	auto h = new QHBoxLayout(w);
	h->setContentsMargins(12, 6, 16, 6);
	h->setSpacing(12);
	auto lg = new QLabel;
	lg->setPixmap(logo);
	lg->setFixedSize(34, 34);
	lg->setAlignment(Qt::AlignCenter);
	lg->setAttribute(Qt::WA_TransparentForMouseEvents);
	h->addWidget(lg);
	auto txt = new QVBoxLayout;
	txt->setSpacing(1);
	auto nm = rotulo(nome, "aTexto", false);
	nm->setAttribute(Qt::WA_TransparentForMouseEvents);
	auto nt = rotulo(nota, "aDica");
	nt->setAttribute(Qt::WA_TransparentForMouseEvents);
	txt->addWidget(nm);
	txt->addWidget(nt);
	h->addLayout(txt, 1);
	auto kb = rotulo(taxa, "aKbps", false);
	kb->setAttribute(Qt::WA_TransparentForMouseEvents);
	kb->setStyleSheet(t("color: %1;").arg(corTaxa));
	h->addWidget(kb, 0, Qt::AlignVCenter | Qt::AlignRight);
	if (rotLogo) {
		*rotLogo = lg;
	}
	if (rotNota) {
		*rotNota = nt;
	}
	if (rotTaxa) {
		*rotTaxa = kb;
	}
	return w;
}

void NaveAssistente::montarAtivas()
{
	limpar(listaAtivas);
	botaoTestarDeNovo->setEnabled(uploadMbps <= 0.05);
	const char *VERDE = "#1fffa9", *AMARELO = "#ffb020", *VERMELHO = "#ff5c5c";
	if (escolhas.empty()) {
		resumoPlataformas->setText(t("<b>Taxa de bits</b> · nenhuma plataforma escolhida agora (dá para configurar depois pelo botão "
					     "<b>Plataformas</b> no painel NaveCast Studio)."));
		botaoTestarDeNovo->setVisible(false);
		listaAtivas->addWidget(linhaTaxa(this, QPixmap(":/aitum/media/stream.svg").scaled(30, 30, Qt::KeepAspectRatio, Qt::SmoothTransformation),
						 t("<b>Transmissão do OBS</b>"), t("a live principal, na plataforma que estiver nas configurações"),
						 kbpsTxt(plano.kbpsOutras), plano.estado == 2 ? VERMELHO : VERDE));
	} else {
		resumoPlataformas->setText(t("<b>Taxa de cada plataforma</b> · clique para tirar uma:"));
		botaoTestarDeNovo->setVisible(true);
	}
	for (size_t i = 0; i < escolhas.size(); i++) {
		Escolha &e = escolhas[i];
		const PlataformaDef &d = PLATAFORMAS[e.def];
		int k = i < plano.kbps.size() ? plano.kbps[i] : 0;
		int ideal = idealDe(d, plano.qualidade);
		QString nota;
		const char *cor = VERDE;
		if (!e.ativa) {
			nota = t("fora desta live");
		} else if (plano.estado == 2) {
			nota = t("abaixo da mínima: a live vai sofrer");
			cor = VERMELHO;
		} else if (naMinima(plano, e, i)) {
			nota = t("mínima, por causa da internet");
			cor = AMARELO;
		} else if (k < ideal && plano.compartilhado) {
			nota = t("mesma taxa das outras");
		} else if (k < ideal) {
			nota = t("o máximo que cabe (ideal: %1)").arg(kbpsTxt(ideal));
		} else {
			nota = t(d.nota);
		}
		QString nome = t("<b>%1</b>%2").arg(nomeDe(e).toHtmlEscaped()).arg(e.principal ? t(" <span style='color:#1fffa9'>· principal</span>") : QString());
		auto b = botao("", "aOpcao");
		b->setCheckable(true);
		b->setChecked(e.ativa);
		b->setMinimumHeight(56);
		if (e.principal) {
			b->setAttribute(Qt::WA_TransparentForMouseEvents); // a principal fica sempre (sem ficar cinza)
			b->setCursor(Qt::ArrowCursor);
		}
		auto lay = new QVBoxLayout(b);
		lay->setContentsMargins(0, 0, 0, 0);
		QLabel *lg = nullptr, *nt = nullptr, *kb = nullptr;
		auto conteudo = linhaTaxa(this, logoPlataforma(d, 32, !e.ativa), nome, nota, e.ativa ? kbpsTxt(k) : t("—"), t(cor), &lg, &nt, &kb);
		conteudo->setAttribute(Qt::WA_TransparentForMouseEvents);
		lay->addWidget(conteudo);
		if (e.principal) {
			b->setToolTip(t("A principal fica sempre (para trocar, use o botão Plataformas no painel)."));
		}
		connect(b, &QPushButton::clicked, this, [this, i, lg, nt, kb](bool marcado) {
			escolhas[i].ativa = marcado;
			lg->setPixmap(logoPlataforma(PLATAFORMAS[escolhas[i].def], 32, !marcado));
			nt->setText(marcado ? t("de volta: clique em Testar novamente") : t("fora: clique em Testar novamente"));
			kb->setText(t("—"));
			botaoTestarDeNovo->setEnabled(true);
		});
		listaAtivas->addWidget(b);
	}
	int extras = navecast_contar_saidas(false);
	if (extras) {
		listaAtivas->addWidget(rotulo(t("+ %1 saída(s) que você criou no NaveCast Studio (contam na internet com %2).")
						      .arg(extras)
						      .arg(kbpsTxt(plano.kbpsOutras)),
					      "aDica"));
	}
	// a gravação
	auto sep = new QFrame;
	sep->setFixedHeight(1);
	sep->setStyleSheet("background: #1f2b26;");
	listaAtivas->addWidget(sep);
	QPixmap rec(64, 64);
	rec.fill(Qt::transparent);
	{
		QPainter p(&rec);
		p.setRenderHint(QPainter::Antialiasing);
		p.setPen(QPen(QColor(255, 92, 92), 5));
		p.setBrush(Qt::NoBrush);
		p.drawEllipse(QPointF(32, 32), 26, 26);
		p.setPen(Qt::NoPen);
		p.setBrush(QColor(255, 92, 92));
		p.drawEllipse(QPointF(32, 32), 14, 14);
	}
	listaAtivas->addWidget(linhaTaxa(this, rec.scaled(28, 28, Qt::KeepAspectRatio, Qt::SmoothTransformation), t("<b>Gravação</b>"),
					 t("só quando você grava · não usa a internet"),
					 kbpsTxt(GRAVACAO_KBPS), t(VERDE)));
}

// ---------------- aplicar no OBS ----------------

static void salvarNoPerfil(const char *arquivo, obs_data_t *d)
{
	char *pasta = obs_frontend_get_current_profile_path();
	if (!pasta) {
		return;
	}
	std::string c = std::string(pasta) + "/" + arquivo;
	bfree(pasta);
	obs_data_save_json_safe(d, c.c_str(), "tmp", "bak");
}

void NaveAssistente::aplicar()
{
	config_t *c = obs_frontend_get_profile_config();
	if (!c) {
		return;
	}
	const Qualidade &q = QUALIDADES[plano.qualidade];
	int principal = kbpsPrincipal();
	if (principal <= 0) {
		principal = q.kbps;
	}
	// a pasta das gravações que já estava (do modo Simples ou do Avançado)
	std::string pasta;
	if (config_has_user_value(c, "AdvOut", "RecFilePath")) {
		pasta = config_get_string(c, "AdvOut", "RecFilePath");
	}
	if (pasta.empty() && config_has_user_value(c, "SimpleOutput", "FilePath")) {
		pasta = config_get_string(c, "SimpleOutput", "FilePath");
	}
	// modo Avançado: a live com a taxa da principal e a gravação com 12.000 kbps, no mesmo codificador
	config_set_string(c, "Output", "Mode", "Advanced");
	config_set_string(c, "AdvOut", "Encoder", encoderId.c_str());
	config_set_string(c, "AdvOut", "RecEncoder", encoderId.c_str());
	config_set_string(c, "AdvOut", "AudioEncoder", "ffmpeg_aac");
	config_set_string(c, "AdvOut", "RecAudioEncoder", "ffmpeg_aac");
	config_set_string(c, "AdvOut", "RecType", "Standard");
	config_set_string(c, "AdvOut", "RecFormat2", "hybrid_mp4");
	config_set_bool(c, "AdvOut", "Rescale", false);
	config_set_bool(c, "AdvOut", "RecRescale", false);
	config_set_int(c, "AdvOut", "TrackIndex", 1);
	config_set_int(c, "AdvOut", "RecTracks", 1);
	config_set_int(c, "AdvOut", "Track1Bitrate", AUDIO_KBPS);
	if (!pasta.empty()) {
		config_set_string(c, "AdvOut", "RecFilePath", pasta.c_str());
	}
	// o modo Simples fica parecido, para quem voltar para ele
	config_set_string(c, "SimpleOutput", "StreamEncoder", encoderSimples.c_str());
	config_set_string(c, "SimpleOutput", "RecEncoder", encoderSimples.c_str());
	config_set_int(c, "SimpleOutput", "VBitrate", principal);
	config_set_int(c, "SimpleOutput", "ABitrate", AUDIO_KBPS);
	config_set_string(c, "SimpleOutput", "RecFormat2", "hybrid_mp4");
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
	obs_data_t *live = configuracaoCodificador(principal);
	salvarNoPerfil("streamEncoder.json", live);
	obs_data_release(live);
	obs_data_t *grav = configuracaoCodificador(GRAVACAO_KBPS);
	salvarNoPerfil("recordEncoder.json", grav);
	obs_data_release(grav);
	obs_frontend_reset_video();
	reiniciarSaidas();
	salvar(true);
	// o perfil foi recarregado: a configuração antiga não vale mais (pega a nova)
	c = obs_frontend_get_profile_config();
	const char *p = c ? config_get_string(c, "AdvOut", "RecFilePath") : nullptr;
	pastaEscolhida = QDir::toNativeSeparators(QString::fromUtf8(p ? p : ""));
	pastaRotulo->setText(pastaEscolhida.isEmpty() ? t("Nenhuma pasta escolhida") : t("📁 <b>%1</b>").arg(pastaEscolhida.toHtmlEscaped()));
	blog(LOG_INFO, "[NaveCast Studio] assistente aplicou: %s, live principal %d kbps, gravação %d kbps, %s (%ux%u), %d plataforma(s)",
	     q.nome, principal, GRAVACAO_KBPS, encoderId.c_str(), ox, oy, plataformasAtivas());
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
	l->addWidget(rotulo(t("Opcional: só se você quiser gravar o episódio."), "aSub"));
	auto cartao = new QFrame;
	cartao->setObjectName("aCartao");
	auto cl = new QHBoxLayout(cartao);
	cl->setContentsMargins(18, 14, 18, 14);
	pastaRotulo = rotulo("", "aTexto");
	cl->addWidget(pastaRotulo, 1);
	auto trocar = botao(t("Escolher pasta…"), "aSecundario");
	cl->addWidget(trocar);
	l->addWidget(cartao);
	l->addWidget(rotulo(t("Alta qualidade (12.000 kbps, MP4). Não usa a internet."), "aDica"));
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

// ---------------- 7. orientações: uma tela por plataforma ----------------

QWidget *NaveAssistente::paginaOrientacoes()
{
	auto w = new QWidget;
	auto fora = new QVBoxLayout(w);
	fora->setContentsMargins(0, 0, 0, 0);
	fora->setSpacing(10);
	orientContador = rotulo("", "aSelo", false);
	fora->addWidget(orientContador, 0, Qt::AlignLeft);
	auto dentro = new QWidget;
	listaOrientacoes = new QVBoxLayout(dentro);
	listaOrientacoes->setContentsMargins(0, 0, 0, 0);
	listaOrientacoes->setSpacing(14);
	fora->addWidget(dentro, 1);
	auto linha = new QHBoxLayout;
	orientVoltar = botao(t("Voltar"), "aSecundario");
	orientProximo = botao(t("Próximo"), "aPrincipal");
	linha->addWidget(orientVoltar);
	linha->addStretch(1);
	linha->addWidget(orientProximo);
	fora->addLayout(linha);
	connect(orientVoltar, &QPushButton::clicked, this, [this] { mostrarOrientacao(orientIdx - 1); });
	connect(orientProximo, &QPushButton::clicked, this, [this] {
		if (orientIdx + 1 < orientTotal) {
			mostrarOrientacao(orientIdx + 1);
		} else {
			if (modo != Reanalisar) {
				visual::mostrarCompleto();
			}
			close();
		}
	});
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
	orientIdx = 0;
	orientTotal = 1;
	for (auto &e : escolhas) {
		orientTotal += e.ativa ? 1 : 0;
	}
	mostrarOrientacao(0);
}

void NaveAssistente::mostrarOrientacao(int i)
{
	orientIdx = std::max(0, std::min(orientTotal - 1, i));
	limpar(listaOrientacoes);
	orientVoltar->setVisible(orientIdx > 0);
	bool ultima = orientIdx == orientTotal - 1;
	orientProximo->setText(ultima ? t("Concluir ✓") : t("Próximo"));
	orientContador->setText(ultima ? t("Tudo pronto") : t("Plataforma %1 de %2").arg(orientIdx + 1).arg(orientTotal - 1));
	listaOrientacoes->addStretch(1);
	if (ultima) {
		auto anim = new CarregadorNave;
		anim->setPronto(true);
		listaOrientacoes->addWidget(anim, 0, Qt::AlignHCenter);
		auto tit = rotulo(t("Tudo pronto!"), "aTitulo");
		tit->setAlignment(Qt::AlignCenter);
		listaOrientacoes->addWidget(tit);
		auto txt = rotulo(t("Para começar, clique em <b>Iniciar live</b> no estúdio (ou em <b>Iniciar transmissão</b> no OBS)."), "aSub");
		txt->setAlignment(Qt::AlignCenter);
		listaOrientacoes->addWidget(txt);
		auto cartao = new QFrame;
		cartao->setObjectName("aCartao");
		auto cl = new QVBoxLayout(cartao);
		cl->setContentsMargins(18, 12, 18, 12);
		cl->setSpacing(6);
		if (modo != Reanalisar) {
			cl->addWidget(rotulo(t("🎛️ Cenas, Fontes e Mixer de áudio ficam encaixados no OBS, como sempre."), "aTexto"));
		}
		cl->addWidget(rotulo(t("🔄 Precisa refazer? No painel <b>NaveCast Studio</b>: <b>Reanalisar</b> ou <b>Plataformas</b>."), "aTexto"));
		listaOrientacoes->addWidget(cartao);
		listaOrientacoes->addStretch(2);
		return;
	}
	// a plataforma desta tela
	const Escolha *esc = nullptr;
	int n = 0;
	for (auto &e : escolhas) {
		if (e.ativa && n++ == orientIdx) {
			esc = &e;
			break;
		}
	}
	if (!esc) {
		return;
	}
	const Escolha &e = *esc;
	const PlataformaDef &d = PLATAFORMAS[e.def];
	auto lg = new QLabel;
	lg->setPixmap(logoPlataforma(d, 72));
	lg->setAlignment(Qt::AlignCenter);
	listaOrientacoes->addWidget(lg, 0, Qt::AlignHCenter);
	auto tit = rotulo(t("%1%2").arg(nomeDe(e).toHtmlEscaped()).arg(e.principal ? t(" <span style='color:#1fffa9'>· principal</span>") : QString()),
			  "aTitulo");
	tit->setAlignment(Qt::AlignCenter);
	listaOrientacoes->addWidget(tit);
	bool contaNoObs = e.principal && e.login && (strcmp(d.id, "youtube") == 0 || strcmp(d.id, "twitch") == 0);
	QString como;
	QString chat;
	QPushButton *acao = nullptr;
	if (strcmp(d.id, "youtube") == 0 && contaNoObs) {
		como = t("Título e miniatura: clique em <b>Gerenciar transmissão</b>, no OBS.");
		chat = t("💬 O chat já fica no OBS, à esquerda.");
		acao = botao(t("Abrir Gerenciar transmissão"), "aSecundario");
		connect(acao, &QPushButton::clicked, this, [url = d.paginaLive] {
			if (!abrirGerenciarTransmissao()) {
				abrirUrl(url);
			}
		});
	} else if (strcmp(d.id, "twitch") == 0 && contaNoObs) {
		como = t("Título e categoria: no <b>Gerenciador de transmissão</b> da Twitch.");
		chat = t("💬 O chat já fica no OBS, à esquerda.");
		acao = botao(t("Abrir o Gerenciador ↗"), "aSecundario");
	} else if (strcmp(d.id, "youtube") == 0) {
		como = t("Título e miniatura: no <b>YouTube Studio</b>, antes de começar.");
		chat = t("💬 Deixe o YouTube Studio aberto para ver o chat.");
		acao = botao(t("Abrir o YouTube Studio ↗"), "aSecundario");
	} else if (strcmp(d.id, "twitch") == 0) {
		como = t("Título e categoria: no <b>Gerenciador de transmissão</b>.");
		chat = t("💬 Deixe o Gerenciador aberto para ver o chat.");
		acao = botao(t("Abrir o Gerenciador ↗"), "aSecundario");
	} else if (strcmp(d.id, "kick") == 0) {
		como = t("Título e categoria: no painel da Kick, em <b>Stream</b>.");
		chat = t("💬 Deixe o painel da Kick aberto para ver o chat.");
		acao = botao(t("Abrir o painel da Kick ↗"), "aSecundario");
	} else if (strcmp(d.id, "facebook") == 0) {
		como = t("Título e onde publicar: no <b>Live Producer</b>.");
		chat = t("💬 Deixe o Live Producer aberto para ver os comentários.");
		acao = botao(t("Abrir o Live Producer ↗"), "aSecundario");
	} else {
		como = t("Título e chat ficam na própria plataforma.");
		chat = t("💬 Deixe a página da live aberta para ver o chat.");
	}
	auto c = rotulo(como, "aSub");
	c->setAlignment(Qt::AlignCenter);
	listaOrientacoes->addWidget(c);
	if (acao) {
		if (!(strcmp(d.id, "youtube") == 0 && contaNoObs)) {
			const char *url = d.paginaLive;
			connect(acao, &QPushButton::clicked, this, [url] { abrirUrl(url); });
		}
		listaOrientacoes->addWidget(acao, 0, Qt::AlignHCenter);
	}
	auto cartao = new QFrame;
	cartao->setObjectName("aCartaoDestaque");
	auto cl = new QVBoxLayout(cartao);
	cl->setContentsMargins(18, 12, 18, 12);
	auto ct = rotulo(chat, "aTexto");
	ct->setAlignment(Qt::AlignCenter);
	cl->addWidget(ct);
	if (!contaNoObs) {
		auto dica = rotulo(t("Até sair o chat simultâneo no painel do Podcast Virtual."), "aDica");
		dica->setAlignment(Qt::AlignCenter);
		cl->addWidget(dica);
	}
	listaOrientacoes->addWidget(cartao);
	listaOrientacoes->addStretch(2);
}
