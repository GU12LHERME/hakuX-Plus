# hakuX Plus

## 1.3.0-plus.15

### Ultimate Spider-Man
Um mod novo, desligado por padrão, em **Mods e cheats**: **Extras no menu do jogo**. Tudo é escolhido no próprio jogo: pause, *Options*; *More Options* vira a página. As escolhas ficam no seu save (conferido no código do jogo; o menu, a corrida, os limites e o desenho da chuva foram exercitados fora dele, com o código do próprio jogo; ainda não testado no jogo rodando):
- **Correr segurando R1** (*Run with R1*): *Fast* (1,6 vez), *Very Fast* (2,4 vezes) ou *Off*, com qualquer personagem jogável. O passo acelera e alonga, a câmera abre e riscos de vento passam rente ao chão (*Run Effect*)
- **Horário e clima** (*Time and Weather*): *Story*, *Day*, *Sunset*, *Night* ou *Stormy*
- **Chuva caindo** (*Rain*): junto com *Stormy*, sempre ou nunca. Cai no mundo do jogo, atrás das paredes, inclina com a sua velocidade e respinga no chão. O jogo só tinha a dele em duas missões
- **Cidade inteira aberta** (*Whole City Open*): tira a barreira que devolvia o herói na borda do mapa. As barreiras das missões continuam
- **Câmera moderna** com três distâncias (*Camera Distance*): menos distorção, abre com a velocidade, responde melhor ao analógico e mantém a altura que você escolhe
- *Fight Camera* (livre nas lutas), *Screen Blur*, *Indicators* (esconde a interface, menos no pause), *No Damage* e *All Costumes*
- Funciona junto com o 60 fps, o widescreen e os outros mods do jogo
- O código do mod está em `tools/mods/ultimate_spiderman_extras`
- Cheats: **Câmera livre nas lutas**, **Sem borrão na tela** e **Esconder a interface** (para tirar fotos)

## 1.3.0-plus.12

### Ultimate Spider-Man
- **Jogar com o Venom a qualquer hora**: o jogo fazia a troca e, antes do fim da história, voltava sozinho para o Homem-Aranha. O roteiro da cidade faz essa checagem de novo depois da troca, e o cheat só cuidava do menu. Agora são as duas
  - Virou um mod: sai da lista de cheats, entra na de mods, e vale a partir do próximo início do jogo
  - Depois de uma missão do Venom na história, troque você mesmo de volta para o Homem-Aranha

## 1.3.0-plus.11

### Mods
- **Um mod pode trocar só um pedaço de um arquivo do jogo**: antes, para mudar um personagem era preciso copiar o arquivo inteiro do disco (no Ultimate Spider-Man, 407 MB). Agora o mod leva só a parte que muda, com o nome `arquivo@0xposição` na pasta `files/`
  - Vale também para mods importados em **Mods e cheats > Importar patch**
  - A ISO do jogo não é alterada: desligou o mod, volta tudo ao original
  - O formato está explicado em [mods/README.md](mods/README.md)

## 1.3.0-plus.10

### Ultimate Spider-Man
Três cheats, em **Mods e cheats** ou no menu durante o jogo (feitos a partir do código do jogo; ainda não testados no jogo rodando):
- **Todos os trajes e extras**: abre tudo no menu de extras do jogo, inclusive os trajes
- **Sem dano**: os golpes não tiram vida do herói
- **Jogar com o Venom a qualquer hora**: mostra no menu de pausa a troca de herói, que o jogo só libera depois da história. É para usar na cidade, fora de missões, com um save separado
- Os controles de jogador do jogo só existem para três personagens: Homem-Aranha, Venom e Peter Parker. Os outros vilões não têm como ser controlados só com um cheat

## 1.3.0-plus.9

### Som
- **Jogo que fecha de repente no meio da partida** (visto no Marvel Ultimate Alliance, depois de 32 minutos): o chip de som avisa o jogo quando um som termina. Às vezes o emulador dava esse aviso atrasado, de um som que o jogo já tinha apagado, e o jogo procurava um dado que não existia mais e fechava. Agora o aviso só sai se o som ainda está na lista do jogo naquele instante
  - Vale para os jogos que usam a biblioteca de som padrão do Xbox (DirectSound)
  - O mesmo atraso podia calar um som que tinha acabado de começar
  - Cada aviso também chegava duas vezes; agora chega uma, como no console
  - Num teste que começa e apaga sons sem parar, eram 797 avisos errados em 15 segundos; agora, nenhum

### Ultimate Spider-Man
Dois patches novos, desligados por padrão, em **Mods e cheats** (conferidos no código do jogo; ainda não testados no jogo rodando):
- **Distância de visão 2x**: prédios, objetos, pessoas e carros aparecem até duas vezes mais longe (os prédios detalhados, de 167 para 334 metros). A sombra embaixo de pessoas e carros vai de 30 para 70 metros, e a de objetos pequenos, de 60 para 100
  - O jogo continua carregando os mesmos quarteirões de sempre: o que ele não carregou segue na versão simples de longe
  - O caminho veio do [FusionFix](https://github.com/ThirteenAG/WidescreenFixesPack), de ThirteenAG, para a versão de PC
- **Mais pessoas e carros, mais longe**: até 18 pessoas nas ruas (eram 10) e 45 carros (eram 30), surgindo e sumindo mais longe
- Os dois pesam mais no aparelho. Se o jogo ficar lento, desligue

## 1.3.0-plus.8

### Imagem
- **Outdoors piscando** (Ultimate Spider-Man) e qualquer par de peças no mesmo plano: o jogo posiciona cada peça com uma matriz própria, e o arredondamento de cada uma saía diferente a cada movimento da câmera. Com os números do Homem-Aranha, a 50 metros, isso dá em média 28 degraus de profundidade de diferença, e até 180. Agora o emulador descobre a projeção da cena e usa a mesma para todas as peças, e a diferença cai para 0,04 degrau
  - Num programa de teste com duas folhas quase coladas, cada uma com a sua matriz, a de trás aparecia em 25% a 58% da área; agora, em 0%
  - Os deslocamentos de profundidade que um jogo faz de propósito continuam valendo
  - Vale também para GPUs sem profundidade de 24 bits
- **Contas do chip de vértices como no Xbox de verdade**, conferidas com as [medições de abaire](https://github.com/abaire/nxdk_low_level_nv2a_tests) num console: 943 de 1.059 davam o resultado certo; agora, 1.003. As que sobram são de números infinitos ou inválidos e de arredondamento
  - Zero vezes infinito é zero também nos produtos de matriz: antes o vértice virava "não é número", e a peça sumia ou se esticava
  - Brilho com expoente zero, comparações com zero negativo, potências e logaritmos exatos
  - A divisão nunca arredonda para cima. No xemu, foi o que consertou os dois *Brothers in Arms*
  - Constantes lidas fora da faixa valem zero
- **Tremido no 3D em 2x e 3x**: uma regra feita para menus e filmes puxava para a borda do pixel qualquer ponto que caísse perto do centro dele. Em 3D isso acontece por acaso, em cerca de 40 de cada 10 mil pontos por quadro, e cada um pulava 1/3 de pixel. Agora a regra só vale para imagens planas
- **Profundidade dada pelo sombreador de pixels** (`texm3x2depth`), que era ignorada (conferida só pelo código: não há jogo nos testes)
- **Imagens que o jogo desenha e depois relê da memória** (texturas montadas pela GPU, como rostos e personagens de menus): às vezes a imagem não chegava à memória, e o jogo usava a antiga ou uma vazia. Era uma corrida entre duas partes do emulador, que vem do hakuX original. Num teste, falhava em 13 de 136 vezes; agora, em nenhuma de 136
- **Peças com dados de outra peça**: se o emulador precisasse esperar a GPU no meio de um desenho, os pontos e números desse desenho já podiam ser sobrescritos. Agora ficam guardados até o desenho ser feito
- O tamanho dos pontos não muda no meio de um desenho, como no console
- Nos testes de imagem comparados com fotos de um Xbox de verdade, 2.659 de 3.705 cenas saem iguais em 1x (eram 2.580) e 2.717 em 3x (eram 2.629)
- Na primeira vez em cada jogo depois da atualização os sombreadores são refeitos, e o jogo pode engasgar mais que o normal

## 1.3.0-plus.7

### Imagem
- **Paredes e prédios distantes brigando para ficar na frente** (Bloody Roar Extreme, Ultimate Spider-Man e outros): longe da câmera, os números que dizem o que está na frente ficavam quase iguais, e o arredondamento fazia a parede de trás aparecer em pontos e faixas que mudavam com a câmera. Agora o emulador guarda a distância contada a partir do fundo da cena, onde há precisão de sobra, e faz a conta sem perder as casas finais
  - Num programa de teste com duas paredes quase coladas, a de trás aparecia em 16,5% da área em 1x e 25,7% em 3x; agora, em 0%
  - Vale para os programas 3D do Ultimate Spider-Man (58 de 63; os outros 5 são de telas 2D) e do Hulk Ultimate Destruction (todos os 17). Nos jogos em que o emulador não reconhecer a conta, a melhora é parcial
  - Só para GPUs com profundidade de 24 bits, como as Adreno
- Na primeira vez em cada jogo depois da atualização os sombreadores são refeitos, e o jogo pode engasgar mais que o normal

## 1.3.0-plus.6

### Ultimate Spider-Man
- **Sombras e texturas piscando com o widescreen**: a causa mais provável era uma regra que a plus.4 criou para o clarão do raio. Ela esticava qualquer canto de figura transparente que caísse em certos pontos da tela, e isso pegava sombras e segundas camadas de textura. A regra saiu. Numa simulação dela, com o chão em pedaços de 1 metro, algum canto mudava de lugar 13 vezes por segundo
- **Clarão do raio quadrado**: corrigido no código do jogo. O clarão é uma placa em frente à câmera (`fx_cam_flash000`), feita para a tela 4:3; agora ela tem a largura da tela 16:9. O nome da placa veio do [FusionFix](https://github.com/ThirteenAG/WidescreenFixesPack), de ThirteenAG, para a versão de PC
- **Partes da cidade que podiam sumir nas laterais** com o widescreen: o jogo agora procura o que está à vista num raio 5% maior
- **60 fps de verdade**: o jogo esperava 17 ms por quadro, e por isso ficava em 57 a 59. A espera foi tirada, e o emulador marca o tempo pela tela

### Imagem
- **Filtro anisotrópico 8x** já ligado quando a resolução é 2x ou mais, para quem nunca mexeu nessa opção: ruas e paredes vistas de lado ficam nítidas. Muda em *Configurações*
- **Evitar piscadas (Turnip)**, opção nova na tela do driver da GPU, desligada: para um jogo em que sombras ou texturas ainda pisquem num Adreno 7xx ou mais novo

### Para relatar um defeito
- **Registrar defeito na imagem**, no menu do jogo: guarda oito imagens seguidas e a lista do que o jogo desenha em três quadros. Vai junto em *Configurações → Exportar logs*

## 1.3.0-plus.5

Sem funções novas: só o que já existia, melhor. Os números são dos testes automáticos, comparados com a plus.4 na mesma máquina.

### Desempenho
- **Processador emulado**: o código traduzido ficou com cerca de metade do tamanho, e a tradução em si é cerca de 4 vezes mais rápida. O ganho depende do celular: num processador como os mais antigos (tipo Cortex-A76), contas com vírgula ficaram 24% mais rápidas, chamadas 9% e desvios 7%; num mais novo (tipo Cortex-A710), 1%, 2% e 5%
- **Sombreadores**: cada um é compilado cerca de 24% mais rápido, sem as funções que não usa. Na primeira vez em cada jogo depois da atualização eles são refeitos, e o jogo pode engasgar mais que o normal
- **Mistura completa do som**: cerca de 23% mais leve, com o mesmo volume

### Quadros atrasados e travadas
- **Quadros que demoravam o dobro**: um aviso da GPU podia ser perdido, e o jogo só andava no quadro seguinte. Nos dois programas de teste, 225 em 16.451 quadros antes, 1 em 16.698 agora
- **Travada rara**: a GPU parava de ler comandos antes de avisar que a fila estava vazia, e o programa esperava para sempre. No teste, 3 em 2.973 aberturas antes, nenhuma em 6.077 depois
- **Cópias de imagem maiores que o destino** param no fim do bloco de memória, como no console. Antes passavam por cima da memória seguinte: um teste parava em 137 de 139 vezes, agora em nenhuma de 139

### Imagem
Das cerca de 3.700 cenas de teste, 2.580 saem iguais às do Xbox de verdade (eram 2.412).

- **Relevo, água, calor e vidro**: a matriz das distorções era lida na ordem errada, e o brilho delas parava em 1
- **Reflexos** com olhar constante
- **Recortes de tela**: até oito retângulos de qualquer forma, para dentro ou para fora
- **Cores chapadas**: cada figura usa o vértice que o console usa
- **Memória dividida entre o processador e a GPU**: o que o jogo escrevia numa imagem enquanto ela era copiada podia se perder
- Texturas com paleta trocada, com sinal e comprimidas; pontos grandes

### Resolução alta
Cenas iguais às do console em 2x: 2.548 (eram 1.463). Em 3x: 2.624 (eram 2.453).

- **Em 2x**, o que o jogo lê de volta de uma imagem é um pixel que foi desenhado, e não a média de quatro vizinhos (cores e dados saíam misturados)
- Em 2x e 3x, uma imagem copiada de volta para a memória era perdida quando o jogo usava mais de oito tamanhos diferentes

### Patches
- **Ultimate Spider-Man a 60 fps**: tempos que o jogo conta em quadros ficavam com metade da duração. Agora duram o mesmo que a 30 fps

## 1.3.0-plus.4

As imagens do emulador agora são comparadas com as de um Xbox de verdade, com cerca de 3.700 cenas de teste livres (nxdk_pgraph_tests, de abaire). São iguais às do console 2.412 delas. No começo quase nenhuma era, por defeitos que pegavam sobretudo programas caseiros; corrigidos esses, eram 1.423. O que falta são quase só casos raros, que os jogos não costumam usar.

### Imagem
- **Clarão do raio no Ultimate Spider-Man**: com o patch de widescreen, os efeitos de tela cheia agora vão até as laterais. Outros mods podem usar `effects: 4:3`
- **Texturas trocadas ou velhas**: uma textura carregada onde antes havia uma imagem pequena da GPU saía com o tamanho e o desenho errados, e texturas que dividem a mesma página de memória podiam ficar desatualizadas
- **Quadros antigos no meio da cena**: uma cópia do jogo sobre a tela trazia de volta a imagem velha em volta dela, e a tela desenhada em dois formatos perdia o que já tinha sido desenhado
- **Névoa**: some e aparece como no console (programas que escrevem todos os componentes, distâncias infinitas, o que o desenho anterior deixou, modos exponenciais)
- **Luzes**: iluminação dos dois lados, a borda dos holofotes, o brilho especular somado como no console, luzes sem atenuação
- **Relevo, água e reflexos**: texturas com sinal filtradas passando pelo zero, em vez de pular para o outro extremo
- **Sombras**: texturas de profundidade do próprio jogo, comparações exatas, e a sombra certa quando a memória de uma antiga é reaproveitada
- **Transparência**: o teste de alfa compara em 8 bits, e telas sem alfa misturam como opacas
- **Filmes**: a conversão de cores é feita no fim, como no console
- Operações lógicas, chaves de cor, polígonos em linhas ou pontos, texturas de 16 bits que faltavam e saídas repetidas dos combinadores

### Resolução alta
- **FidelityFX FSR 1** da AMD, ao lado do SGSR, e **Nitidez** de 0 a 100%
- **Filtro anisotrópico** até 16x; o que os próprios jogos pedem também passou a valer
- **Linhas** com a espessura certa em qualquer resolução (antes ficavam com um terço em 3x), e pontos com o tamanho que o jogo pede

### Som
- **Mistura completa do console** (com eco e efeitos) agora é a de início: os dois processadores de som são traduzidos para o celular (dsp56300, de Matt Borgerson, o mesmo que o xemu usa) e gastam cerca de um quarto do que gastavam no teste. Se o celular não acompanhar, ou se o jogo ficar mudo nela, o app passa sozinho para a mistura simples
- **Reserva de som**: aumente se ouvir estalos
- Programas caseiros que tocam só pelo AC'97 agora têm som

### Emulador
- Cópias de memória pela GPU avisam quando terminam (alguns programas esperavam para sempre)
- Contador de campos do codificador de TV, que o Over the Hedge espera (não testado com o jogo)

## 1.3.0-plus.3

### Som
- **Volume errado corrigido**: um som 3D abafado (atrás de uma parede, por exemplo) saía no volume do eco da sala, até 27 dB alto demais no teste, e pulava quando o eco mudava. Agora sai no volume que o jogo pediu
- **Esquerda e direita**: um som de um lado só saía igual nos dois
- **Som 5.1**: o grave não sai mais no volume das vozes, só no ouvido direito
- **Filtro de som 3D**: os números negativos das tabelas dos jogos eram lidos no formato errado, o que punha ruído em cada direção. Os sons 3D também ficaram cerca de 3,5 dB mais altos, no nível dos outros
- Cenas muito altas não estalam mais no limite, e uma mudança de volume é gradual
- **Mistura do som** (em Configurações, Som, ou por jogo): automática, completa com os efeitos do console (experimental) ou a antiga

### Imagem
- **Linhas nas bordas**: em resoluções acima da original, uma linha da imagem anterior podia sobrar à esquerda e no topo (filmes do Ultimate Spider-Man)
- **Esconder as linhas nas bordas da imagem** (ligado de início): tira meio por cento de cada lado, onde alguns jogos deixam cores soltas que a TV escondia (menus do The Simpsons: Hit & Run)

### Desempenho
- Instruções que falam com os chips do console não param mais o processador a cada vez
- O processador emulado encontra o código já traduzido com menos trabalho
- **Manter a CPU rápida para o jogo** (Android 13 ou mais novo): o app avisa o Android do que o jogo precisa em cada quadro
- Modo de jogo do Android

### Emulador
- Corrigida uma falha rara ao abrir um jogo (3 em 60 no teste; nenhuma em 60 depois), que também existe no original
- Programas caseiros 3D feitos com o nxdk agora desenham

## 1.3.0-plus.2

### App
- **Salvar e sair**: guarda exatamente onde você parou. Ao tocar no jogo de novo, o app pergunta se quer continuar dali
- **Favoritos e ordem da biblioteca**: por título, jogados recentemente ou mais jogados, com os favoritos primeiro
- **Tempo de jogo**: quando jogou pela última vez e por quanto tempo
- **Atalho na tela inicial**: o jogo abre direto, sem passar pela biblioteca
- **Vibrar ao tocar** nos botões da tela (pode ser desligado em Configurações, Controles)
- **Menu do jogo**: Reiniciar o jogo, mostrar ou ocultar os FPS e um submenu Controles
- **Temperatura e bateria** ao lado dos FPS (desligado de início)
- Um patch publicado não é oferecido quando o app já traz um igual

### Emulador
- Instruções RDMSR e WRMSR e dois registros do chip gráfico: programas caseiros simples feitos com o nxdk (sem 3D) agora rodam

### Testes
- Cada versão agora roda programas de Xbox livres (nxdk) em um Android ARM de verdade antes de sair: texto, imagem, som, estados salvos e um patch aplicado pelo núcleo

## 1.3.0-plus.1

Primeira versão, sobre o hakuX 1.3.0.

### Patches
- **Ultimate Spider-Man**: 60 fps e widescreen 16:9 de verdade (mais cenário nas laterais)
- **Hulk: Ultimate Destruction**: 60 fps
- **Marvel: Ultimate Alliance**: 60 fps
- **Importar patch**: arquivos .ips, .bps e .jmp, um mod.txt ou um mod em .zip viram um mod do jogo, conferidos com o seu disco. A ISO não é alterada
- **Patches publicados**: 306 patches da comunidade para 253 jogos (60 fps, widescreen e outros), baixados da coleção original quando você escolhe
- **Exportar o executável do jogo**: o zip pequeno que é preciso para criar um patch
- Um patch de widescreen já ajusta a proporção da imagem do jogo

### Emulador
- **Ritmo de quadros**: segura o jogo no ritmo da GPU, com bem menos atraso nos comandos quando ela não dá conta (Pedro Perez). Pode ser desligado em Configurações, Tela, ou por jogo
- **Desempenho**: buscas de texturas e superfícies não ficam mais lentas em sessões longas (Pedro Perez)
- **Estabilidade**: proteção de memória entre threads e a fila de texturas descartadas (Pedro Perez); jogos que tratam as próprias falhas de memória (FadedAtlas)

### App
- **Português do Brasil** em todo o app
- **Capturar a tela** no menu dentro do jogo: a imagem vai para Imagens/hakuX Plus
- **Controles**: gatilhos que também apertam um botão (DualSense, Ayaneo) são mapeados como gatilhos (ideia de Brendan Russo)
- Instala ao lado do hakuX oficial e se atualiza por esta página

### Bom saber
- O app foi testado em um Android virtual (configuração, biblioteca, patches publicados e importados). Os jogos com as mudanças do emulador ainda não foram testados em um celular: se um jogo piorar, desligue *Ritmo de quadros* e conte em Issues
- O APK é assinado com uma chave pública, que está no repositório: baixe só desta página
- Patches ligados em partidas online (Insignia) podem levar a banimento
