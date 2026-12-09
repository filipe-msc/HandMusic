# Stage Control (C++ / Linux)

MVP inicial do sistema de acompanhamento musical por posição facial.

## Tecnologias
- C++20
- Qt 6 Widgets, Multimedia e Sql
- OpenCV com `FaceDetectorYN` (YuNet)
- SQLite (via Qt SQL)

## Ubuntu: dependências

```bash
sudo apt update
sudo apt install build-essential cmake qt6-base-dev qt6-multimedia-dev \
  libopencv-dev libsqlite3-dev
```

## Compilar

Na pasta do projeto:

```bash
cmake -S . -B build
cmake --build build -j
./build/stage_control
```

## Modelo de detecção facial

Na primeira apresentação, selecione um modelo ONNX YuNet compatível com `cv::FaceDetectorYN`.
O modelo pode ser obtido no repositório oficial OpenCV Zoo:
https://github.com/opencv/opencv_zoo/tree/main/models/face_detection_yunet

Salve-o, por exemplo, em `models/face_detection_yunet_2023mar.onnx`.

## Funcionamento atual

- Cadastro, edição e exclusão de músicas.
- Até quatro arquivos MP3 independentes por música.
- BPM e contagem inicial de quatro batidas.
- Lista de músicas armazenada em SQLite.
- Câmera espelhada e detecção facial YuNet.
- Seleção de região pela posição horizontal do centro do rosto.
- Pasta de registros escolhida pelo usuário.
- Tecla Esc para encerrar a apresentação.

## Limitações conhecidas deste MVP

Este código é uma primeira base funcional, não uma versão pronta para palco:
- A transição de uma faixa em loop para uma única reprodução depende do evento de fim de mídia do backend Qt; deve ser validada no equipamento Linux de destino.
- A regra de avanço ao chegar à última divisão está implementada de forma simplificada. Para produção, é necessário separar explicitamente "região final" de "pedido de próxima música" e confirmar se o músico precisa permanecer nessa região.
- A divisão horizontal é exibida em quatro faixas. Para músicas com menos de quatro áudios, as faixas excedentes são associadas à última divisão disponível.
- O registro de início/fim e duração total deve ser ampliado para cobrir todos os casos de encerramento e interrupção.
- O aplicativo ainda não possui mixagem entre faixas, crossfade, calibração de câmera nem tratamento avançado de perda temporária do rosto.
- A posição do rosto não é atualizada durante a contagem inicial.
- A ordenação visual é salva pela lista, mas nomes repetidos podem exigir identificadores visuais adicionais.

Recomenda-se testar com volumes baixos e sem utilizar o programa em uma apresentação real antes de validar transições, latência e comportamento da câmera.
