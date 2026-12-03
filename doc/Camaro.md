# Smart Camaro — Robô Físico 🔧

Documentação do **Camaro de verdade**: eletrônica,
firmware e a integração dos sensores reais com o ROS2.

> 🚧 Em construção. A eletrônica está sendo refeita: o Arduino Mega da
> versão ROS1 vai ser substituído por um **ESP32**. Por isso o esquemático
> e o firmware antigos não estão aqui; os novos entram conforme ficarem
> prontos.

## Onde fica cada coisa

O código do robô físico fica em [`camaro-main/`](../camaro-main/), com
a seguinte estrutura:

| Pasta (planejada) | Conteúdo |
|-------------------|----------|
| `camaro-main/Circuito/ESP32/` | Firmware do ESP32 (tração, atuador de direção, encoders) |
| `camaro-main/Circuito/` | Esquemático e placa novos (KiCad), já com o ESP32 |
| `camaro-main/src/` | Pacotes ROS2 do robô real (LiDAR, ZED 2i, ponte com o ESP32) |

As fotos ficam em [`doc/image/Robo/`](image/Robo/).

> 💡 Projeto PlatformIO/micro-ROS dentro de um workspace ROS2 precisa de um
> arquivo vazio `COLCON_IGNORE` na pasta dele, para o `colcon build` não
> tentar compilá-lo.

## Hardware

- **Tração**: motor traseiro com ponte H BTS7960 (HW-039) e encoder
- **Direção**: atuador linear com sensor Hall, também com ponte H BTS7960
- **Sensores**: RPLIDAR A2, câmera ZED 2i e ultrassônicos no para-choque
- **Controle**: ESP32 (no lugar do Arduino Mega da versão ROS1)

## Fotos

| | |
|---|---|
| ![Parte de baixo: atuador e direção Ackermann](image/Robo/parte_debaixo_robo_atuador_e_direcao_ackermann.jpg) Parte de baixo: atuador e direção Ackermann | ![Frente com ultrassônicos](image/Robo/frente_camaro_com_ultrassonicos.jpg) Frente com ultrassônicos |
| ![Encoder acoplado à roda](image/Robo/acoplamento_encoder_e_roda.jpg) Encoder acoplado à roda | ![Bateria e chave liga](image/Robo/bateria_e_chave_liga.jpg) Bateria e chave liga |
| ![Câmera ZED](image/Robo/camera_zed_2.jpg) Câmera ZED | ![ESP32 do cesto](image/Robo/circuito_cesto_com_esp32.jpg) ESP32 do cesto de entrega |
| ![Pista de teste externa](image/Robo/pista_teste_externa.jpg) Pista de teste externa | |
