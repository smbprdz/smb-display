<p align="center">
  <a href="https://simbaproduz.com"><img src=".github/logo.png" width="128" alt="SIMBAproduz"></a>
</p>

<h1 align="center">SMB Display</h1>

<p align="center">
  <strong>O cursor atravessa as telas no ponto em que elas se encontram na sua mesa.</strong><br>
  Marque o espaço que o notebook cobre no monitor de trás e encaixe janelas na área visível.
</p>

<p align="center">
  <a href="#como-compilar"><img src="https://img.shields.io/badge/v0.4.0-ff1b8d?style=flat-square" alt="Prévia 0.4.0"></a>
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

Imagine um notebook na frente de uma TV. A parte de baixo da imagem fica escondida, mas ainda há espaço para trabalhar dos dois lados e acima dele. No SMB Display, você desenha o contorno do notebook uma vez e usa esse mesmo mapa para o cursor e para as janelas.

- **Atravesse pelas três bordas.** Saia pela esquerda, pela direita ou pelo topo e volte pelo mesmo lado. Ajuste cada passagem e a velocidade entre telas.
- **Encaixe com Shift.** [Desenhe zonas](docs/media/zona.png) no espaço livre. Segure **Shift**, arraste a janela pela barra de título e solte o mouse sobre a área destacada. Depois solte Shift.
- **Mude o layout sem recalibrar.** Salve [perfis](docs/media/perfis.png) para cada atividade. Se mudar a altura do notebook, as [zonas ancoradas](docs/media/encaixe.png) podem acompanhar o ajuste. O editor avisa sobre conflitos e conserva os desenhos.

## Como compilar

A prévia 0.4.0 está disponível em código-fonte. O ZIP contém o projeto para compilar. Use **Windows 11 x64**, **PowerShell 7** e **Visual Studio 2022** com a carga de trabalho **Desenvolvimento para desktop com C++**, MSVC x64 e Windows SDK.

Extraia o ZIP, abra a pasta que contém `VERSION` e execute o comando abaixo no PowerShell.

```powershell
pwsh -NoProfile -File .\tools\build.ps1 -Rebuild
```

O comando compila o projeto e executa os testes. Quando o terminal mostrar **PASS** e o caminho do executável, abra `build\Release\SMBDisplay.exe`. Para uso diário, copie o executável e o [manual](docs/LEIA-ME.txt) para uma pasta com permissão de gravação.

## Primeiro uso

1. Coloque as duas telas no modo **Estender** do Windows. A primeira abertura manual começa com o motor suspenso.
2. Em **Opções**, confira qual tela está atrás e qual está à frente. No mapa, arraste o retângulo listrado e ajuste as alças até cobrir o que o notebook esconde.
3. Pressione **P** e arraste o ponto verde pelas três bordas. Pressione **P** de novo para sair do simulador.
4. Mantenha **Ctrl + Alt + Shift + F10** pressionado por um instante. Quando o rodapé confirmar a emergência, use **Teste real 15 s**.
5. Clique em **Aplicar tudo**. Para usar continuamente, abra o menu do ícone na bandeja e escolha **Ativar cursor**. O ícone fica verde quando o motor está ativo.

> **Para suspender imediatamente**, use **Ctrl + Alt + Shift + F10**. A emergência interrompe o cursor personalizado e o encaixe, inclusive durante um teste.

### Atalhos padrão

| Atalho | Ação |
| --- | --- |
| **Ctrl + Alt + F8** | Abrir **Editar mesa** com o notebook e as zonas |
| **H** ou **N** no editor | Selecionar o notebook ou desenhar uma zona |
| **Ctrl + Z** ou **Ctrl + Y** | Desfazer ou refazer alterações no mapa |
| **Ctrl + Alt + Shift + 1 a 9** | Mover a janela ativa para uma zona |
| **Ctrl + Alt + Shift + 0** | Recuperar a posição anterior, quando disponível |

Um clique no ícone da bandeja também abre o editor. Ao fechar, o aplicativo tenta retomar uma sessão que já estava ativa. **Iniciar com o Windows** e **Ativar o cursor na mesa reconhecida** são opções independentes na bandeja.

## Compatibilidade e privacidade

O SMB Display trabalha com um par de telas por vez. Funciona localmente, sem PowerToys, serviço, driver próprio ou conta. Configurações e perfis ficam ao lado do executável. [Como os dados são tratados](PRIVACY.md)

Algumas janelas exigem uma área maior ou usam uma barra de título própria. No Windows Terminal, arraste pelo espaço vazio ao lado das abas. Se o aplicativo estiver elevado, o encaixe pode ser recusado. Mantenha a suspensão em jogos com captura exclusiva. DPI misto e reconexão de monitores ainda precisam de testes em mais equipamentos.

[Guia técnico](docs/OPERACAO.md) · [Contribuir e testar](CONTRIBUTING.md) · [Licença MIT](LICENSE) · [Marca e créditos](NOTICE.md)

---

<p align="center">Feito por <a href="https://simbaproduz.com"><strong>SIMBAproduz</strong></a></p>
