# Audire

*Audire*, "ouvir" em latim. Um plugin gxs.

Plugin que transmite o áudio da sua DAW em tempo real. A outra pessoa abre um link no navegador e ouve, sem instalar nada nem criar conta. O áudio vai direto do seu computador para o dela (P2P, WebRTC). O servidor só apresenta os dois lados.

## 1. Colocar o código no GitHub

1. Crie uma conta em github.com e um repositório **público** chamado `audire`, vazio.
2. Na página do repositório, clique em **uploading an existing file**.
3. Abra a pasta descompactada, selecione **tudo o que está dentro dela** e arraste para a página. Confirme em **Commit changes**.
4. Confira se a pasta `.github` apareceu. No Mac ela fica oculta: aperte `Cmd + Shift + .` no Finder antes de selecionar.

## 2. Baixar o plugin compilado

1. Abra a aba **Actions** e entre em **Compilar plugin**. Espere o sinal verde.
2. No fim da página, em **Artifacts**, baixe `Audire-Windows` ou `Audire-Mac` e descompacte.
3. Copie para a pasta de plugins:
   - **Windows:** a pasta `Audire.vst3` inteira para `C:\Program Files\Common Files\VST3`
   - **Mac:** `Audire.vst3` para `/Library/Audio/Plug-Ins/VST3` e, se usa Logic, `Audire.component` para `/Library/Audio/Plug-Ins/Components`
4. No Mac, o plugin não tem assinatura paga da Apple. Se ele for bloqueado, rode no Terminal:
   `sudo xattr -dr com.apple.quarantine /Library/Audio/Plug-Ins/VST3/Audire.vst3`
   Para o Logic, faça o mesmo com o caminho do `Audire.component`.
5. Procure plugins novos na DAW.

## 3. Colocar o servidor no ar (grátis)

1. Crie uma conta em cloudflare.com.
2. Em **Workers & Pages**, crie um projeto importando um repositório do GitHub e escolha `audire`.
3. Deixe o campo de build vazio e o comando de deploy em `npx wrangler deploy`. O nome do projeto precisa ser `audire`.
4. Copie o endereço gerado, parecido com `audire.seu-nome.workers.dev`.

Os nomes dos menus podem mudar um pouco. Um teste só no seu computador dispensa a Cloudflare: com o Node.js instalado, rode `node server/dev.mjs` e use `http://localhost:8787` no plugin.

## 4. Usar

1. Coloque o **Audire** por último no master. Se usa correção de sala ou de fone, ponha antes dela.
2. Na primeira vez, cole o endereço do servidor no cartão **Link** e clique em **Salvar**.
3. Escreva o nome da faixa e o seu nome no topo. É o que aparece no site.
4. Ligue a chave **Compartilhar**, clique em **Copiar** e mande o link. A pessoa clica em **Ouvir**.

- O **knob de envio** muda só o volume de quem ouve. Dois cliques voltam para 0 dB.
- O bpm e o tempo da música vêm da DAW.
- Clique na marca **gxs** para ver a versão, criar um link novo ou trocar de servidor.
- Arraste o canto da janela para mudar o tamanho.
- O link é sempre o mesmo. Quem o tiver ouve enquanto você estiver no ar e vê o nome da faixa. **Novo link** invalida o antigo. Use uma cópia do plugin por vez.

## Limites desta versão

- Até 8 ouvintes. Cada um usa o seu upload: 256 kbps por pessoa na qualidade padrão.
- Algumas redes, principalmente 4G e provedores com CGNAT, bloqueiam conexão direta. A página avisa. Resolver esses casos exige um servidor TURN, que não está incluído.
- Numa conexão P2P, quem ouve pode descobrir o seu IP, e você o dele.
- Opus tem perda. Em 256 kbps serve bem para avaliar uma mix, mas mande o WAV para aprovar a master.

## Desenvolvimento

`cmake -S . -B build -DAPP_TESTS=ON && cmake --build build --config Release` e depois `python3 test/e2e.py <caminho do PluginTeste>` (precisa de Node.js e Playwright).

## Licença

AGPLv3, a mesma opção de licença aberta usada pelo JUCE. Quem distribuir o plugin precisa oferecer o código-fonte. Para distribuir com código fechado é necessário rever a licença do JUCE, que pode exigir a versão comercial. Também usa libdatachannel (MPL 2.0), libjuice (MPL 2.0), Opus, libSRTP e usrsctp (BSD), e Mbed TLS (Apache 2.0). As fontes Geist e Source Serif 4 estão sob a SIL Open Font License, incluída em `assets`.
