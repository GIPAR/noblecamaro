# SMART CAMARO 🚗

<p align="center">
  <img src="doc/image/Dashboard/09_admin_cameras_aovivo.jpg" width="800" alt="Central de controle do Camaro com as câmeras da simulação ao vivo">
  <br><em>Central de controle (camaro-ihm) com as câmeras do Camaro na simulação, ao vivo</em>
</p>

### Robô de entregas autônomo do GIPAR, com direção Ackermann, migrado do ROS1 para o ROS2 Jazzy com simulação no Gazebo Harmonic

1. O projeto tem três partes: **`camaro-sim`** (simulação), **`camaro-main`** (robô físico) e **`camaro-ihm`** (painel web)
2. [Clique aqui](doc/Simulacao.md) para ler o tutorial da simulação: instalação, Gazebo, teleoperador, Nav2 e SLAM
3. O robô físico está sendo remontado com um ESP32 no lugar do Arduino Mega. Os detalhes estão em [Camaro.md](doc/Camaro.md)
4. O painel web (pedidos, telemetria, câmeras e assistente com IA) está em [`camaro-ihm`](camaro-ihm/README.md)
5. Por usar direção Ackermann (o robô não gira no próprio eixo), a navegação tem desafios e soluções diferentes das de um robô diferencial

## Estrutura do repositório

```
noblecamaro/
├── camaro-sim/      # workspace ROS2 da simulação (pacote camaro_description)
├── camaro-main/     # robô físico: firmware do ESP32, placa, pacotes ROS2 reais
├── camaro-ihm/      # painel web (Flask + HTML/JS)
└── doc/
    ├── Simulacao.md     # tutorial da simulação
    ├── Camaro.md        # robô físico
    ├── Documentos/      # comandos do dia a dia, migração ROS1 → ROS2
    └── image/           # fotos e imagens dos documentos
```

## Especificações técnicas principais

- **Direção**: Ackermann (distância entre eixos 0,71 m, bitola 0,46 m)
- **Chassi**: collision box 0,6 × 0,46 × 0,15 m (malha real 1,2 × 0,66 × 0,36 m)
- **Rodas**: `rodanova.glb` (diâmetro 0,22 m, largura 0,072 m)
- **LiDAR**: RPLIDAR A2 (`lidarA2`) em (0,55; 0; 0,06) m sobre o `base_link`
- **Câmera**: ZED 2i (RGB + profundidade + nuvem de pontos)
- **Raio mínimo de curva**: 1,04 m
- **Tabela completa**: seção "Especificações Técnicas" do [tutorial da simulação](doc/Simulacao.md)

## Regras de projeto 🚀📋

Para manter o projeto organizado, todos os commits de novas contribuições devem ser feitos fora da branch principal:

- Crie uma nova branch com o nome do seu foco no projeto
- Ou faça commit na branch `Desenvolvimento`
