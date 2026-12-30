# hakuX Plus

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
