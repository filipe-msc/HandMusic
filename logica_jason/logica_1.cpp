//lógica_1 para detecção de borda.

// Variáveis que devem persistir entre os frames (podem ficar na classe do Instrumento)
bool wasInside = false;
float lastX = 0, lastY = 0;

// Dentro do seu loop principal (video.isOpened()):
while (window.isOpen()) {
    // 1. Pega coordenada (x, y) atual do MediaPipe
    
    // 2. Calcula a velocidade (distância percorrida desde o último frame)
    float speed = std::sqrt(std::pow(x - lastX, 2) + std::pow(y - lastY, 2));
    
    // 3. Checa se (x, y) está dentro do retângulo (hitbox) definido no JSON
    bool isInside = (x > hitbox.left && x < hitbox.right && y > hitbox.top && y < hitbox.bottom);
    
    // 4. A Lógica de Gatilho (Igual ao drumCV.py)
    if (isInside && !wasInside && speed > minVelocityThreshold) {
        sfmlSound.play(); 
    }
    
    // 5. Atualiza os estados para a próxima iteração do loop
    wasInside = isInside;
    lastX = x;
    lastY = y;
}
