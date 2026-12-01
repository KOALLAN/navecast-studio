#pragma once
// NaveCast Studio — o visual do OBS para quem só faz a live do podcast:
//  - login direto na conta (YouTube/Twitch) usando o próprio botão "Conectar conta" do OBS, sem mostrar
//    a janela de Configurações (só a janela de login aparece);
//  - o chat da plataforma principal encaixado à esquerda; os outros painéis que o login cria ficam fechados;
//  - visual simples: esconde Cenas, Fontes, Mixer de áudio e Transições (dá para voltar pelo painel NaveCast).
// Copyright (C) 2026 Estúdios Nave — GPL-2.0

#include <functional>
#include <string>

namespace visual {
// abre o login da conta do serviço (nome do serviço na lista do OBS, ex.: "YouTube - RTMPS", "Twitch").
// Volta quando a pessoa termina ou desiste; fim(true) se a conta ficou conectada.
void conectarConta(const std::string &servicoObs, std::function<void(bool)> fim);
// visual simples (esconde os painéis de montagem do OBS) ou completo (mostra de novo)
void aplicarSimples();
void mostrarCompleto();
bool simplesAtivo();
// encaixa o chat à esquerda e fecha os outros painéis do login, por alguns segundos (eles aparecem aos poucos)
void vigiarDocas(int segundos);
// na abertura do OBS
void aoAbrirObs();
// avisa quem mostra o estado (o botão do painel NaveCast) quando o visual muda
void aoMudar(std::function<void()> f);
} // namespace visual
