# UPsound para Android

Reforço de volume do celular de 100% até 500%. Mesma ideia, mesmo visual e mesma cápsula do UPsound
para Windows, adaptados ao jeito de usar um celular.

## Instalar

Baixe o **`UPsound.apk`** no celular (página de [Releases](../../../releases), ou em *Actions >
Android > Artifacts*) e toque nele. Na primeira vez o Android pede para permitir a instalação de
apps dessa fonte. Funciona do Android 8.0 ao 15+.

Há duas edições:

- **`UPsound.apk`** (padrão): tudo, menos os botões de volume além do máximo fora do app. É a que
  deve ser compartilhada.
- **`UPsound-completo.apk`**: inclui os botões de volume além do máximo em qualquer app, que usam um
  serviço de Acessibilidade. No Brasil e em outros países, a proteção contra fraudes do Play Protect
  bloqueia apps com Acessibilidade instalados pelo navegador, WhatsApp ou gerenciador de arquivos.

Se o Android disser que o desenvolvedor não é verificado (regra do Google em vigor no Brasil desde
30/09/2026), libere a instalação em *Configurações > Opções do desenvolvedor* (opção para apps de
desenvolvedores não verificados; a primeira liberação tem uma espera de 24 horas) ou instale pelo
computador com `adb install UPsound.apk`.

Ao abrir:

1. Coloque o volume do celular no máximo.
2. Arraste a cápsula para cima ou toque numa predefinição (100, 150, 200, 300, 500).
3. Permita a notificação: é por ela que o UPsound fica ativo com o app fechado.

## Do Windows para o Android

| No Windows | No Android |
| --- | --- |
| Ícone perto do relógio | Notificação fixa com o nível e os botões −10%, +10% e Desligar |
| Clique no ícone liga/abre | Bloco nas **Configurações rápidas**: toque liga e desliga, toque longo abre o app |
| Ctrl + Alt + PgUp / PgDn | **Botões de volume além do máximo**: com o app aberto, sempre; em qualquer app, só na edição completa (Acessibilidade) |
| Menu do ícone com predefinições | **Atalhos do ícone** (toque e segure o UPsound): 200%, 300%, Desligar |
| — | **Widget** na tela inicial: nível, menos, mais e liga/desliga |
| Iniciar com o Windows | Iniciar com o celular |
| Sair volta a 100% | Desligar o reforço volta o som a 100% na hora |
| Equalizer APO | Efeito de ganho do próprio Android (`LoudnessEnhancer`), sem instalar mais nada |

Com o app aberto, os botões de volume também passam do máximo, mesmo sem a opção de Acessibilidade.

## Usar

- **Cápsula**: toque ou arraste. Ajusta de 5 em 5%, com uma vibração leve a cada passo e mais
  firme nas marcas de 200, 300 e 400%.
- **Volume do celular**: o cartão ao lado da cápsula mostra o volume de mídia atual. O reforço
  multiplica esse valor, então comece com o volume do celular no máximo. Toque para ajustar.
- **Avisos**: acima de 300% o som pode distorcer. Com fone conectado e reforço acima de 200%, o app
  lembra do risco para a audição.
- **Alcance**:
  - *Todo o som* (padrão): reforça tudo o que o celular toca.
  - *Só players*: reforça os apps de música e vídeo que se anunciam ao Android (Spotify, YouTube
    Music, Poweramp, VLC e outros). Use se o volume não mudar no modo *Todo o som*. Depois de
    trocar, dê pause e play de novo na música.

Tema claro e escuro seguem o sistema. Leitores de tela (TalkBack) leem a cápsula como um controle
deslizante, e ela também responde a teclado e controle (setas, PgUp/PgDn, Home/End).

## Como funciona

O Android não deixa um app subir o volume além do máximo do sistema, mas deixa ligar efeitos de
áudio. O UPsound usa o `LoudnessEnhancer`, que aplica ganho em milibéis com um compressor embutido.
O compressor segura os picos, então distorce menos que um ganho puro.

- 100% = 0 dB · 200% = +6 dB · 300% = +9,5 dB · 500% = +14 dB (o mesmo cálculo do Windows).
- *Todo o som* liga o efeito na sessão 0, a mistura final do celular. O Android marca esse uso como
  obsoleto, mas a maioria dos aparelhos ainda aceita. Se o celular recusar, o app avisa e sugere
  *Só players*.
- *Só players* escuta o aviso `ACTION_OPEN_AUDIO_EFFECT_CONTROL_SESSION` que os players mandam ao
  começar a tocar e liga o efeito em cada sessão. É o caminho que o Android garante.
- Os efeitos vivem num serviço em primeiro plano (`specialUse`). Desligar o reforço encerra o serviço
  e o som volta a 100% na hora. Com o reforço desligado, o UPsound não roda nada em segundo plano.
- Ligações não passam pelo reforço.

Permissões: ajustar áudio (`MODIFY_AUDIO_SETTINGS`), notificação, serviço em primeiro plano e
iniciar com o celular. Sem internet. O serviço de Acessibilidade é opcional e só observa os botões
de volume. Ele não lê nada da tela.

## Compilar

Projeto Android em Java, sem bibliotecas externas (o APK tem menos de 100 KB).

```sh
cd android
./gradlew assemblePadraoRelease assembleCompletoRelease
```

Gera `app/build/outputs/apk/padrao/release/app-padrao-release.apk` e o equivalente `completo`. Precisa do JDK 17 e do Android SDK
(o Android Studio já traz os dois). O GitHub Actions (`.github/workflows/android.yml`) compila a cada
push e publica em Releases quando recebe uma tag `android-v*`:

```sh
git tag android-v1.0 && git push origin android-v1.0
```

### Assinatura

Sem configuração, o APK sai assinado com a chave de depuração. Para publicar atualizações que
instalam por cima, gere uma chave uma vez:

```sh
keytool -genkeypair -keystore upsound.jks -alias upsound -keyalg RSA -keysize 2048 -validity 10000
```

e cadastre no GitHub (*Settings > Secrets and variables > Actions*): `UPSOUND_KEYSTORE_BASE64`
(saída de `base64 -w0 upsound.jks`), `UPSOUND_KEYSTORE_PASSWORD`, `UPSOUND_KEY_ALIAS` e
`UPSOUND_KEY_PASSWORD`. Localmente, as mesmas variáveis funcionam (`UPSOUND_KEYSTORE` com o caminho
do arquivo). APKs com chaves diferentes não instalam um por cima do outro: desinstale antes de trocar.

## Arquivos

- `Boost.java`: estado (nível, ligado, alcance) e o único lugar que o altera.
- `BoostEngine.java`: o motor de áudio (`LoudnessEnhancer` global ou por player).
- `BoostService.java`: segundo plano, notificação e escuta dos players.
- `BoostTile.java`: bloco das Configurações rápidas.
- `BoostWidget.java`: widget da tela inicial.
- `VolumeKeyService.java`: botões de volume além do máximo (Acessibilidade).
- `BootReceiver.java`: iniciar com o celular.
- `MainActivity.java` e `ui/`: a tela, a cápsula, o controle segmentado e o aviso flutuante.
