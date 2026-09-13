Desafio: Gerenciar latência e o assincronismo. O som precisa tocar no exato millis em que o dedo cruza a área imaginária, sem congelar o processsamento de vídeo de Gabe.

A maioria dos repositórios utiliza Python, é preciso entender o fluxo lógico.

deyRupak && pottekkat: Observar onde a função de tocar áudio (em Python "pygame" or "playsound" é chamada dentro do loop while (video,isOpened()). ___ É preciso notar que eles usam flags (variáveis booleanas como is_playing) para evitar que o som toque 30x por segundo enquanto a mão estiver parada em cima do bumbo.

ARRahimipour: Ver como a distância matemática é mapeada para comandos do sistema operacional (em Python usam "pycam" ou pyautogui"). ____ como irei traduzir em C++ nativo, é preciso estudar como executar comandos de sistema (como usar biblioteca <cstdlib> para chamar o xdotool ou a API do PulseAudio/ALSA para controlar mídia e volume via código.

google-ai-edge: ignorar a parte da visão. Entender que apenas esse motor vai rodar um loop infinito gerando coordenadas muito rápido. O código de áudio terá que ser leve o suficiente para ser chamado dentro desse laço sem causar "gargalos" no processamneto.

ESTUDOS: para C++ é preciso biblioteca multimídia. a SFML (Simple and Fast Multimedia Library) é a melhor escolha para o cenário.

sudo apt-get install libsfml-dev

Estudar classes sf: :SoundBuffer (para carregar o arquivo .wav na RAM, senão o disco atrasa) e sf: :Sound para dar o "play".

Threads: Estudar biblioteca <thread>. Se mandar o C++ tocar música longa, o programa não pode parar esperando ela acabar.

PLANO:
1) Criar o Gerenciador de Áudio: Criar arquivo AudioPlayer.cpp programar classe simples para receber camino de arquivo de audio assets/bumbo.wav e conseguir tocar via terminal quando rodar o programa SEM PRECISAR DE CAMERA AINDA

2) Criar o Controlador de Sistema: Criar SystemControl.cpp programar funções que simulem o clique dos botoes (play,pause,next) testar rodando o programa e vendo se a playlist do spotify/VLC pausa de verdade.

3) Integra~ao com o Cérebro (JASON): Quando Daniel terminar lógica matemática. Integramos o código: quando a função dele detectouColisao() retornar true, ela deve chamar o AudioPlayer.play("bumbo").

4) Tratamento de Debouce: É preciso perceber que o som vai bugar porque a camera detecta a colisão vários frames seguidos. É preciso implementar um "timer"(Estudar <chrono>) para que, após o bumbo, ele ignore novos toques por uns 200 milis.

5) Merge final com setup.mediapipe GABE: Juntar pacote de lógica + Áudio dentro do loop principal da Webcam que Gabe fez, criar o Pull Request e dar merge na main.
