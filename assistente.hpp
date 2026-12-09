#pragma once
// NaveCast Studio — Assistente de configuração para live e gravação.
// Três jeitos de abrir:
//   Completo (sozinho, na primeira vez, no lugar do assistente do próprio OBS):
//     conta NaveCast (navegador) -> plataformas (a 1ª marcada é a principal) -> chave de cada uma -> teste de velocidade
//     da internet -> análise do PC e teste da live + gravação -> taxa de cada plataforma -> pasta das gravações
//     -> orientações de cada plataforma (título, chat)
//   Reanalisar (botão do painel): internet -> PC -> resultado -> pasta das gravações
//   Plataformas (botão do painel): plataformas -> configurar cada uma -> internet -> PC -> resultado -> orientações
// Qualidades (taxa mínima de cada uma): 1080p60 8000 kbps, 1080p30 6000, 720p60 5000, 720p30 4000. Cada
// plataforma recebe a taxa ideal dela (o que a própria plataforma indica) se a internet comportar, nunca abaixo
// de 4000. A gravação sai sempre a 12000 kbps. Modo Avançado do OBS, CBR, placa de vídeo primeiro:
// NVIDIA > AMD > Intel > x264.
// Copyright (C) 2026 Estúdios Nave — GPL-2.0

#include <QDialog>
#include <QPixmap>
#include <QPointer>
#include <QTimer>
#include <QWidget>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

#include "hardware.hpp"

class QFrame;
class QLabel;
class QLineEdit;
class QProgressBar;
class QPushButton;
class QStackedWidget;
class QVBoxLayout;
struct obs_output;
struct obs_encoder;
struct obs_data;
struct gs_texture;
struct TesteVelocidade;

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

// o velocímetro do teste de velocidade (ping, download, upload)
class Velocimetro : public QWidget {
	Q_OBJECT
public:
	enum Fase { Parado, Ping, Download, Upload, Pronto };
	explicit Velocimetro(QWidget *parent = nullptr);
	void setFase(Fase f);
	void setValor(double mbps); // o ponteiro anda até este valor

protected:
	void paintEvent(QPaintEvent *) override;

private:
	QTimer tique;
	Fase fase = Parado;
	double alvo = 0;
	double mostrado = 0;
	double giro = 0;
};

static constexpr int N_QUALIDADES = 4;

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
	bool login = false;    // (1.3: conta conectada no OBS) desde a 1.4.0 é sempre falso: tudo pela chave
	bool ativa = true;     // desmarcada no resultado: sai da live
	std::string nome;      // "Outra (RTMP)": o nome que a pessoa deu
	std::string servidor;
	std::string chave;
};

// a decisão: a qualidade e a taxa de cada plataforma
struct Plano {
	int qualidade = N_QUALIDADES - 1;
	std::vector<int> kbps;   // por escolha (0 = fora da live)
	int outras = 0;          // saídas criadas à mão (e a live do OBS, sem plataformas): taxa da tabela
	int kbpsOutras = 0;
	int estado = 0;          // 0 tudo certo (verde), 1 atenção (amarelo), 2 internet insuficiente (vermelho)
	bool netLimitou = false; // a internet baixou a qualidade
	bool minimo = false;     // alguma plataforma ficou na taxa mínima (4000) por causa da internet
	bool compartilhado = false; // um codificador só para todas (a placa não abre um por plataforma)
	int cabem = 0;           // quantas plataformas cabem nesta qualidade
	int cabemMinimo = 0;     // quantas cabem com a taxa mínima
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
	// conta NaveCast (primeira tela)
	QLabel *contaTexto = nullptr;
	QLabel *contaCodigo = nullptr;
	QPushButton *contaPular = nullptr;
	bool contaEsperando = false;
	QLabel *etapaRotulo = nullptr;    // "ETAPA 2 DE 6 · INTERNET"
	QProgressBar *barraEtapas = nullptr;
	QLabel *avisoAtivo = nullptr;
	// escolha das plataformas
	std::vector<QPushButton *> botoesPlataforma;
	std::vector<QLabel *> selosOrdem;
	std::vector<QLabel *> logosPlataforma;
	std::vector<int> ordem; // índices na tabela, na ordem em que foram marcadas
	QPushButton *avancarEscolha = nullptr;
	// configurar uma plataforma
	int platAtual = 0;
	QVBoxLayout *platCorpo = nullptr;
	QLabel *platLogo = nullptr;
	QLabel *platTitulo = nullptr;
	QLabel *platContador = nullptr;
	QPushButton *platAvancar = nullptr;
	QLineEdit *campoNome = nullptr;
	QLineEdit *campoServidor = nullptr;
	QLineEdit *campoChave = nullptr;
	// teste de velocidade
	Velocimetro *velocimetro = nullptr;
	QLabel *velocTitulo = nullptr;
	QLabel *velocDica = nullptr;
	QLabel *chipPing = nullptr;
	QLabel *chipDown = nullptr;
	QLabel *chipUp = nullptr;
	QTimer *relogioVelocidade = nullptr;
	std::shared_ptr<TesteVelocidade> velocidade;
	// análise
	CarregadorNave *carregador = nullptr;
	QLabel *analiseTitulo = nullptr;
	QLabel *analiseDica = nullptr;
	QVBoxLayout *listaEtapas = nullptr;
	QLabel *etapaIcone = nullptr;
	QLabel *etapaResultado = nullptr;
	bool lerHardware = true;
	// resultado
	QLabel *resumoQualidade = nullptr;
	QLabel *resumoTexto = nullptr;
	QFrame *resumoAviso = nullptr;
	QLabel *resumoAvisoTexto = nullptr;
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
	QLabel *orientContador = nullptr;
	QPushButton *orientVoltar = nullptr;
	QPushButton *orientProximo = nullptr;
	int orientIdx = 0;
	int orientTotal = 1;

	std::vector<Escolha> escolhas;
	InfoPC info;
	std::string encoderId;      // id do codificador no OBS (ex.: obs_nvenc_h264_tex)
	std::string encoderSimples; // valor do modo Simples (nvenc, amd, qsv, x264)
	std::string encoderNome;    // para mostrar (ex.: NVIDIA NVENC H.264)
	int maxPc = -1;             // índice em QUALIDADES do melhor que o PC aguentou
	int testeInicio = 0;        // a qualidade em que o teste do PC começou (a melhor que a internet comporta)
	double uploadMbps = 0;
	double downloadMbps = 0;
	double pingMs = 0;
	Plano plano;
	bool temPlano = false;
	bool compartilhar = false;  // a placa não abriu um codificador por plataforma no teste
	bool testando = false;
	bool cancelado = false;
	std::shared_ptr<std::atomic<bool>> vivo; // as threads de leitura conferem antes de voltar

	// teste da live e da gravação
	int testeIndice = 0;
	std::vector<obs_output *> saidasTeste;
	std::vector<obs_encoder *> videosTeste;
	obs_encoder *audioTeste = nullptr;
	uint64_t pulados0 = 0;
	uint32_t atrasados0 = 0;
	std::vector<int> quadros0;
	std::vector<gs_texture *> chuvisco;
	std::atomic<uint32_t> quadroChuvisco{0};
	std::vector<QLabel *> linhasTeste;

	QWidget *paginaBoasVindas();
	QWidget *paginaEscolha();
	QWidget *paginaPlataforma();
	QWidget *paginaVelocidade();
	QWidget *paginaAnalise();
	QWidget *paginaResultado();
	QWidget *paginaGravacao();
	QWidget *paginaOrientacoes();

	void atualizarConta();
	void atualizarEscolha();
	void comecarPlataformas();
	void mostrarPlataforma(int i);
	bool guardarPlataforma();
	void gravarSaidasExtras();
	int plataformasAtivas() const;
	QString nomeDe(const Escolha &e) const;

	void comecarAnalise(bool internet, bool hardware);
	void testeVelocidade();
	void continuarAnalise();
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
	void falhaNoTeste(QLabel *linha);
	void encerrarTeste(bool restaurarVideo);

	double usavelKbps() const;
	Plano planoNoTier(int q) const;
	Plano planejar(int maxQ) const;
	void marcarMinimo(Plano &p) const;
	std::vector<int> codificadoresNoTier(int q) const;
	int kbpsPrincipal() const;
	obs_data *configuracaoCodificador(int kbps) const;

	void decidir();
	void montarAtivas();
	void aplicar();
	void reiniciarSaidas();
	void montarOrientacoes();
	void mostrarOrientacao(int i);
	void atualizarEtapa();
	void depoisDoResultado();
	void carregarSalvo();
	void salvar(bool visto);

	static void desenharChuvisco(void *param, uint32_t cx, uint32_t cy);
};
