# Contribuir com o SMB Display

[English](#english) · [Visão geral](README.md) · [Operação técnica](docs/OPERACAO.md)

## Relatar um problema

Indique a versão, a resolução e a escala aproximadas das telas envolvidas, os passos e o que esperava ver. Para uma passagem, diga a borda e o sentido. Para uma janela, informe o aplicativo, o modificador e se o encaixe falha em todas as zonas ou apenas nas menores. Se possível, reproduza com o simulador e um layout fictício.

Evite publicar dados que permitam identificar a sua mesa ou arquivos de trabalho. [Privacidade](PRIVACY.md)

## Compilar e testar

No Windows 11 x64, instale o PowerShell 7, o Visual Studio 2022 com MSVC x64 e o Windows SDK. Abra o terminal na raiz do projeto e escolha o comando para o teste desejado.

```powershell
# Geometria e zonas, sem a camada de janelas
pwsh -NoProfile -File .\tools\build.ps1 -Target Geometry -Rebuild

# Testes completos e versão Release
pwsh -NoProfile -File .\tools\build.ps1 -Rebuild

# Testes com verificações de desenvolvimento
pwsh -NoProfile -File .\tools\build.ps1 -Target Tests -Configuration Debug -Rebuild
```

Os testes nativos usam janelas próprias ocultas e registram temporariamente **Ctrl + Alt + Shift + F6** e **Ctrl + Alt + Shift + F7**. O teste de macros usa F14 e Shift + F14 em uma janela de teste. Mantenha as combinações livres. A suíte não liga o controle real do mouse.

Os testes geram imagens sintéticas em `build/Release/studio-*.png` e `build/Release/desk-*.png`. As fotos de teste usam pixels fictícios e preservam a área de transferência. [O teste gráfico](tests/studio_tests.cpp) usa telas fictícias. Para revisar um gesto, abra o programa manualmente e comece por **Simular**.

Para verificar ou empacotar o executável, encerre a instância da bandeja, conecte duas telas em modo estendido e deixe os atalhos padrão livres. O empacotamento já inclui a verificação. Os arquivos ficam em `dist/`.

```powershell
pwsh -NoProfile -File .\tools\pack.ps1
```

## Onde alterar

| Componente | Implementação | Exemplo de teste |
| --- | --- | --- |
| Passagens e colisões | [Geometria](src/geometry.cpp) | [Movimento](tests/geometry_tests.cpp) |
| Zonas e âncoras | [Zonas](src/zones.cpp) | [Layout](tests/zones_tests.cpp) |
| Mapa e desfazer | [Editor](src/zone_editor.cpp) e [posição física](src/desk_edit.cpp) | [Gestos](tests/editor_tests.cpp) |
| Perfis e gravação | [Perfis](src/profiles.cpp) e [gravação conjunta](src/desk_store.cpp) | [Recuperação](tests/profile_tests.cpp) |
| Suspensão e ativação | [Emergência](src/safety.cpp) e [entrada](src/input.cpp) | [Suspensão](tests/safety_tests.cpp) |
| Mesas e telas extras | [Calibração e conexão](src/config.cpp) e [perfis](src/profiles.cpp) | [Passagens e versões](tests/desk_tests.cpp) |
| Reconhecimento e captura | [Contornos](src/recognition.cpp) e [fotos](src/photo.cpp) | [Seleção e atalhos](tests/desk_tests.cpp) |
| Encaixe | [Janelas](src/snap.cpp) | [Posicionamento](tests/snap_tests.cpp) |

Envie uma mudança por vez, descreva o cenário e inclua um teste de regressão quando possível. Preserve a prioridade da emergência e a separação entre matemática e Win32. Informe o que foi testado manualmente, o que passou na suíte e o que continua sem teste. Revise `git diff --cached` para manter configurações pessoais e arquivos gerados fora da contribuição.

## English

For a bug report, include the version, approximate display dimensions and scale, the steps, the expected result and what happened. For cursor routing, mention the edge and direction. For snapping, include the app, modifier and approximate zone size. Try a synthetic layout in the simulator. Keep personal files and raw diagnostics out of public issues. [Privacy](PRIVACY.md#english)

Use the [Windows build instructions](README.en.md#build-from-source). The first command block above runs geometry tests, a full Release build and Debug tests, respectively. Native tests use hidden windows and temporarily register **Ctrl + Alt + Shift + F6** and **Ctrl + Alt + Shift + F7**. They leave real mouse routing disabled. The macro test checks F14 and Shift + F14 on a hidden test window. The visual tests render sample layouts in memory. Capture tests use synthetic pixels and leave the desktop clipboard untouched.

To package the application, exit the tray instance, use two extended displays, free the default shortcuts and run the packaging command above. It verifies the Release executable and writes a portable folder and ZIP to `dist/`. Packages built with a custom calibration contain local data.

Keep changes focused. Include a regression test when practical. Preserve emergency suspension and the separation between geometry and Win32. List automated results, manual checks and outstanding work. Review the staged diff for local data and generated files.
