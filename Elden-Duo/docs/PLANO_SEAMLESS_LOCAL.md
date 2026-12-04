# Plano: recriar um "Seamless Co-op" local para Elden Ring (qualquer versão do jogo)

> Base: documentação oficial do mod (ersc-docs.github.io: install, FAQ, seamless-modding, workarounds) + matérias (PC Gamer, Exputer, ExitLag).
> **Limites da pesquisa (leia antes):**
> - A página do Nexus (mods/510) respondeu 403 e não pôde ser lida. A documentação oficial foi lida inteira.
> - O repositório do GitHub (`EldenRingSeamlessCoopRelease`) é só um espelho de releases (README, `BLOCKSYNC`, `VERSION`). **Não vi código-fonte público.** O mod é distribuído como DLL (`ersc.dll`).
> - A documentação descreve **regras e uso**, não o funcionamento interno. Tudo marcado como *(inferência)* é dedução minha a partir do comportamento descrito, e não informação confirmada.

---

## 1. O que o Seamless faz (resumo)

Troca o sistema de co-op por convite/sinal do jogo por uma **sessão persistente**. Os jogadores exploram o mundo aberto juntos, sem sinais de invocação, sem ser expulsos ao matar chefe e sem voltar ao mundo de origem. É um mod **por DLL injetada** (`SeamlessCoop/ersc.dll`), iniciado por launcher próprio ou pelo Mod Engine 2.

## 2. Regras do mod (levantadas da doc oficial)

### 2.1 Requisitos e conexão
- Cada jogador precisa de **uma cópia própria do jogo** (a doc diz que não há suporte para cópias piratas). O plano abaixo assume cópias legítimas.
- **Todos na mesma versão do jogo e na mesma versão do mod.** Mesmo `regulation.bin` (se alguém usa mod de regulation, todos usam o mesmo). Senão aparece "Failed, no session found".
- Mesma **senha** (`cooppassword`) para todos. É a única configuração que precisa ser igual. Precisa reiniciar o jogo para a senha nova valer.
- Rede: usa a rede Steam (Steam aberto e online, "Friends network"). Em Steam > Configurações > Em jogo > Steam Networking = "Friends only" ou "Always" melhora a conexão (compartilha IP entre os jogadores). Quem bloqueou alguém no Steam não conecta.
- Antivírus/overlays podem quebrar os hooks (Vanguard, RivaTuner, Afterburner, Overwolf, Discord overlay etc.). Causam tela branca, crash ou "Inappropriate Activity Detected".
- Lançamento: só por `ersc_launcher.exe` ou Mod Engine 2 (`external_dlls = ["SeamlessCoop/ersc.dll"]`). **Injetores de DLL tipo Elden Mod Loader/Lazy Loader não funcionam** para o Seamless.
- O jogo roda **sem EAC** (o launcher não mostra a tela do EAC). Abrir o jogo "vanilla" com EAC desativado gera "Inappropriate Activity Detected".
- Limite de jogadores: **6 (host + 5)** segundo o FAQ atual. Matérias antigas falam em 4.

### 2.2 Sessão (itens novos, IDs do FAQ)
Os itens são entregues automaticamente ao descansar num graça (site of grace):

| ID | Item | Função |
|---|---|---|
| 8380001 | Tiny Great Pot | Abrir a sessão (host) |
| 8380002 | Effigy of Malenia | Entrar na sessão (cooperador) |
| 8380003 | Challenger's Lynchpin | Entrar como invasor |
| 8380004 | Separation Mist | Sair da sessão (só depois dela dá pra fechar o jogo direito) |
| 8380005 | Judicator's Rulebook | Modos de fogo amigo |
| 8380006 | Rune Decanter | Loja de Rune Arcs |

Fluxo: um jogador usa o Tiny Great Pot, os outros usam o Effigy of Malenia. As mensagens de erro possíveis são "no session found", "Steam timed out", "search request timed out", "Unable to join session", "k_ESteamNetworkingAvailability_Failed" e "must own Shadow of the Erdtree to join".

### 2.3 Configuração (`ersc_settings.ini`) — chaves e significado
O **host** define cenário, invasões, rot e summons do mundo.

```
[GAMEPLAY]
allow_invaders = 1            ; invasores entram sem convite (0/1)
death_debuffs = 1             ; "Rot Essence" ao morrer, curada em graça (0/1)
allow_summons = 1             ; spirit ashes em multiplayer (0/1)
overhead_player_display = 0   ; 0 normal | 1 nada | 2 ping | 3 nível | 4 mortes

[SCALING]                     ; % extra POR jogador
enemy_health_scaling = 35     ; defaults citados na página de modding
enemy_damage_scaling = 0
enemy_posture_scaling = 15
boss_health_scaling = 100
boss_damage_scaling = 0
boss_posture_scaling = 20

[PASSWORD]
cooppassword = <senha>

[SAVE]
save_file_extension = co2     ; vanilla é .sl2; até 120 caracteres alfanuméricos

[LANGUAGE]
mod_language_override =       ; vazio = idioma do jogo
```
(O exemplo da página de instalação usa outros valores, só ilustrativos: 10/20/30/40/50/60.)

### 2.4 Progresso, saves e loot
- **Host manda no progresso.** O progresso do convidado não sincroniza se ele está mais avançado que o host. NG e NG+ podem jogar juntos.
- **Event flags** são sincronizados pelo host. Quests, finais e estados de NPC ficam erráticos e podem corromper o progresso dos outros. A doc recomenda **backup do save antes** e manter o mesmo host.
- **Loot instanciado:** itens do chão e drops aleatórios são por jogador. Recompensas de inimigos persistentes (chefes, scarabs) vão para todos dentro da área. Golden Seed e Sacred Tear são coletados individualmente. Loja, bell bearings e crafting dependem do host.
- **Saves separados:** o mod usa `ER0000.co2` em vez de `ER0000.sl2`, para não misturar com o vanilla (misturar personagem modded online pode dar ban). Para usar um personagem vanilla: copiar `ER0000.sl2` e renomear para `.co2`. Dá para usar extensões diferentes por conjunto de mods.
- Atualizar o mod ou o jogo não afeta o save.
- Quem não tem a DLC só joga a base com quem tem. Entrar em área DLC sem ter dá loading infinito/personagem destruído.
- Conquistas funcionam (podem falhar por mismatch de flags).

### 2.5 Comportamento de gameplay citado por matérias (menos confiável, anterior à doc)
- Sessão continua após matar chefe. Se host ou jogador morre, reaparece no último graça.
- Escala de inimigos com 3+ jogadores. Invasões podem ser desligadas.
- Stakes of Marika desativados para evitar problema de conexão.
- Host usar certo item encerra a sessão para todos.

### 2.6 Bugs conhecidos (úteis como lista de "o que testar")
Spectator preso após evergaol ou chefe com desconexão; lock-on quebrado após Torrent despawn; baú de Agheel Lake sem teleporte; NPCs sem interação após alguém descansar; inimigos sombra só viram normais para o host; chefes morrendo no meio da luta (raro); flags errados (Ranni's Rise, Nokron/Radahn, Erdtree/Capital, Sealing Tree, Festival, Forager, Ruins of Unte); invasor herda estado do host (graças, cookbooks); loading de 30 s em invasão de NPC; barra de vida errada em chefe de campo (resolve descansando).

### 2.7 Compatibilidade com outros mods
- Mods de arquivo (regulation.bin, movesets, overhauls) rodam via Mod Engine 2; **só um mod com `regulation.bin`** por vez, e **todos têm que usar os mesmos mods**. Mods puramente visuais podem ser pessoais.
- Mods de DLL entram em `external_dlls` (alguns precisam ser os últimos; "Could not find signature!" indica DLL desatualizada ou ordem errada).
- **Cada update do jogo quebra os mods** até serem atualizados. O Seamless só suporta a versão mais recente.

---

## 3. Arquitetura provável do original *(inferência)*

Não há código público, então estes pontos vêm do comportamento descrito:

1. **DLL injetada** carregada pelo launcher/ME2, com hooks em funções do jogo. A mensagem "Inappropriate Activity Detected" quando o hook falha e o aviso sobre antivírus/overlays apontam para isso.
2. **EAC desligado** no processo. Por isso o jogo precisa ser aberto de forma diferente e há risco de ban se conectar ao online oficial.
3. **Transporte via Steam Networking** (a matéria diz "Steam's newer networking API"; a doc exige Steam online e fala em compartilhar IP). A **senha** funciona como chave de descoberta/filtro de sessão.
4. **Host autoritativo** para flags de evento, escala e regras.
5. **Cada cliente executa seu próprio mundo** e recebe dados dos outros. Por isso loot é instanciado e há divergência de progresso.
6. **Itens novos** (IDs 83800xx) vêm de edição de params/regulation e ficam em `regulation.bin`. Isso explica a exigência de mesmo regulation.bin e de descansar em graça para receber os itens.
7. **Escalonamento** de HP, dano e postura por número de jogadores, aplicado sobre os parâmetros dos inimigos.
8. **Extensão de save alterada** via hook no caminho do arquivo.
9. **Handshake de versão** (versão do jogo + do mod + senha) antes de aceitar a conexão.

---

## 4. Plano para a sua versão

### 4.0 Decisões que preciso que você tome
- **"Local" = LAN/mesma rede (sem Steam), VPN tipo Radmin/ZeroTier, ou split-screen na mesma máquina?** Split-screen é outro projeto (o jogo não suporta dois jogadores locais; exigiria duas instâncias ou refatorar o motor). O plano abaixo cobre **LAN/VPN com 2 a 6 máquinas**.
- Linguagem: **C++** (mais exemplos de hooking) ou **Rust** (existem bibliotecas de estruturas do jogo da comunidade, a verificar).
- Todos os jogadores têm cópia legítima? (O plano assume que sim.)

### 4.1 Princípio de "qualquer versão"
Nenhum endereço fixo. O mod não pode garantir funcionar em *toda* versão sem manutenção, mas dá para minimizar:
1. **Varredura por assinatura (AOB/pattern scan)** no `eldenring.exe` para achar funções e globais, em vez de offsets.
2. **Tabela de versões** (hash do exe → conjunto de offsets/assinaturas conhecidos) como fallback.
3. **Falhar com segurança:** se alguma assinatura não for achada, não aplicar o hook e avisar o jogador. Nunca "chutar".
4. **Handshake exige a mesma versão** entre os jogadores, como o original (menos risco de dessincronia).
5. Dados do jogo (params, IDs de flags) também mudam entre versões, então ler as tabelas do próprio exe/regulation em tempo de execução em vez de embutir valores.

### 4.2 Fases

**Fase 0 — Ambiente de pesquisa (offline)**
- Jogo **offline, sem EAC**, com saves separados (`.co2` ou outra extensão).
- Ferramentas: x64dbg/Cheat Engine, Ghidra/IDA, Mod Engine 2, editor de params/regulation (Smithbox/DSMapStudio), a *debug tool* do Nordgaren citada na doc (para ler/forçar event flags). Verificar a disponibilidade e licença de cada uma.
- Entregável: projeto de DLL que carrega via Mod Engine 2 e imprime log.

**Fase 1 — Loader + varredura de versão**
- DLL carregada por `external_dlls` (mesmo mecanismo da doc).
- Detectar a versão do exe, scanner de assinaturas, log de falhas.
- Critério: em 2 versões diferentes do jogo, achar os mesmos pontos de hook (ou falhar de forma limpa).

**Fase 2 — Camada de rede própria (LAN/VPN)**
- Transporte **UDP** próprio (ou ENet/GameNetworkingSockets). Descoberta por broadcast na LAN ou IP direto para VPN. **Senha** como filtro de sessão + handshake `{versão do jogo, versão do mod, senha, hash do regulation}`.
- Modelo host-cliente, heartbeat, timeout, reconexão, criptografia simples do payload.
- Critério: 2 a 6 instâncias trocando mensagens de teste e detectando queda.

**Fase 3 — Jogadores remotos no mundo (a parte mais difícil)**
- Fazer o jogo **instanciar entidades de outros jogadores** e animá-las com posição, animação, equipamento, HP, estado (cavalgando, rolando etc.).
- Estratégia a investigar: reaproveitar as estruturas que o jogo já usa para *phantoms* de co-op/invasão e **só trocar a origem dos dados** (da rede da FromSoftware para a sua). *(Inferência de que o original faz algo parecido. Precisa ser confirmada por engenharia reversa.)*
- Critério: ver outro jogador andando e lutando na sua tela, com dano aplicado entre os dois.

**Fase 4 — Regras de sessão e mundo**
- Sessão persistente sem expulsar após chefe; reaparecer no último graça após morte.
- Host autoritativo para: flags de evento, spawn/estado de chefes, escala, regras do `.ini`.
- Chefes: sincronizar HP, fase e morte; recompensas para todos na área.
- Loot instanciado por jogador, como o original.
- Desativar o que causa dessincronia (ex.: Stakes of Marika, como o original).

**Fase 5 — Itens, UI e config**
- Itens de abrir/entrar/sair da sessão. Dois caminhos: (a) editar params como o original; (b) mais simples, **hotkey + overlay** sem criar itens. Recomendo (b) primeiro, pois evita mexer em `regulation.bin`.
- `ersc_settings.ini`-like com as chaves da seção 2.3 (invasores, summons, rot, escala, senha, extensão de save).
- Escalonamento por jogador (HP/dano/postura).

**Fase 6 — Saves e segurança**
- Extensão de save configurável (padrão diferente de `.sl2`), com cópia/conversão assistida.
- **Bloquear qualquer tentativa de conectar ao online oficial** com o mod carregado (checagem + aviso grande). Jogar com EAC desligado no online oficial é o que causa ban.
- Backup automático do save ao entrar numa sessão.

**Fase 7 — Testes**
Matriz mínima: 2 versões do jogo × 2, 3 e 6 jogadores × (LAN, VPN) × (com/sem DLC) × (NG / NG+).
Casos da seção 2.6 como testes de regressão: desconexão em chefe, evergaol, Torrent, mismatch de progresso, host mudando.

### 4.3 Ordem sugerida de entrega
1. Loader + scanner (Fase 1) → 2. Rede (Fase 2) → 3. Jogador remoto visível (Fase 3, o grande risco) → 4. Chefes e flags (Fase 4) → 5. Config/UI/saves (Fases 5 e 6) → 6. Testes e suporte a mais versões.

### 4.4 Riscos principais
| Risco | Mitigação |
|---|---|
| Fase 3 pode ser muito trabalhosa (entidades e animação de outros jogadores) | Prototipar cedo; se inviável, reduzir escopo |
| Update do jogo quebra assinaturas | Scanner + tabela de versões + falha segura |
| Dessincronia de event flags corrompe save | Host autoritativo, backups automáticos, avisos |
| Ban se conectar ao online com EAC off | Offline-only forçado, saves separados, bloqueio de conexão |
| Antivírus/overlays interferindo | Documentar, assinar a DLL, lista de exclusões |
| Termos de uso/propriedade intelectual da FromSoftware | Mod só para uso pessoal, sem redistribuir código/assets do jogo, cópias legítimas |

---

## 5. Fontes
- Documentação oficial: https://ersc-docs.github.io/how-to-install-and-update/ · /faq/ · /seamless-modding/ · /workarounds/
- Espelho de releases: https://github.com/LukeYui/EldenRingSeamlessCoopRelease (sem código-fonte visível)
- Matérias: PC Gamer ([guia de co-op](https://www.pcgamer.com/uk/is-elden-ring-co-op-multiplayer)), [Exputer](https://exputer.com/guides/elden-ring-seamless-co-op-mod/), [ExitLag](https://www.exitlag.com/blog/elden-ring-seamless-co-op/) (fonte comercial, usar com cautela)
- Nexus (não lido, 403): https://www.nexusmods.com/eldenring/mods/510
