# Privacidade

[English](#english) · [SMB Display](README.md)

O SMB Display funciona localmente, sem conta ou telemetria. Não registra o que você digita. Há dois comandos com acesso diferente à área de trabalho.

- **Reconhecer minha mesa** consulta posições e dimensões de janelas visíveis para montar uma proposta. Não lê títulos nem captura pixels.
- **Capturas** congela a imagem das telas conectadas em memória quando você usa o atalho. O modo Janela copia os pixels visíveis no retângulo destacado, inclusive sobreposições. Confira a seleção antes de soltar o mouse. Esc ou o botão direito cancela. Só a seleção confirmada vai para a área de transferência. O SMB Display não salva fotos em disco. O histórico e a sincronização da área de transferência dependem do Windows.

## Durante o uso

- Consulta os monitores conectados, a área útil, a orientação e o DPI. Identificadores locais ajudam a reconhecer a mesma mesa.
- Quando ativo, processa o movimento do mouse e pode consultar dados de movimento relativo nas bordas. Usa atalhos globais e verifica o estado das teclas modificadoras durante o arrasto.
- Para encaixar janelas, usa eventos do Windows, dimensões das janelas e informações do processo de destino. Pode conferir o nome do executável, a sessão e o nível de acesso. A memória de zonas por aplicativo é opcional.
- Se você habilitar **Iniciar com o Windows**, o aplicativo cria um atalho na pasta Inicializar do seu usuário. Desmarque essa opção antes de mover ou remover o programa.

## O que fica na pasta

| Arquivo | Conteúdo |
| --- | --- |
| `SMBDisplay.json` | Identificação local das telas, posição do notebook, áreas bloqueadas, preferências, atalhos e lista de pausa |
| `SMBDisplay.zonas.<mesa>.json` | Versões da mesa, calibrações, passagens, perfis, coordenadas das zonas, identificadores de telas extras e regras por aplicativo |
| `*.bak` e `*.pending` | Cópias anteriores e dados temporários de recuperação de uma gravação |

Para compartilhar um desenho, use **Perfis → Exportar**. O arquivo exportado inclui apenas as zonas do par principal e omite identificadores físicos e associações com executáveis. Confira os nomes de zonas e perfis antes de enviar. Para relatar um erro, use medidas de exemplo e evite anexar a pasta do programa, diagnósticos brutos ou capturas do seu desktop.

Para remover os dados locais, desative o início automático, use **Sair** na bandeja e exclua apenas os arquivos do SMB Display que você deseja descartar. Perfis exportados ficam onde você os salvou.

## English

SMB Display runs locally without an account or telemetry. It does not log typed text. Two features access the desktop in different ways.

- **Reconhecer minha mesa** reads visible window positions and dimensions to suggest a layout. It does not read window titles or capture pixels.
- **Capturas** freezes an image of the connected screens in memory when you press a capture shortcut. Window mode copies the visible pixels inside the highlighted rectangle, including overlapping content. Check the selection before releasing the mouse. Press Esc or right-click to cancel. Only the confirmed selection goes to the clipboard. SMB Display does not save photos to disk. Windows controls clipboard history and synchronization.

### During use

- It reads the display layout, work areas, orientation and DPI. Local identifiers help recognize a desk.
- While active, it processes mouse movement and may read relative motion at screen edges. It registers global shortcuts and checks modifier keys during a drag.
- Window snapping uses Windows events, window bounds and information about the target process. This can include the executable name, session and access level. Remembering a zone by app is optional.
- Optional sign-in startup creates a shortcut in your Windows Startup folder. Turn it off before moving or removing the program.

The executable folder contains `SMBDisplay.json` for display identifiers, calibration, exclusions, settings and shortcuts. Files named `SMBDisplay.zonas.<desk>.json` store desk versions, calibrations, crossings, profiles, zone names and positions, extra monitor identifiers and enabled app rules. Backup and recovery files use `.bak` and `.pending`.

Use **Perfis → Exportar** to share zones for the main pair without physical display identifiers or app rules. Review profile and zone names first. Use sample dimensions in public bug reports. Keep personal configuration files, unedited diagnostics and desktop screenshots private.

To remove local data, turn off startup, choose **Sair** in the tray menu and delete the SMB Display files you no longer need. Exported profiles remain wherever you saved them.
