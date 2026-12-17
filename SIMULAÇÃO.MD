# CAMARO SIM

Tutorial de como utilizar o robô de entregas autônomo "Camaro" (GIPAR) em
um ambiente virtual chamado "Gazebo". Atualmente, está incluso no projeto
o mapeamento (SLAM), a navegação autônoma via Nav2 e o teleoperador para
controle manual do robô.

> ⚠️ Este tutorial cobre **apenas a simulação**. A parte física (Arduino,
> sensores reais, integração com o dashboard/LLM) fica para um tutorial à
> parte.

1 - O projeto ainda está em desenvolvimento (migração de ROS1 para ROS2
Jazzy em andamento), severas atualizações são esperadas ao longo deste
tempo.

2 - Contribuições novas devem ser feitas fora da branch principal (crie
uma branch própria ou use a branch "Desenvolvimento").

## 1 - Primeiros Passos 📋

É necessário instalar bibliotecas e diferentes dependências para o
correto funcionamento das simulações e pacotes. O projeto foi construído
utilizando o Ubuntu 24.04, o ROS2 Jazzy e o Gazebo Harmonic — logo,
possivelmente não funcionará em um sistema alternativo.

Primeiramente faça a instalação do ROS2 Jazzy, seguindo o seguinte
tutorial: (https://docs.ros.org/en/jazzy/Installation.html)

### 1.1 - Instalando Dependências Iniciais

Abra o terminal e cole as seguintes linhas de código:

```shell
sudo apt install python3-colcon-common-extensions \
    ros-jazzy-ros-gz \
    ros-jazzy-ros-gz-sim ros-jazzy-ros-gz-bridge ros-jazzy-ros-gz-image \
    ros-jazzy-xacro \
    ros-jazzy-robot-state-publisher \
    ros-jazzy-joint-state-publisher \
    ros-jazzy-joint-state-publisher-gui \
    ros-jazzy-slam-toolbox \
    ros-jazzy-navigation2 \
    ros-jazzy-nav2-bringup \
    ros-jazzy-nav2-mppi-controller \
    ros-jazzy-laser-filters \
    ros-jazzy-rosbridge-server \
    ros-jazzy-web-video-server \
    ros-jazzy-tf-transformations \
    python3-opencv python3-psutil
```

O Camaro usa direção Ackermann simulada pelo plugin nativo do Gazebo
Harmonic (`gz-sim-ackermann-steering-system`). Ele já vem embutido no
pacote `ros-jazzy-ros-gz-sim` instalado acima — **não é necessário
instalar nada separado para o Ackermann**.

O teleoperador e o configurador usam **pygame**:

```shell
sudo apt install python3-pygame
```

### 1.2 - Preparando o Workspace

Com os arquivos baixados deste GitHub, coloque a pasta "noblecamaro-main"
na sua pasta pessoal (`~`). Ela já é um workspace do ROS 2 (o pacote fica
em `src/camaro_description`). Em ***um novo terminal***, compile:

```shell
cd ~/noblecamaro-main && colcon build --symlink-install
```

Agora devemos permitir que nosso pacote seja encontrado pelo sistema,
junto com o ROS:

```shell
echo "source /opt/ros/jazzy/setup.bash" >> ~/.bashrc && \
    echo "source ~/noblecamaro-main/install/setup.bash" >> ~/.bashrc && \
    echo "export ROS_DOMAIN_ID=0" >> ~/.bashrc
```

Obs: O `.bashrc` roda toda vez que um novo terminal é aberto, por isso,
os próximos comandos só vão funcionar depois de abrir ***um novo
terminal***.

> Se você roda outra simulação ao mesmo tempo (ex.: a NARA), use um
> `ROS_DOMAIN_ID` diferente em cada uma. Duas simulações no mesmo
> domínio misturam o `/clock` e o `/tf` e as duas quebram.

## 2 - Simulação 🌎

### 2.1 - Abrindo o Mundo com o Camaro

Suba o mundo do Gazebo (corredor com 4 salas, usado nos testes de
navegação e entrega). O nome do mundo pode ir com ou sem extensão:

```shell
ros2 launch camaro_description gazebo.launch.py world:=corridor_rooms
```

Mundos disponíveis em `worlds/`: `corridor_rooms`,
`corridor_rooms_light`, `corridor_rooms_high` (o padrão se você não
passar `world:=`) e `museum.world`.

Opções úteis:

| Argumento / variável | O que faz |
|---|---|
| `dashboard:=false` | Não sobe web_video_server (porta 8080), rosbridge (9090) nem o depth_viz — simulação mais leve |
| `GZ_HEADLESS=1` (variável de ambiente) | Roda o Gazebo sem janela (servidor apenas), útil para testes |

Se quiser só ver o modelo do robô e os TFs no RViz2 (sem Nav2/SLAM):

```shell
ros2 launch camaro_description display.launch.py
```

### 2.2 - Controlando pelo Teleoperador

Com o mundo e o robô já rodando, você pode controlar o Camaro
manualmente pelo teclado ou joystick:

```shell
ros2 run camaro_description camaro_teleop.py
```

Esse script usa **pygame** para capturar as teclas/joystick, então é
necessário ter a janela do pygame em foco para os comandos serem
reconhecidos (não basta digitar direto no terminal).

> Não use o teleop enquanto o Nav2 estiver navegando: os dois publicam em
> `/cmd_vel` e os comandos se misturam.

### 2.3 - Mapeando com SLAM

Para mapear o ambiente em tempo real, suba o Nav2 com o SLAM Toolbox no
lugar do mapa salvo:

```shell
ros2 launch camaro_description nav2.launch.py slam:=true
```

Ande pelo ambiente (teleop ou metas no RViz2) e, quando o mapa estiver
completo, salve:

```shell
ros2 run nav2_map_server map_saver_cli -f ~/meu_mapa
```

Isso gera `~/meu_mapa.yaml` e `~/meu_mapa.pgm`.

### 2.4 - Navegação Autônoma com Mapa Salvo 🗺️

Sem argumentos, o Nav2 carrega o mapa do corredor (`maps/corridor_rooms.yaml`)
e localiza o robô com AMCL, já com a pose inicial da base (x = -4, y = 0):

```shell
ros2 launch camaro_description nav2.launch.py
```

Para usar outro mapa:

```shell
ros2 launch camaro_description nav2.launch.py map:=/caminho/do/meu_mapa.yaml
```

Se o robô não começar na base, publique a pose inicial pelo
"2D Pose Estimate" no RViz2. Depois é só mandar metas com "2D Goal Pose".

Outros argumentos do `nav2.launch.py`:

| Argumento | Padrão | O que faz |
|---|---|---|
| `params_file` | `nav2_params_light.yaml` | Perfil do Nav2: `nav2_params_light.yaml`, `nav2_params.yaml` ou `nav2_params_high.yaml` (mais pesado e preciso) |
| `rviz` | `true` | `false` não abre o RViz2 |
| `dynamic_footprint` | `false` | `true` faz o footprint do costmap local acompanhar o esterço (ver 2.5) |

Para rodar as rotas de entrega pelas salas, veja
`src/camaro_description/waypoint_router/Routes.md`.

### 2.5 - Particularidades do Ackermann 🧠

O Camaro não gira no próprio eixo (raio mínimo de curva ≈ 1,04 m), então a
navegação foi ajustada para isso:

**Dimensões reais:** o robô tem **1,20 m × 0,66 m** (medido na malha
`camaronovo.glb`). O footprint do Nav2, a caixa de colisão do URDF e o
collision monitor usam essa medida. Se o chassi mudar, atualize os três.

**Planejamento:** o planejador `SmacPlannerHybrid` (Reeds-Shepp) gera
caminhos que respeitam o raio mínimo e pode planejar trechos de ré. O
controlador MPPI usa o modelo de movimento Ackermann.

**Sensores do costmap:** o LiDAR fica a 6 cm do chão e só vê obstáculos
baixos. Por isso, uma câmera de profundidade de baixa resolução, na mesma
posição da ZED (`/zed/nav_depth/points`), alimenta os costmaps com
obstáculos **acima de 0,42 m** (tampos de mesa, prateleiras).

**Recuperação (Behavior Tree `behavior_trees/camaro_nav.xml`):** quando
o robô trava, as tentativas são feitas em rodízio:
1. limpa os costmaps (remove obstáculos "fantasma");
2. **AckermannRecovery** (plugin `camaro_nav/AckermannRecovery`): simula no
   costmap local, com o footprint real, uma ré reta e duas manobras de 3
   pontos (ré esterçando + frente com esterço oposto). Escolhe a que mais
   afasta o robô dos obstáculos e executa em malha fechada pela odometria;
3. espera 3 s (ex.: alguém passando na frente).

O caminho só é replanejado quando fica inválido (obstáculo novo) ou a meta
muda. Isso evita que o Hybrid-A* troque de lado a cada segundo.

**Collision monitor:** em vez de uma zona de parada fixa na frente (que
impedia até a ré quando havia algo à frente), ele projeta o comando atual
com o footprint e só freia o que levaria a uma colisão em 1,2 s.

**Footprint dinâmico (opcional, `dynamic_footprint:=true`):** alarga o
footprint do costmap local no lado externo da curva, conforme o esterço.
Fica desligado por padrão: o MPPI já considera a área varrida nas
trajetórias, e cada mudança de footprint faz o costmap recalcular a
inflação.

### 2.6 - Configurador

```shell
ros2 run camaro_description camaro_config.py
```

Ele altera os arquivos do pacote (sensores, mundo, perfil do Nav2) e
guarda as versões base em `src/camaro_description/.backup_configurador/`.
Se você editar à mão `urdf/camaro.gazebo`, `urdf/camaro.xacro`, os
launches ou os `nav2_params*.yaml`, copie o arquivo editado para essa
pasta também (ex.: `config/nav2_params.yaml` →
`.backup_configurador/config__nav2_params.yaml`). Caso contrário, o
configurador volta à versão antiga.

## 3 - Encerrando a Simulação

Para fechar tudo de forma limpa, use `Ctrl+C` em cada terminal (Gazebo,
Nav2/SLAM, teleop) e aguarde o encerramento antes de fechar o terminal,
evitando processos do Gazebo travados em segundo plano. Se sobrar algum:

```shell
pkill -f "gz sim"
```
