# Elden-Duo

Multiplayer local para **Elden Ring**: duas (ou mais) instâncias do jogo no mesmo PC, uma em cada
tela — por exemplo abertas pelo [Nucleus Co-op](https://splitscreen.me/docs/faq) — que se
conectam entre si **sem usar a rede Steam**.

> ## ⚠️ Estado atual: versão 0.2.0 de teste — a base, não o co-op completo
>
> | Já funciona (testado em laboratório) | Ainda **não** faz |
> |---|---|
> | As instâncias se encontram e se conectam sozinhas (a 1ª vira host, as outras entram) | **Um jogador não aparece no mundo do outro** |
> | Senha da sessão, checagem de versão do jogo e do mod, 2 a 6 jogadores | Sincronizar chefes, eventos do mundo, itens |
> | Detecção automática da versão do `eldenring.exe` e busca de assinaturas (só leitura) | Funcionar em "qualquer versão" do jogo no mundo (falta achar as assinaturas) |
> | Se o host fechar, outra instância assume | |
>
> **A DLL foi compilada, mas ainda não foi executada com o Elden Ring de verdade nem dentro do Nucleus**
> (foi construída num ambiente sem Windows). Os testes abaixo são a primeira execução real.
> Por enquanto o mod **não instala nenhum hook** no jogo: só lê memória e roda a rede.

## O que é e por que existe

O mod [Seamless Co-op](https://ersc-docs.github.io/how-to-install-and-update/) tira o multiplayer do
Elden Ring dos sinais de invocação e cria uma sessão persistente no mundo aberto, mas usa a rede Steam
e só suporta a versão mais recente do jogo. O Elden-Duo mira outro cenário: **uma só máquina, várias
instâncias, sem Steam**, com a rede e a escolha de versão feitas para isso. As regras da sessão (senha,
mesma versão para todos, host manda no mundo, até 6 jogadores) seguem o que a documentação do Seamless
descreve — o levantamento completo está em [`docs/PLANO_SEAMLESS_LOCAL.md`](docs/PLANO_SEAMLESS_LOCAL.md).

**Não é afiliado** à FromSoftware, ao Seamless Co-op, ao Mod Engine 2 ou ao Nucleus Co-op, e não
redistribui arquivos do jogo.

## Como funciona

```
 Instância 1 (eldenring.exe + erlocal.dll)        Instância 2 (eldenring.exe + erlocal.dll)
        │  porta UDP 38380 livre?                         │  porta UDP 38380 já ocupada?
        └─► vira HOST ◄────────── UDP 127.0.0.1 ──────────┘─► entra no host
                      senha (prova SHA-256 com desafio) + versão do jogo + versão do mod
                      posições dos jogadores · eventos confiáveis · regras da sessão
```

- A DLL é carregada pelo **Mod Engine 2** (`external_dlls`), em cada instância do jogo.
- **Modo automático:** todas as instâncias usam o *mesmo* `erlocal.ini`. Quem abrir primeiro hospeda; as
  demais entram. Se o host fechar, outra instância assume. Senha ou versão erradas **não** ficam em loop.
- **Versão do jogo:** a DLL lê a versão do `eldenring.exe` e só aceita jogadores com a mesma.
- **Assinaturas:** para achar funções do jogo sem endereço fixo (e assim servir a várias versões), existe
  um scanner por padrões (`signatures.ini`, por versão). Ele só vale quando o padrão acha **exatamente 1** lugar.
- **Sem Steam:** o código não tem nenhuma chamada à Steam e a DLL só depende de DLLs do Windows.

## Instalação (Windows)

Baixe [`release/Elden-Duo-0.2.0-teste.zip`](release/Elden-Duo-0.2.0-teste.zip) e extraia. Dentro:

```
Elden-Duo-0.2.0-teste/
├─ LEIA-ME.txt                     (este passo a passo, resumido)
├─ ME2-copiar/
│  ├─ config_eldenring.toml        (config do Mod Engine 2)
│  └─ SeamlessLocal/
│     ├─ erlocal.dll               (o mod)
│     ├─ erlocal.ini               (configuração)
│     └─ signatures.ini            (assinaturas por versão; vazio por enquanto)
└─ ferramentas/erlocal-nettool.exe (testa a rede sem abrir o jogo)
```

1. Instale o **Mod Engine 2** como explica a [documentação do Seamless Co-op](https://ersc-docs.github.io/seamless-modding/)
   (pasta `ME2` dentro da pasta `Game` do Elden Ring).
2. Copie o conteúdo de `ME2-copiar` para dentro da pasta `ME2` (sobrescreva o `config_eldenring.toml`).
3. Edite `ME2\SeamlessLocal\erlocal.ini` (o padrão já serve; veja [Configuração](#configuração)).
4. **Faça backup do seu save** (`ER0000.sl2`) antes de testar.

> Não use junto com o Seamless Co-op original: são mods concorrentes (use um **ou** outro).

## Testar sem o jogo (2 minutos) — faça primeiro

Abra **duas** janelas do Prompt de Comando na pasta `ferramentas` e rode em cada uma:

```
erlocal-nettool.exe auto
```

A primeira diz *"ESTA instância virou o host"*; a segunda, *"entrando no host que já existe"*, e as duas
mostram linhas `[ponte]` com a posição simulada do outro. Feche a primeira (Ctrl+C): a segunda assume
como host sozinha. É exatamente o que as instâncias do jogo vão fazer.

Entre **dois PCs**: `erlocal-nettool.exe host --password teste` num e `erlocal-nettool.exe join IP_DO_HOST --password teste`
no outro (libere a entrada UDP 38380 no firewall do host).

## Testar dentro do jogo (com Nucleus Co-op)

1. Em `erlocal.ini`, para o teste, mude `simulate_player = 1` (mostra nos logs a posição do outro, sem mexer
   no jogo) e, se quiser uma janela de log, `console = 1`.
2. Abra as instâncias pelo Nucleus. **O mod precisa ser carregado em cada instância** (via Mod Engine 2).
   Não foi verificado como o handler do Nucleus para Elden Ring inicia o jogo (pelo `launchmod_eldenring.bat`
   do Mod Engine 2 ou direto pelo `.exe`) — se a DLL não carregar, abra uma *issue* com o que o handler faz.
3. Cada instância cria `ME2\SeamlessLocal\erlocal-<PID>.log`. Esperado:

```
Elden-Duo 0.2.0 carregado
jogo: 1.xx.x.x/XXXXXXXX                                  ← versão do seu eldenring.exe
modo de rede: auto
modo automatico: esta instancia e o HOST                 ← 1ª instância
modo automatico: ja existe um host neste PC, entrando nele
conectado como jogador 1                                 ← 2ª instância
[ponte] jogador 0 (...) em (x, y, z)                     ← nos dois logs
```

Atalhos (com a janela do jogo em foco): `Ctrl+Alt+H` hospedar · `Ctrl+Alt+J` entrar · `Ctrl+Alt+L` sair · `Ctrl+Alt+S` status.

## Configuração

`ME2\SeamlessLocal\erlocal.ini` — uma chave por linha, sem comentário no fim da linha.
Igual para todos: `cooppassword`, versão do jogo e versão do mod. O host define as regras da sessão.

| Seção | Chave | Padrão | Significado |
|---|---|---|---|
| `[PASSWORD]` | `cooppassword` | — | Senha da sessão (**troque**) |
| `[PLAYER]` | `name` | `Tarnished` | Seu nome (se for o padrão, ganha o final do PID para não repetir) |
| `[NETWORK]` | `mode` | `auto` | `auto` (mesmo PC) · `host` · `join` · `off` (só atalhos) |
| | `join_address` | vazio | IP do host em outro PC (ex.: LAN/Radmin/Hamachi) |
| | `port` | `38380` | Porta UDP |
| | `max_players` | `6` | De 2 a 6 (host + convidados) |
| `[GAMEPLAY]` | `allow_invaders`, `death_debuffs`, `allow_summons`, `overhead_player_display` | | Replicadas aos convidados; **ainda sem efeito no jogo** |
| `[SCALING]` | `enemy_*`, `boss_*` (`health`/`damage`/`posture`) | 35/0/15 · 100/0/20 | % extra por jogador (valores citados na doc do Seamless); **ainda sem efeito no jogo** |
| `[DEBUG]` | `console`, `simulate_player` | `0` | Janela de log · jogador falso em círculo |

## Sem Steam

A **conexão** entre as instâncias não usa a Steam (UDP direto, `127.0.0.1` no mesmo PC): sem `steam_api`,
sem lobby, sem Steam IDs. Já **iniciar o jogo** sem o cliente Steam é algo que o mod **não faz nem burla**:
quem exige a Steam é o próprio Elden Ring. Para jogar sem internet use o **Modo Offline** da Steam.

## Segurança — leia antes de usar

- Use **sempre offline e sem Easy Anti-Cheat** (iniciando pelo Mod Engine 2). Se a DLL detectar o EAC no
  processo, ela **se recusa a carregar**.
- **Nunca conecte ao online oficial com mods** — risco de ban.
- Cada jogador deve ter a própria cópia do jogo.
- O tráfego do mod **não é criptografado** (a senha não trafega, mas a prova dela pode ser reaproveitada por
  quem escuta a rede por ~60 s): serve para o mesmo PC e LAN/VPN de confiança, não para a internet aberta.
- Esta versão não altera o jogo, mas **faça backup do save** mesmo assim.

## Problemas comuns

| Sintoma | O que verificar |
|---|---|
| Não aparece `erlocal-<PID>.log` | A DLL não foi carregada: o jogo precisa abrir pelo Mod Engine 2 e o `config_eldenring.toml` deve ter `external_dlls = [ "SeamlessLocal/erlocal.dll" ]` |
| Log diz *Easy Anti-Cheat detectado* | Abra sem EAC (pelo Mod Engine 2). O mod não roda com EAC, de propósito |
| *recusado: senha incorreta* / *versão ... diferente* | `cooppassword` e versão do jogo iguais em todos; as duas instâncias devem usar a mesma pasta/configuração |
| Em outro PC: *nenhum host respondeu* | IP do host em `join_address`, entrada UDP 38380 liberada no firewall, VPN que deixe passar UDP |
| Antivírus reclama | A DLL é compilada sem assinatura digital; confira o hash e/ou compile você mesmo |

## Compilar

```bash
sudo apt install g++ g++-mingw-w64-x86-64-posix zip
./build.sh     # roda os 56 testes, compila a DLL/ferramentas e gera release/Elden-Duo-0.2.0-teste.zip
```
Detalhes de arquitetura e como continuar em [`DESENVOLVIMENTO.md`](DESENVOLVIMENTO.md).

## Roadmap

1. ✅ Rede, senha, versão, modo automático, scanner de assinaturas *(fases 1–2)*
2. ⏳ **Jogadores aparecendo no mundo** — achar no `eldenring.exe` (x64dbg/Ghidra/Cheat Engine) as
   assinaturas do jogador local e das entidades remotas e implementar `IGameBridge` *(fase 3, o grande risco)*
3. ⏳ Chefes, eventos do mundo (flags), escala por jogador, itens/UI *(fases 4–5)*
4. ⏳ Saves separados, trava de segurança contra o online, matriz de versões *(fases 6–7)*

## Licença

Ainda não definida. Sem uma licença no repositório, vale o padrão "todos os direitos reservados": adicione um
arquivo `LICENSE` se quiser permitir uso e contribuições.
