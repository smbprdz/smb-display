# Operação técnica do SMB Display

## Requisitos

Para uso, Windows 11 x64 e um par em modo estendido. Extraia os arquivos para uma pasta gravável. Não é necessário instalar um serviço, cadastrar tarefas, alterar o mouse nem executar como administrador. Uma instância por sessão. Não há atualização automática ou comunicação de rede.

Para compilar, use PowerShell 7 e Visual Studio 2022 com C++ para desktop, MSVC x64, RC e SDK Windows com C++/WinRT. A bancada usou o toolset 14.44 e SDK 10.0.26100. O script descobre a instalação com vswhere. O runtime C++ é vinculado estaticamente. O JSON usa Windows.Data.Json. A composição é GDI+ e as janelas usam Per Monitor V2.

## Comandos seguros

| Comando | Resultado |
| --- | --- |
| `pwsh -NoProfile -File tools/build.ps1 -Rebuild` | Compila Release x64, roda testes e vincula a aplicação |
| `pwsh -NoProfile -File tools/build.ps1 -Target Geometry` | Compila e testa a matemática isoladamente |
| `pwsh -NoProfile -File tools/build.ps1 -Target Tests -Configuration Debug` | Executa os grupos de teste com verificações de desenvolvimento |
| `pwsh -NoProfile -File tools/verify.ps1` | Confere arquitetura, versão, configuração ausente e corrompida e fila de emergência |
| `pwsh -NoProfile -File tools/measure.ps1` | Mede repouso com bandeja suspensa, sem hook, em 30 amostras de um segundo após estabilização |
| `pwsh -NoProfile -File tools/pack.ps1` | Revalida o binário, cria pasta e ZIP em dist e confere cada entrada por SHA-256 |

Use um checkout limpo. Para impedir sobrescrita, escolha outro diretório com `-OutputRoot` em um novo empacotamento. A opção `-Calibration` de verify e pack aceita o caminho para um JSON local válido desta máquina. O pacote resultante leva o sufixo local e é privado. Para compartilhar uma compilação, gere outro pacote sem esse argumento.

Em um sistema com compilador C++20, a matemática também pode ser exercitada sem Win32.

```sh
c++ -std=c++20 -O2 -Isrc -DSMB_GEOMETRY_ONLY src/geometry.cpp src/zones.cpp tests/geometry_tests.cpp tests/zones_tests.cpp -o geometry-tests
./geometry-tests
```

## Executável

| Argumento | Comportamento |
| --- | --- |
| Nenhum ou `--mesa` | Abre Editar mesa na instância existente ou inicia uma sessão manual suspensa com editor e bandeja |
| `--suspenso` | Somente bandeja, motor suspenso |
| `--diagnostico` | Consulta monitores e configuração e encerra sem hook |
| `--verificar` | Registra as teclas, testa a fila e o temporizador numa instância sem permissão de ativação e libera os registros |
| `--calibrar` ou `--zonas` | Compatibilidade com chamadas antigas. Ambos abrem o mesmo painel de `--mesa` |
| `--reconhecer` | Prévia com contagens e geometria, sem hook, alteração, leitura de título ou captura de pixels. Código 2 se a proposta não for utilizável |
| `--verificar-zonas` | Recalcula as áreas sem mover janelas ou escrever perfis. Código 2 para perfil inválido ou conflitos |
| `--estado` | Lê da janela de controle o estado dos módulos e atalhos sem suspender |
| `--medir` | Bandeja suspensa por 35 segundos e encerramento automático, comandos de ativação desabilitados |

Para obter texto ao invés de uma caixa de diálogo nos comandos de diagnóstico, redirecione a saída padrão ao iniciar o processo. O executável de subsistema gráfico precisa ser aguardado. Um argumento isolado não autoriza a interceptação. A partida automática depende de um vínculo local explícito e de todas as verificações abaixo.

## Início automático

O menu da bandeja administra um único atalho SMB Display.lnk na pasta Inicializar do próprio usuário. Sem serviço, tarefa agendada ou escrita nas chaves Run. A opção de abrir na bandeja grava apenas o modo suspenso. A opção de ativar na mesa reconhecida grava no atalho uma referência à configuração física atual. O destino precisa ser a cópia que registrou o atalho. Links alheios são preservados. Remova o vínculo pelo menu antes de mover a pasta.

Os comandos abaixo são destinados à manutenção local, com o arquivo principal validado. Não são parte automática do build nem do pacote.

- `--configurar-inicio` registra a opção de ativação para a combinação presente e encerra sem instalar o hook. Executar somente a pedido do usuário.
- `--configurar-inicio-admin` muda o atalho automático já validado para pedir consentimento ao entrar no Windows. Só usar se solicitado. A remoção da opção pode ser feita na bandeja.
- `--verificar-inicio` lê e compara destino, argumentos e perfil sem gravar ou ativar nada.
- O Shell passa o identificador da mesa ao iniciar. São conferidos o atalho, o arquivo primário, a assinatura de vídeo, a sessão local, o desktop de entrada, a bandeja, o registro das duas teclas e uma resposta da fila independente. A fila de emergência recebe uma prova isolada antes da ativação. A ação manual exige Salvar e ativar, o teste explícito ou Ativar cursor e zonas na bandeja. A tecla de emergência serve para pausar.

O ícone verde sinaliza o motor ativo. O cinza com pausa sinaliza suspensão. Alterações de vídeo interrompem o processamento antes de reexaminar as telas. O retorno do par conhecido, do desbloqueio ou de uma tela cheia pode retomar o modo automático. Pausa manual e emergência impedem a retomada automática na sessão até ativação explícita. Editar mesa lembra se o motor estava ativo. Suspende o cursor e o encaixe enquanto a interface está aberta. Ao aplicar ou cancelar, verifica novamente o estado da sessão, os atalhos, a autorização e a topologia. Uma emergência durante a edição, uma troca de atalhos ou uma falha de gravação impede o retorno automático. Encerrar não remove o atalho. Não há sondagem constante. As tentativas após login ou alteração de monitores são limitadas.

## Configuração

Editar mesa mantém um rascunho em memória para a posição física, as preferências, os perfis e as zonas. O comando de salvamento verifica a configuração e as zonas de todos os perfis. Apenas os documentos modificados são substituídos. SMBDisplay.json.bak guarda a versão válida anterior da calibração. A recuperação da cópia exige revisão. O esquema 2 separa identificação de telas, calibração normalizada, cursor e preferências. O 3 inclui passagens de telas extras. O 4 grava escolhas diferentes dos padrões de captura. A leitura anterior continua válida. Um arquivo inválido ou assinatura incompatível deixa o motor parado. Renomeie os dois arquivos com o programa fechado para voltar à configuração genérica.

Desde a versão 0.1.1, o retângulo físico do notebook é o único limite usado para ocultação e travessias. O leitor aceita o esquema anterior, aproveita o último contorno externo salvo e descarta a base independente. Bloqueios extras desenhados manualmente e as preferências são preservados. Uma gravação com alteração usa o novo esquema. O JSON de origem permanece intacto no diagnóstico e na aplicação sem mudanças.

O documento `SMBDisplay.zonas.<mesa>.json` lê esquemas 1 a 3. O esquema 2 serve para a mesa única Principal. O 3 mantém um nome e até 15 outras versões, com suas calibrações e coleções de perfis sem recursão. Zonas extras usam um identificador local e ficam inativas quando ausentes. Exportar remove essas zonas e as associações por aplicativo. O atalho do editor é definido em SMBDisplay.json. A combinação antiga do perfil deixa de ser registrada. A exportação de um perfil mantém seu próprio esquema 1.

Quando ambos os arquivos precisam mudar, [saveDesk](../src/desk_store.cpp) cria um registro local transitório em SMBDisplay.json.pending. Primeiro grava os perfis, depois a calibração. Uma falha no segundo passo permite restaurar os dados anteriores do primeiro. Ao iniciar, a recuperação compara os documentos com o registro antes de completar ou desfazer o conjunto. Se encontrar uma alteração externa divergente, o programa falha em segurança e preserva os arquivos para revisão. Mantenha o registro privado junto dos dados durante a recuperação.

Use **H** para selecionar o notebook, **R** para redesenhá-lo, **B** para criar um bloqueio, **N** para desenhar uma zona e **P** para simular. A guia Cursor configura as passagens. O teste opcional de 15 segundos requer atalhos válidos e a simulação encerrada. Ao terminar, o editor volta em pausa.

Os identificadores locais são resumos não criptográficos do alvo de vídeo. O identificador visual DISPLAYn pode mudar sem invalidar a identidade do alvo. A assinatura de topologia inclui posições, modos, rotação e escala. Uma troca de conector também pode exigir revisão. O aplicativo aceita um par ativo e até 16 bloqueios adicionais. O identificador da mesa usa o par calibrado. A validação da sessão compara todas as telas e suas áreas úteis. Uma saída nova exige confirmação no editor. O login só autoriza o par registrado e telas extras já reconhecidas. A gravação mantém o nome do arquivo de zonas do par existente e a leitura aceita também a assinatura legada completa.

## Reconhecimento e passagens em 0.5.0

Reconhecer enumera contornos DWM em ordem de sobreposição. Exclui janelas próprias, minimizadas, ocultas, auxiliares e majoritariamente cobertas. Usa a área útil e compensa margens e intervalos. Requer limites laterais próximos à base e cobertura contínua acima do vão. Em caso ambíguo ou de conflito com travas preserva a calibração. A proposta é uma cópia com o perfil corrente reconstruído, sem reposicionar janelas nem ativar memória por aplicativo. Cada mesa se torna padrão somente quando salva.

Telas extras escolhe uma das quatro bordas do monitor de trás ou da frente. O movimento utiliza a primeira interseção, mapeia a posição relativa da faixa e compensa o deslocamento restante. O retorno é pela borda oposta da tela adicional. Windows é uma alternativa explícita. O seletor de zonas permite desenhar e aplicar modelos na tela extra. A simulação usa a mesma geometria e indica quando o ponto alcançou uma tela externa.

## Capturas em 0.5.0

RegisterHotKey registra Print Screen, Shift + Print Screen e a dupla opcional da macro enquanto a mesa estiver ativa, com conflitos independentes e sem hook de teclado. A tecla física e um botão programado que envie a mesma tecla têm a mesma função. Num 0 usa Ctrl para o segundo modo porque Shift pode produzir Insert. O diagnóstico informa cada registro. Não há escrita em driver ou Registro.

O seletor local congela o desktop em memória ao receber o comando. As bordas visíveis são amostradas antes de apresentar a camada. O modo Janela recorta os pixels visíveis do retângulo destacado, inclusive o que o cobre. Somente a seleção confirmada é enviada como CF_DIB para o clipboard. Perda de foco, troca de tela, emergência, botão direito e Esc cancelam. O limite é de 96 × 1.048.576 pixels na superfície virtual. A seleção de janelas não requer leitura de títulos. O reconhecimento de zonas é independente da captura.

Menus e capturas mantêm o trajeto do cursor. A preferência de pausa em tela cheia começa desligada em mesas novas e é sugerida desligada ao encaixar a primeira tela adicional. Bloqueios do sistema, pausa manual, desktop protegido e aplicativos da lista de pausa têm prioridade.

## Como interpretar a validação

O simulador usa as mesmas transformações de ponto, segmento e velocidade do adaptador Win32. O teste geométrico inclui interseções, reversões, cantos, fracionamento e sequências aleatórias reprodutíveis. O benchmark reporta tempo médio por evento em lotes e percentil 95 das médias dos lotes. O máximo de um lote não representa o pior evento individual.

Os testes de janela desenham exemplos sintéticos e criam controles ocultos. Os de emergência registram temporariamente atalhos globais. O ensaio de fila entrega uma mensagem sintética no processo de teste. Nenhum desses comandos instala o hook ou injeta eventos no sistema. A liberação manual exige um comando explícito e um novo teste da fila de emergência. A autorização é descartada se o estado mudar nesse intervalo. A partida opcional pelo atalho registrado obedece ao protocolo de início automático.

Ver diagnóstico e `--estado` preservam o estado do motor. Os contadores de travessias pertencem à ativação atual. Os encaixes manuais de terminal confirmados são contados durante a execução. A consulta não mostra títulos de janela nem o conteúdo de abas. A estatística de processamento local mede o trecho instrumentado do callback de movimento. O intervalo exclui a fila até a entrega, a atualização física da tela e a latência percebida. Os resultados de repouso incluem a bandeja, a fila de atalhos e a configuração carregada. O contador de CPU do processo pode não avançar em intervalos curtos.

## Restrições de compatibilidade

O motor usa a posição efetiva do desktop. Nas extremidades, Raw Input opcional pode recuperar uma tentativa contínua de saída ou um pequeno movimento após repouso. A decisão considera o instante do último movimento entregue em cada eixo. Contagens brutas não correspondem universalmente a pixels acelerados. Eventos injetados são ignorados. Uma aplicação que reposiciona o cursor por conta própria pode escapar à observação até o movimento seguinte. Apenas movimentos físicos tratados são substituídos. Os botões seguem para o Windows.

Ao perder o ambiente interativo, detectar confinamento, aplicativo excluído, mudança de topologia ou erro de posicionamento, o programa prioriza suspender e liberar o controle. Avisos de periféricos que mantêm a topologia e a área útil são verificados sem interromper a navegação. Avisos de vídeo param o motor imediatamente. No confinamento transitório do próprio laço de arrasto do Windows, os movimentos seguem para o sistema e o gesto de encaixe pode continuar. A detecção de tela cheia é heurística e distingue uma janela maximizada comum com moldura. Evite ativação em jogos com entrada exclusiva, sessões protegidas e aplicações elevadas. Teste arrastos e travessias rápidas na configuração real antes de usar em transmissão. A transposição não muda a configuração de monitores. O encaixe só é aplicado por gesto, atalho ou opções voluntárias do perfil.

## Zonas e perfis

A camada de geometria é C++20 sem Win32. Unidades normalizadas, limites exclusivos e pixels do desktop dão a base de cálculo. Cada região é resolvida contra a área útil do monitor e o contorno compartilhado com o cursor. Margens externas e metade do intervalo em cada lado determinam o retângulo visível. Coordenadas inválidas, áreas ocupadas e tamanhos insuficientes geram conflitos. O bloqueio de uma zona impede alteração e adaptação. Uma zona válida bloqueada continua recebendo janelas. Se duas zonas válidas se sobrepuserem, o ponteiro favorece a menor e, em empate, a última.

O editor usa GDI+ enquanto está aberto. A prévia de arrasto usa janelas Win32 transparentes à entrada. A integração usa EVENT_SYSTEM_MOVESIZESTART e EVENT_SYSTEM_MOVESIZEEND fora do processo, com WINEVENT_SKIPOWNPROCESS. Durante um arrasto válido, a prévia usa um temporizador de 16 ms. O evento de soltar o botão guarda temporariamente em memória a posição, o instante e os modificadores do gesto por até 650 ms. A leitura do estado de Shift ao soltar evita depender do atraso do aviso de fim de arrasto. O evento do botão segue normalmente para o Windows. Não há interceptação global de texto. O acesso a uma janela é limitado ao processo e ao identificador da thread que a criou. O programa evita diálogos e alvos elevados fora da exceção documentada para terminais reconhecidos, verifica dimensões mínimas, compensa molduras do DWM e confere a posição depois de SetWindowPos assíncrono. Um alvo incompatível pode ignorar o pedido. A restauração usa a posição anterior enquanto o aplicativo está em execução e há espaço visível.

Há até 16 perfis por mesa, 32 zonas por perfil e 64 nomes de aplicativos associados. O arquivo de zonas fica ao lado do executável. A preferência Reabrir o último perfil seleciona o perfil ao iniciar. Desmarcada, abre o primeiro perfil. Importação e exportação trabalham em um perfil por vez, sem identificadores físicos ou regras por aplicativo. O perfil importado inicia com reposicionamento e memória de aplicativos desligados. O salvamento usa gravação atômica e mantém a versão anterior. Uma falha de leitura desativa o encaixe do perfil recuperado até revisão.

O mapa reúne as zonas e a posição física em uma única linha de histórico de até 48 alterações. **Ctrl + Z** desfaz uma ação e **Ctrl + Y** refaz. Os botões sob o mapa selecionam as nove primeiras zonas, inclusive sobrepostas. O botão direito abre a lista da tela. **Tab** percorre a seleção. O painel da frente contém o editor e a tela escolhida recebe as guias. Movimentos do notebook recalculam a prévia de zonas ancoradas. Reposicionar janelas exige opção explícita, mesmo perfil, encaixe reconhecido e módulo ativo. **Versão anterior** recupera no rascunho a posição e os perfis anteriores da sessão.

A rotina de testes cria somente janelas de bancada ocultas, inclusive em outra thread. Não injeta movimento, teclas ou cliques no desktop. Para aceitação física, arraste uma janela comum pela barra de título com Shift até a zona, solte o mouse antes de Shift e confira a restauração. Confira separadamente aplicativos com arrasto próprio, captura exclusiva ou restrições de elevação.

## Windows Terminal

O Windows Terminal pode arredondar o tamanho de uma janela para a grade do texto. Depois do encaixe, a confirmação verifica se o retângulo visível cabe na zona e fora de qualquer bloqueio. Se o arredondamento ultrapassar o limite, o motor corrige apenas os eixos que excederam o espaço e confere o resultado. Não se altera a preferência do Terminal.

A identificação combina classe de janela e nome do executável. Há regras para Windows Terminal, Preview, console clássico, mintty, Alacritty e WezTerm. O teste de acesso vale para a mesma conta e sessão, sem atingir processos de integridade superior ou de sistema. O encaixe de um terminal elevado só aceita ação manual quando os dois processos já estão no nível alto. Reposicionamento automático, regras por aplicativo e maximização automática ficam desativados para ele. Abas e painéis internos não são janelas independentes. Janelas com arrasto fora do padrão podem exigir o atalho numérico.

## Acesso opcional de administrador

O aplicativo mantém o manifesto asInvoker. **Reabrir como administrador** solicita consentimento ao Windows para uma segunda instância do mesmo executável, valida usuário, sessão, caminho, processo e a instância da bandeja antes de fechar a anterior. O acesso vale para o SMB Display inteiro. A instância normal continua se o usuário recusar. A inicialização por usuário pode oferecer a mesma solicitação uma vez ao entrar na mesa reconhecida. Esse modo é optativo, sem serviço, tarefa agendada ou alteração das regras de segurança do Windows.

A reabertura automática da sessão ativa depende do vínculo da mesa. Uma sessão em pausa permanece pausada. Desmarcar **Pedir acesso de administrador no login** mantém a partida comum nas próximas entradas. Para conferir o nível da sessão atual, use **Ver diagnóstico** na bandeja.
