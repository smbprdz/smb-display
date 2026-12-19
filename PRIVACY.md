# Privacidade

[English](#english) · [SMB Display](README.md)

O SMB Display funciona localmente. O programa não envia telemetria, não requer conta e não grava a tela ou o texto digitado.

## Durante o uso

- Consulta os monitores conectados, a área útil, a orientação e o DPI. Identificadores locais ajudam a reconhecer a mesma mesa.
- Quando ativo, processa o movimento do mouse e pode consultar dados de movimento relativo nas bordas. Usa atalhos globais e verifica o estado das teclas modificadoras durante o arrasto.
- Para encaixar janelas, usa eventos do Windows, dimensões das janelas e informações do processo de destino. Pode conferir o nome do executável, a sessão e o nível de acesso. A memória de zonas por aplicativo é opcional.
- Se você habilitar **Iniciar com o Windows**, o aplicativo cria um atalho na pasta Inicializar do seu usuário. Desmarque essa opção antes de mover ou remover o programa.

## O que fica na pasta

| Arquivo | Conteúdo |
| --- | --- |
| `SMBDisplay.json` | Identificação local das telas, posição do notebook, áreas bloqueadas, preferências, atalhos e lista de pausa |
| `SMBDisplay.zonas.<mesa>.json` | Perfis, nomes, coordenadas de zonas e associações de aplicativos habilitadas por você |
| `*.bak` e `*.pending` | Cópias anteriores e dados temporários de recuperação de uma gravação |

Para compartilhar um desenho, use **Perfis → Exportar**. O arquivo exportado omite os identificadores físicos e as associações com executáveis. Confira os nomes de zonas e perfis antes de enviar. Para relatar um erro, use medidas de exemplo e evite anexar a pasta do programa, diagnósticos brutos ou capturas do seu desktop.

Para remover os dados locais, desative o início automático, use **Sair** na bandeja e exclua apenas os arquivos do SMB Display que você deseja descartar. Perfis exportados ficam onde você os salvou.

## English

SMB Display runs locally. It does not send telemetry, require an account, record the screen or log typed text.

- It reads the display layout, work areas, orientation and DPI. Local identifiers help recognize a desk.
- While active, it processes mouse movement and may read relative motion at screen edges. It registers global shortcuts and checks modifier keys during a drag.
- Window snapping uses Windows events, window bounds and information about the target process. This can include the executable name, session and access level. Remembering a zone by app is optional.
- Optional sign-in startup creates a shortcut in your Windows Startup folder. Turn it off before moving or removing the program.

The executable folder contains `SMBDisplay.json` for display identifiers, calibration, exclusions, settings and shortcuts. Files named `SMBDisplay.zonas.<desk>.json` store profiles, zone names, positions and any enabled app rules. Backup and recovery files use `.bak` and `.pending`.

Use **Perfis → Exportar** to share a layout without physical display identifiers or app rules. Review profile and zone names first. Use sample dimensions in public bug reports. Keep personal configuration files, unedited diagnostics and desktop screenshots private.

To remove local data, turn off startup, choose **Sair** in the tray menu and delete the SMB Display files you no longer need. Exported profiles remain wherever you saved them.
