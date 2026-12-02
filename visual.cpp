// NaveCast Studio — o visual do OBS (login direto, chat encaixado, visual simples).
// Copyright (C) 2026 Estúdios Nave
//
// This program is free software; you can redistribute it and/or modify it under the terms of the
// GNU General Public License as published by the Free Software Foundation; either version 2 of the
// License, or (at your option) any later version.

#include "visual.hpp"

#include <obs-module.h>
#include <obs-frontend-api.h>
#include <util/platform.h>

#include <QAbstractButton>
#include <QAction>
#include <QApplication>
#include <QComboBox>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QEvent>
#include <QListWidget>
#include <QMainWindow>
#include <QPointer>
#include <QPushButton>
#include <QSet>
#include <QTimer>

#include <initializer_list>
#include <memory>

namespace visual {

static QMainWindow *janelaObs()
{
	return static_cast<QMainWindow *>(obs_frontend_get_main_window());
}

static std::string arquivoConfig()
{
	char *c = obs_module_config_path("visual.json");
	std::string s = c ? c : "";
	bfree(c);
	return s;
}

static bool lerSimples()
{
	obs_data_t *d = obs_data_create_from_json_file_safe(arquivoConfig().c_str(), "bak");
	bool v = d && obs_data_get_bool(d, "simples");
	obs_data_release(d);
	return v;
}

static void gravarSimples(bool v)
{
	char *pasta = obs_module_config_path("");
	if (pasta) {
		os_mkdirs(pasta);
		bfree(pasta);
	}
	obs_data_t *d = obs_data_create();
	obs_data_set_bool(d, "simples", v);
	obs_data_save_json_safe(d, arquivoConfig().c_str(), "tmp", "bak");
	obs_data_release(d);
}

bool simplesAtivo()
{
	return lerSimples();
}

static std::function<void()> avisar;
void aoMudar(std::function<void()> f)
{
	avisar = f;
}

// os painéis de montagem do OBS (ficam escondidos no visual simples)
static const char *MONTAGEM[] = {"scenesDock", "sourcesDock", "mixerDock", "transitionsDock"};
// o chat de cada serviço (vai para a esquerda)
static const char *CHATS[] = {"ytChat", "twitchChat"};
// os outros painéis que o login cria (ficam fechados: dá para abrir pelo menu Painéis)
static const char *EXTRAS[] = {"twitchInfo", "twitchStats", "twitchFeed", "youtubeLiveControlPanel"};

// encaixa o chat à esquerda e fecha os extras que acabaram de aparecer soltos (o que a pessoa já
// arrumou do jeito dela fica como está)
static QSet<QString> arrumados;
static void arrumarDocas()
{
	QMainWindow *m = janelaObs();
	if (!m) {
		return;
	}
	for (const char *nome : CHATS) {
		auto d = m->findChild<QDockWidget *>(QString::fromUtf8(nome));
		if (!d || arrumados.contains(nome) || !d->isFloating()) {
			continue;
		}
		arrumados.insert(nome);
		d->setFloating(false);
		m->addDockWidget(Qt::LeftDockWidgetArea, d);
		d->show();
		m->resizeDocks({d}, {320}, Qt::Horizontal);
		blog(LOG_INFO, "[NaveCast Studio] visual: chat '%s' encaixado à esquerda", nome);
	}
	for (const char *nome : EXTRAS) {
		auto d = m->findChild<QDockWidget *>(QString::fromUtf8(nome));
		if (!d || arrumados.contains(nome) || !d->isVisible() || !d->isFloating()) {
			continue;
		}
		arrumados.insert(nome);
		d->setVisible(false); // (close() faz o OBS mostrar o aviso "Fechar janela de painel")
		blog(LOG_INFO, "[NaveCast Studio] visual: painel '%s' fechado (abre pelo menu Painéis)", nome);
	}
}

void vigiarDocas(int segundos)
{
	auto t = new QTimer(qApp);
	auto fim = new int(segundos * 2);
	QObject::connect(t, &QTimer::timeout, t, [t, fim] {
		arrumarDocas();
		if (--*fim <= 0) {
			delete fim;
			t->stop();
			t->deleteLater();
		}
	});
	t->start(500);
}

void aplicarSimples()
{
	QMainWindow *m = janelaObs();
	if (!m) {
		return;
	}
	for (const char *nome : MONTAGEM) {
		if (auto d = m->findChild<QDockWidget *>(QString::fromUtf8(nome))) {
			d->setVisible(false); // esconde sem o aviso do OBS (o menu Painéis mostra de novo)
		}
	}
	// o painel NaveCast à direita, os controles embaixo
	if (auto nave = m->findChild<QDockWidget *>(QStringLiteral("NaveCastStudioDock"))) {
		if (nave->isFloating() || m->dockWidgetArea(nave) != Qt::RightDockWidgetArea) {
			nave->setFloating(false);
			m->addDockWidget(Qt::RightDockWidgetArea, nave);
		}
		nave->show();
	}
	if (auto controles = m->findChild<QDockWidget *>(QStringLiteral("controlsDock"))) {
		controles->show();
	}
	arrumarDocas();
	gravarSimples(true);
	if (avisar) {
		avisar();
	}
	blog(LOG_INFO, "[NaveCast Studio] visual simples: Cenas, Fontes, Mixer e Transições escondidos");
}

void mostrarCompleto()
{
	QMainWindow *m = janelaObs();
	if (!m) {
		return;
	}
	// Cenas, Fontes, Mixer, Transições e Controles visíveis e encaixados embaixo (nada solto pela tela)
	for (const char *nome : {"scenesDock", "sourcesDock", "mixerDock", "transitionsDock", "controlsDock"}) {
		if (auto d = m->findChild<QDockWidget *>(QString::fromUtf8(nome))) {
			if (d->isFloating()) {
				d->setFloating(false);
				m->addDockWidget(Qt::BottomDockWidgetArea, d);
			}
			d->show();
		}
	}
	// o painel NaveCast encaixado à direita
	if (auto nave = m->findChild<QDockWidget *>(QStringLiteral("NaveCastStudioDock"))) {
		if (nave->isFloating()) {
			nave->setFloating(false);
			m->addDockWidget(Qt::RightDockWidgetArea, nave);
		}
		nave->show();
	}
	arrumarDocas();
	gravarSimples(false);
	if (avisar) {
		avisar();
	}
	blog(LOG_INFO, "[NaveCast Studio] visual completo: painéis do OBS de volta");
}

void aoAbrirObs()
{
	// a versão 1.3.0 escondia Cenas, Fontes e Mixer ("visual simples"): agora eles ficam sempre no OBS
	if (lerSimples()) {
		mostrarCompleto();
	}
	// os painéis do login (Twitch) aparecem uns segundos depois da abertura
	vigiarDocas(40);
	// só para testes: dois painéis soltos como os que o login da Twitch cria
	if (!qgetenv("NAVECAST_TESTE_DOCAS").isEmpty()) {
		QMainWindow *m = janelaObs();
		for (const char *nome : {"twitchChat", "twitchInfo"}) {
			auto d = new QDockWidget(QString::fromUtf8(nome), m);
			d->setObjectName(QString::fromUtf8(nome));
			d->setAllowedAreas(Qt::AllDockWidgetAreas);
			m->addDockWidget(Qt::RightDockWidgetArea, d);
			d->setFloating(true);
			d->resize(300, 500);
			d->show();
		}
		vigiarDocas(10);
	}
}

// ---------------- login direto ----------------
// O OBS só faz o login de dentro das Configurações > Transmissão (botão "Conectar conta"). Abrimos as
// Configurações invisíveis, escolhemos o serviço e clicamos no botão por ela: aparece só a janela de
// login do próprio OBS. Terminado o login, confirmamos (OK) e o OBS cria o chat e os outros painéis.

class Invisivel : public QObject {
public:
	using QObject::QObject;

protected:
	bool eventFilter(QObject *o, QEvent *e) override
	{
		if ((e->type() == QEvent::Show || e->type() == QEvent::Polish) && o->isWidgetType() &&
		    o->objectName() == QStringLiteral("OBSBasicSettings")) {
			auto w = static_cast<QWidget *>(o);
			w->setWindowOpacity(0.0);
		}
		return false;
	}
};

static QWidget *ajustesAbertos()
{
	for (QWidget *w : QApplication::topLevelWidgets()) {
		if (w->objectName() == QStringLiteral("OBSBasicSettings") && w->isVisible()) {
			return w;
		}
	}
	return nullptr;
}

static void irParaTransmissao(QWidget *w)
{
	auto lista = w->findChild<QListWidget *>(QStringLiteral("listWidget"));
	if (!lista) {
		return;
	}
	const char *nomeAba = obs_frontend_get_locale_string("Basic.Settings.Stream");
	QString alvo = QString::fromUtf8(nomeAba ? nomeAba : "Stream");
	for (int i = 0; i < lista->count(); i++) {
		if (lista->item(i)->text() == alvo) {
			lista->setCurrentRow(i);
			break;
		}
	}
}

static void fecharAjustes(QWidget *w, bool salvar)
{
	auto caixa = w->findChild<QDialogButtonBox *>(QStringLiteral("buttonBox"));
	QAbstractButton *b = caixa ? caixa->button(salvar ? QDialogButtonBox::Ok : QDialogButtonBox::Cancel) : nullptr;
	if (b) {
		b->click();
	} else {
		w->close();
	}
}

void conectarConta(const std::string &servicoObs, std::function<void(bool)> fim)
{
	QMainWindow *m = janelaObs();
	QAction *acao = m ? m->findChild<QAction *>(QStringLiteral("action_Settings")) : nullptr;
	if (!acao) {
		fim(false);
		return;
	}
	auto filtro = new Invisivel(qApp);
	qApp->installEventFilter(filtro);
	auto conectou = std::make_shared<bool>(false);
	auto procura = new QTimer(qApp);
	auto tentativas = std::make_shared<int>(0);
	QString servico = QString::fromStdString(servicoObs);
	QObject::connect(procura, &QTimer::timeout, procura, [procura, tentativas, conectou, servico] {
		QWidget *w = ajustesAbertos();
		if (!w) {
			if (++*tentativas > 40) {
				procura->stop();
			}
			return;
		}
		procura->stop();
		w->setWindowOpacity(0.0);
		irParaTransmissao(w);
		auto combo = w->findChild<QComboBox *>(QStringLiteral("service"));
		if (combo && combo->currentText() != servico) {
			int i = combo->findText(servico);
			if (i >= 0) {
				combo->setCurrentIndex(i);
			}
		}
		QPushButton *botao = nullptr;
		for (const char *nome : {"connectAccount", "connectAccount2"}) {
			auto b = w->findChild<QPushButton *>(QString::fromUtf8(nome));
			if (b && b->isVisible() && b->isEnabled()) {
				botao = b;
				break;
			}
		}
		if (!botao) {
			// sem o "Conectar conta" mas com o "Desconectar": a conta já estava conectada (2º clique)
			auto sairJa = w->findChild<QPushButton *>(QStringLiteral("disconnectAccount"));
			*conectou = sairJa && sairJa->isVisible();
			if (*conectou) {
				blog(LOG_INFO, "[NaveCast Studio] login direto: a conta de '%s' já estava conectada",
				     servico.toUtf8().constData());
			} else {
				blog(LOG_WARNING, "[NaveCast Studio] login direto: o botão Conectar conta não apareceu para '%s'",
				     servico.toUtf8().constData());
			}
			fecharAjustes(w, false);
			return;
		}
		blog(LOG_INFO, "[NaveCast Studio] login direto: abrindo o login de '%s'", servico.toUtf8().constData());
		QPointer<QWidget> ajustes = w;
		botao->click(); // abre a janela de login do OBS e volta quando ela fecha
		if (!ajustes) {
			return;
		}
		auto sair = ajustes->findChild<QPushButton *>(QStringLiteral("disconnectAccount"));
		*conectou = sair && sair->isVisible();
		blog(LOG_INFO, "[NaveCast Studio] login direto: %s", *conectou ? "conta conectada" : "login cancelado");
		fecharAjustes(ajustes, *conectou);
	});
	procura->start(80);
	acao->trigger(); // as Configurações abrem (invisíveis) e só voltam quando fecham
	qApp->removeEventFilter(filtro);
	filtro->deleteLater();
	procura->stop();
	procura->deleteLater();
	if (*conectou) {
		arrumados.clear();
		vigiarDocas(40); // o chat e os outros painéis aparecem logo depois
	}
	fim(*conectou);
}

} // namespace visual
