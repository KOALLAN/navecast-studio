#pragma once
// NaveCast Studio — Assistente de configuração para live e gravação.
// Três jeitos de abrir:
//   Completo (sozinho, na primeira vez, no lugar do assistente do próprio OBS):
//     plataformas (a 1ª marcada é a principal) -> configurar cada uma (login ou chave) -> análise do PC e da
//     internet -> qualidade ideal (conta quantas plataformas) -> pasta das gravações -> orientações de cada
//     plataforma (título, chat)
//   Reanalisar (botão do painel): análise -> qualidade -> pasta das gravações
//   Plataformas (botão do painel): plataformas -> configurar cada uma -> internet de novo -> qualidade -> orientações
// Qualidades: 1080p60 8000 kbps, 1080p30 6000, 720p60 5000, 720p30 4000 (modo Simples, CBR, placa de vídeo
// primeiro: NVIDIA > AMD > Intel > x264).
// Copyright (C) 2026 Estúdios Nave — GPL-2.0

#include <QDialog>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "hardware.hpp"

class QLabel;
class QLineEdit;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
struct obs_output;
struct obs_encoder;
struct gs_texture;

// a animação de "analisando": anéis girando em volta da logo
class CarregadorNave : public QWidget {
	Q_OBJECT
public:
	explicit CarregadorNave(QWidget *parent = nullptr);
	void setPronto(bool p);

protected:
	void paintEvent(QPaintEvent *) override;

private:
	QTimer tique;
	double fase = 0;
	bool pronto = false;
	QPixmap logo;
};

struct Qualidade {
	int cx;
	int cy;
	int fps;
	int kbps;
	const char *nome;
};

// uma plataforma escolhida (na ordem: a primeira é a principal, dentro do OBS)
struct Escolha {
	int def = 0;           // índice na tabela de plataformas
	bool principal = false;
	bool login = false;    // YouTube/Twitch principal: conta conectada no OBS (sem chave)
	bool ativa = true;     // desmarcada no resultado: sai da live
	std::string nome;      // "Outra (RTMP)": o nome que a pessoa deu
	std::string servidor;
	std::string chave;
};

class NaveAssistente : public QDialog {
	Q_OBJECT

public:
	enum Modo { Completo, Reanalisar, Plataformas };
	static void abrir(Modo modo);
	// na abertura do OBS: abre sozinho (Completo) se ainda não foi visto
	static void talvezPrimeiraVez();
	// chamado no obs_module_load: o OBS acabou de ser instalado (primeira abertura)
	static void marcarPrimeiraAberturaObs();

	NaveAssistente(Modo modo, QWidget *parent = nullptr);
	~NaveAssistente();

protected:
	void closeEvent(QCloseEvent *e) override;
	void keyPressEvent(QKeyEvent *e) override;

private:
	Modo modo;
	QStackedWidget *paginas = nullptr;
	QPushButton *botaoComecar = nullptr;
	QLabel *avisoAtivo = nullptr;
	// escolha das plataformas
	std::vector<QPushButton *> botoesPlataforma;
	std::vector<QLabel *> selosOrdem;
	std::vector<int> ordem; // índices na tabela, na ordem em que foram marcadas
	QPushButton *avancarEscolha = nullptr;
	// configurar uma plataforma
	int platAtual = 0;
	QVBoxLayout *platCorpo = nullptr;
	QLabel *platTitulo = nullptr;
	QLabel *platContador = nullptr;
	QPushButton *platAvancar = nullptr;
	QLineEdit *campoNome = nullptr;
	QLineEdit *campoServidor = nullptr;
	QLineEdit *campoChave = nullptr;
	QLabel *platEstado = nullptr;
	bool platLoginEscolhido = false;
	// análise
	CarregadorNave *carregador = nullptr;
	QLabel *analiseTitulo = nullptr;
	QLabel *analiseDica = nullptr;
	QVBoxLayout *listaEtapas = nullptr;
	QLabel *etapaIcone = nullptr;
	QLabel *etapaResultado = nullptr;
	bool soInternet = false;
	// resultado
	QLabel *resumoQualidade = nullptr;
	QLabel *resumoTexto = nullptr;
	QLabel *resumoPlataformas = nullptr;
	QVBoxLayout *listaAtivas = nullptr;
	QPushButton *botaoTestarDeNovo = nullptr;
	QLabel *resumoPc = nullptr;
	QLabel *resumoPesados = nullptr;
	// gravação
	QLabel *pastaRotulo = nullptr;
	QString pastaEscolhida;
	// orientações
	QVBoxLayout *listaOrientacoes = nullptr;

	std::vector<Escolha> escolhas;
	InfoPC info;
	std::string encoderId;      // id do codificador no OBS (ex.: obs_nvenc_h264_tex)
	std::string encoderSimples; // valor do modo Simples (nvenc, amd, qsv, x264)
	std::string encoderNome;    // para mostrar (ex.: NVIDIA NVENC H.264)
	int maxPc = -1;             // índice em QUALIDADES do melhor que o PC aguentou
	double uploadMbps = 0;
	int kbpsFinal = 0;
	int escolhida = 3;
	bool testando = false;
	bool cancelado = false;
	std::shared_ptr<std::atomic<bool>> vivo; // as threads de leitura conferem antes de voltar

	// teste de gravação
	int testeIndice = 0;
	obs_output *saidaTeste = nullptr;
	obs_encoder *videoTeste = nullptr;
	obs_encoder *audioTeste = nullptr;
	uint64_t pulados0 = 0;
	uint32_t atrasados0 = 0;
	std::vector<gs_texture *> chuvisco;
	std::atomic<uint32_t> quadroChuvisco{0};
	std::vector<QLabel *> linhasTeste;

	QWidget *paginaBoasVindas();
	QWidget *paginaEscolha();
	QWidget *paginaPlataforma();
	QWidget *paginaAnalise();
	QWidget *paginaResultado();
	QWidget *paginaGravacao();
	QWidget *paginaOrientacoes();

	void atualizarEscolha();
	void comecarPlataformas();
	void mostrarPlataforma(int i);
	bool guardarPlataforma();
	void gravarSaidasExtras();
	int plataformasAtivas() const;
	bool temTwitch() const;

	void comecarAnalise(bool somenteInternet);
	void novaEtapa(const QString &texto);
	void fimEtapa(const QString &resultado, bool ok = true);
	void escolherCodificador();
	void etapaProcessador();
	void etapaMemoria();
	void etapaPlaca();
	void etapaProgramas();
	void etapaGravacao();
	void testarQualidade();
	void medirQualidade();
	void encerrarTeste(bool restaurarVideo);
	void etapaInternet();
	void decidir();
	void montarAtivas();
	void aplicar();
	void reiniciarSaidas();
	void montarOrientacoes();
	void depoisDoResultado();
	void carregarSalvo();
	void salvar(bool visto);

	static void desenharChuvisco(void *param, uint32_t cx, uint32_t cy);
};
