<p align="center">
  <a href="https://simbaproduz.com"><img src=".github/logo.png" width="128" alt="SIMBAproduz"></a>
</p>

<h1 align="center">SMB Display</h1>

<p align="center">
  <strong>O cursor atravessa as telas no ponto em que elas se encontram na sua mesa.</strong><br>
  Marque o espaço que o notebook cobre no monitor de trás e encaixe janelas na área visível.
</p>

<p align="center">
  <a href="#como-compilar"><img src="https://img.shields.io/badge/v0.5.0-ff1b8d?style=flat-square" alt="Prévia 0.5.0"></a>
  <img src="https://img.shields.io/badge/Windows-11%20x64-27669e?style=flat-square" alt="Windows 11 x64">
  <a href="src"><img src="https://img.shields.io/badge/C%2B%2B20-Win32-5346aa?style=flat-square" alt="C++20 e Win32"></a>
  <a href="LICENSE"><img src="https://img.shields.io/badge/MIT-168565?style=flat-square" alt="Licença MIT para o código"></a>
</p>

<p align="center">
  <a href="https://github.com/smbprdz/smb-display/archive/refs/heads/main.zip" title="Baixar o código-fonte em ZIP"><strong>Baixar código</strong></a> ·
  <a href="#como-compilar">Compilar</a> ·
  <a href="#primeiro-uso">Guia</a> ·
  <a href="README.en.md">English</a>
</p>

<p align="center">
  <img src="docs/media/passagens.gif" width="920" alt="O ponto verde sai do notebook pela esquerda, volta, atravessa o topo nos dois sentidos e repete o percurso à direita. O editor mostra as zonas ao redor do notebook.">
</p>
<p align="center"><sub>O ponto verde é o cursor do simulador. Demonstração do editor com duas telas fictícias. <a href="docs/media/mesa.png">Ver imagem estática</a></sub></p>

## Uma mesa, um mapa

Se o notebook esconde parte do monitor de trás, desenhe o contorno dele no mapa. O mouse passa pelo topo e pelas laterais nos dois sentidos. Para encaixar uma janela, segure **Shift**, arraste pela barra de título e solte o mouse na [zona destacada](docs/media/zona.png). Depois solte Shift.

### O que mudou na 0.5.0

- **[Reconhecer minha mesa](docs/media/mesas.png)** cria uma versão a partir das janelas visíveis. Quando as bordas delimitam um vão na parte de baixo, o editor sugere ali o notebook. Confira a prévia antes de salvar.
- **Mesas** guarda até 16 versões, cada uma com suas passagens, ajuste do cursor e [perfis de zonas](docs/media/perfis.png). Duplique a mesa antes de experimentar outra disposição. As [zonas ancoradas](docs/media/encaixe.png) acompanham o notebook.
- **[Telas extras](docs/media/telas.png)** liga uma TV ou outro monitor a uma borda do par principal. Escolha a faixa de saída, volte pela borda oposta e desenhe zonas na nova tela. Desconectar a TV preserva a mesa.
- **[Capturas](docs/media/capturas.png)** oferece recorte por retângulo ou pela área visível de uma janela. A seleção vai para a área de transferência. Também é possível atribuir o atalho a um botão programável no software do mouse.

## Como compilar

A prévia 0.5.0 está disponível em código-fonte. O ZIP contém o projeto para compilar. Use **Windows 11 x64**, **PowerShell 7** e **Visual Studio 2022** com a carga de trabalho **Desenvolvimento para desktop com C++**, MSVC x64 e Windows SDK.

Extraia o ZIP, abra a pasta que contém `VERSION` e execute o comando abaixo no PowerShell.

```powershell
pwsh -NoProfile -File .\tools\build.ps1 -Rebuild
```

O comando compila o projeto e executa os testes. Quando o terminal mostrar **PASS** e o caminho do executável, abra `build\Release\SMBDisplay.exe`. Para uso diário, copie o executável e o [manual](docs/LEIA-ME.txt) para uma pasta com permissão de gravação.

## Primeiro uso

1. Selecione **Estender** no Windows. A primeira abertura manual começa em pausa.
2. Em **Opções**, confira as telas de trás e da frente. Ajuste o retângulo listrado no mapa ou clique em **Reconhecer minha mesa** e revise a sugestão.
3. Se houver outra tela, escolha o caminho em **Telas extras**. Para manter as três saídas do notebook, ligue a tela extra ao monitor de trás.
4. Pressione **P** para simular as passagens com o ponto verde. Pressione **P** outra vez para sair da simulação.
5. Clique em **Salvar e ativar**. O programa verifica o atalho de emergência e o ícone fica verde. **Só salvar** mantém a pausa. Ao editar uma mesa ativa, use **Salvar e voltar**.

> **Para suspender imediatamente**, use **Ctrl + Alt + Shift + F10**. A emergência interrompe o cursor personalizado e o encaixe, inclusive durante um teste.

### Atalhos padrão

| Atalho | Ação |
| --- | --- |
| **Ctrl + Alt + F8** | Abrir **Editar mesa** com o notebook e as zonas |
| **H** ou **N** no editor | Selecionar o notebook ou desenhar uma zona |
| **M** ou **T** no editor | Gerenciar mesas ou telas extras |
| **Print Screen** ou **Ctrl + Alt + F9** | Arrastar um retângulo para copiar |
| **Shift + Print Screen** ou **Ctrl + Alt + Shift + F9** | Escolher a janela ou o menu visível |
| **Esc** ou botão direito durante o recorte | Cancelar a captura |
| **Ctrl + Z** ou **Ctrl + Y** | Desfazer ou refazer alterações no mapa |
| **Ctrl + Alt + Shift + 1 a 9** | Mover a janela ativa para uma zona |
| **Ctrl + Alt + Shift + 0** | Recuperar a posição anterior, quando disponível |

Os atalhos de foto funcionam com a mesa ativa e o editor fechado. Cole com **Ctrl + V**. Se o Windows reservar Print Screen, use o atalho alternativo. Para usar o mouse, configure um botão para **Ctrl + Alt + F9** e segure **Shift** junto do botão para escolher uma janela.

Um clique no ícone da bandeja também abre o editor. Ao fechar, o aplicativo tenta retomar uma sessão que já estava ativa. **Iniciar com o Windows** e **Ativar o cursor na mesa reconhecida** são opções independentes na bandeja.

## Compatibilidade e privacidade

O SMB Display usa um par principal e aceita telas extras. Funciona localmente, sem PowerToys, serviço, driver próprio ou conta. Configurações e perfis ficam ao lado do executável. [Como os dados são tratados](PRIVACY.md)

Algumas janelas exigem uma área maior ou usam uma barra de título própria. No Windows Terminal, arraste pelo espaço vazio ao lado das abas. Para terminais elevados, a opção **Reabrir como administrador** pede consentimento ao Windows e vale para o programa inteiro. Pause em jogos que confinam o cursor. A opção **Pausar em tela cheia** fica em **Opções**. DPI misto e reconexão de monitores ainda precisam de testes em mais equipamentos.

[Guia técnico](docs/OPERACAO.md) · [Contribuir e testar](CONTRIBUTING.md) · [Licença MIT](LICENSE) · [Marca e créditos](NOTICE.md)

---

<p align="center">Feito por <a href="https://simbaproduz.com"><strong>SIMBAproduz</strong></a></p>
