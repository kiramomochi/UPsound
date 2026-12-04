# Elden-Duo - notas de desenvolvimento

Nomes internos: a DLL e `erlocal.dll`, a pasta dentro do Mod Engine 2 e `SeamlessLocal`, o prefixo dos logs e `erlocal`.

Base de um co-op local (mesmo PC com Nucleus Co-op, ou LAN/VPN) para Elden Ring, inspirada nas regras do mod Seamless Co-op
(ver `docs/PLANO_SEAMLESS_LOCAL.md`). **Estado: fases 1 e 2 do plano.** Os outros jogadores ainda
**não aparecem no mundo** (fase 3, exige engenharia reversa do `eldenring.exe`).

## O que existe

| Parte | Arquivo | Estado |
|---|---|---|
| Rede UDP host/cliente, senha (prova SHA-256 com desafio), versão, 2–6 jogadores | `src/core/session.*` | testada (56 testes) |
| **Modo automático p/ mesmo PC** (Nucleus Co-op): 1ª instância vira host, as outras entram; host cai → outra assume | `Session::startAuto` | testado, inclusive com 2 processos reais |
| Eventos confiáveis e em ordem (base para sincronizar flags) | `session.*` | testada com 30% de perda |
| Regras da sessão (invasores, escala…) replicadas do host | `protocol.h` | transporte testado; sem efeito no jogo |
| Varredura de assinaturas por versão, sem endereço fixo | `src/dll/sigscan.h` | lógica testada; **nunca rodou no jogo real** |
| DLL para Mod Engine 2 (`external_dlls`) | `src/dll/dllmain.cpp` | compila; **nunca executada** (sem Windows aqui) |
| Ponte com o jogo (`IGameBridge`) | `src/core/bridge.h` | só `NullBridge` e `SimBridge` (círculo) |
| `nettool` (host/join sem o jogo + suíte de testes) | `tools/nettool.cpp` | testada no Linux |

A DLL **não instala hooks**: só lê a memória do módulo, procura assinaturas e roda a rede numa
thread própria. Recusa-se a carregar se detectar Easy Anti-Cheat.

## Compilar e testar

```
sudo apt install g++ g++-mingw-w64-x86-64-posix zip
./build.sh          # roda os testes, compila a DLL e gera release/Elden-Duo-0.2.0-teste.zip
```
`./build/nettool selftest` roda só os testes. No Windows, `erlocal-nettool.exe auto` (duas janelas, mesmo PC)
ou `host|join` (dois PCs) testa a rede sem abrir o jogo.

## Segurança do protocolo (limites conhecidos)
- A senha **não** trafega: o cliente envia `SHA256(senha|desafio|versões)` com um desafio do host que
  expira em ~60 s. Quem escuta a rede pode reaproveitar a prova nesse intervalo.
- O tráfego **não é criptografado**; adequado a LAN/VPN de confiança, não à internet aberta.
- Não há limite de tentativas de senha por IP.
- Entradas da rede são validadas (leitura com limite, nomes saneados); 25 mil pacotes aleatórios
  não derrubam host nem cliente nos testes.

## Como continuar (fase 3)
1. Com o jogo offline e sem EAC, achar com x64dbg/Ghidra/Cheat Engine assinaturas estáveis para o
   gerenciador de personagens e o jogador local; registrar em `signatures.ini` (por versão ou `[*]`).
2. Implementar `IGameBridge::readLocal` (posição, animação, HP, mapa) e depois `applyRemote`
   (spawnar/atualizar entidades de outros jogadores). `Session::peers()` e `Session::setLocalState()` já entregam e recebem os dados.
3. Só então: chefes, flags de evento (use `Session::sendEvent/relayEvent`), escala, itens.
