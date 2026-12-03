# Smart Camaro — Guia da Simulação 🌎

Tutorial de como utilizar o robô de entregas autônomo "Camaro" (GIPAR) em
um ambiente virtual chamado "Gazebo". Atualmente, está incluso no projeto
o mapeamento (SLAM), a navegação autônoma via Nav2 e o teleoperador para
controle manual do robô.

> ⚠️ Este tutorial cobre **apenas a simulação**. O robô físico está em
> [`Camaro.md`](Camaro.md) e o painel web em
> [`camaro-ihm`](../camaro-ihm/README.md).

1 - O projeto ainda está em desenvolvimento (migração de ROS1 para ROS2
Jazzy em andamento), severas atualizações são esperadas ao longo deste
tempo.

2 - Contribuições novas devem ser feitas fora da branch principal (crie
uma branch própria ou use a branch "Desenvolvimento").

## 0 - Especificações Técnicas do Robô 📏

Dimensões e parâmetros atuais do Camaro usados na simulação:

| Parâmetro | Valor |
|-----------|-------|
| Base (distância entre eixos) | 0.71 m (eixo dianteiro x=0.375, traseiro x=-0.335) |
| Bitola (largura entre rodas) | 0.46 m |
| **Roda real (`rodanova.glb`)** | **diâmetro 0.22 m (raio 0.11), largura 0.072 m** — eixos das rodas em z=0.11 |
| **Chassi — collision box** | **0.6 m x 0.46 m x 0.15 m** |
| **Chassi — malha real (`camaronovo.glb`)** | **1.2 m x 0.66 m x 0.36 m** (escala 0.0012, visual em z=0.18) |
| **LiDAR `lidarA2`** | **posição (0.55, 0, 0.06) m** sobre o `base_link` (colado na parte de baixo do chassi, na frente, na altura das rodas) |
| Limite de esterço (steering) | ±0.6 rad |
| Raio mínimo de curvatura | 1.04 m |
| Velocidade máxima (plugin) | ±5 m/s |

> ⚠️ **Atenção ao LiDAR:** a malha GLB é maior que o collision box. Para
> o LiDAR não "enxergar" o próprio robô (chassi/parede interna da malha),
> o filtro `laser_filter.yaml` define um polígono que contorna a silhueta
> real (1.2m de comprimento) e remove esses pontos do `/scan_filtered`.
> O LiDAR fica embaixo da frente, próximo do chão, como no robô físico.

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
sudo apt install python3-colcon-* \
    ros-jazzy-ros-gz \
    ros-jazzy-ros-gz-sim ros-jazzy-ros-gz-bridge \
    ros-jazzy-robot-state-publisher \
    ros-jazzy-joint-state-publisher \
    ros-jazzy-joint-state-publisher-gui \
    ros-jazzy-slam-toolbox \
    ros-jazzy-nav2-map-server \
    ros-jazzy-navigation2 \
    ros-jazzy-nav2-bringup \
    ros-jazzy-laser-filters \
    ros-jazzy-ros-gz-image \
    ros-jazzy-web-video-server \
    ros-jazzy-rosbridge-server \
    ros-jazzy-xacro \
    python3-opencv
```

> `laser-filters` é usado pelo `nav2.launch.py` (filtro do LiDAR);
> `ros-gz-image`, `web-video-server`, `rosbridge-server` e `python3-opencv`
> são usados pelo `gazebo.launch.py` (câmeras e conexão com o dashboard).

O Camaro usa direção Ackermann simulada pelo plugin nativo do Gazebo
Harmonic (`gz-sim-ackermann-steering-system`). Ele já vem embutido no
pacote `ros-jazzy-ros-gz-sim` instalado acima — **não é necessário
instalar nada separado para o Ackermann**, só garantir que o Gazebo
Harmonic esteja corretamente instalado junto do ROS2 Jazzy.

O teleoperador do Camaro usa **pygame** para capturar teclado/joystick.
Instale com:

```shell
pip install pygame --break-system-packages
```

(ou `sudo apt install python3-pygame`, se preferir pelo apt)

### 1.2 - Preparando o Workspace

Clone o repositório na sua pasta pessoal. A pasta `camaro-sim/` já é um
workspace ROS2 (o pacote fica em `camaro-sim/src/camaro_description`).
Em ***um novo terminal***, compile:

```shell
git clone https://github.com/GIPAR/noblecamaro.git ~/noblecamaro
cd ~/noblecamaro/camaro-sim && \
    colcon build --symlink-install
```

> Rode o `colcon build` sempre de dentro de `camaro-sim/` (a raiz do
> workspace), nunca de dentro de `src/`. Assim as pastas `build/`,
> `install/` e `log/` são criadas no lugar certo.

Agora devemos permitir que nosso pacote seja encontrado pelo sistema,
junto com o ROS. Para isso, rode os seguintes comandos:

```shell
echo "source /opt/ros/jazzy/setup.bash" >> ~/.bashrc && \
    echo "source ~/noblecamaro/camaro-sim/install/setup.bash" >> ~/.bashrc && \
    echo "export ROS_DOMAIN_ID=0" >> ~/.bashrc && \
    echo "echo "Terminal Ativado no Domínio do ROS: '"${ROS_DOMAIN_ID}"'"" >> ~/.bashrc
```

Obs: O `.bashrc` roda toda vez que um novo terminal é aberto, por isso,
os próximos comandos só vão funcionar depois de abrir ***um novo
terminal***.

## 2 - Simulação 🌎

### 2.1 - Abrindo o Mundo com o Camaro

Estes são os comandos básicos para rodar a simulação via terminal.
Primeiro, suba o mundo do Gazebo (o corredor com as salas, usado para os
testes de navegação e entrega). Há dois perfis: `corridor_rooms_light.sdf`
(só paredes e checkpoints, ideal pra treinar movimentação) e
`corridor_rooms_high.sdf` (cenário completo, com pessoas e obstáculos):

```shell
ros2 launch camaro_description gazebo.launch.py world:=corridor_rooms_light.sdf
# ou o perfil completo:
ros2 launch camaro_description gazebo.launch.py world:=corridor_rooms_high.sdf
```

Em outro terminal, se quiser abrir o robô junto com o RViz2 para
visualizar TFs, sensores e o modelo (sem Nav2/SLAM ainda), use:

```shell
ros2 launch camaro_description display.launch.py
```

> Sem o argumento `world:=`, o padrão é o `corridor_rooms_high.sdf`.

### 2.2 - Controlando pelo Teleoperador

Com o mundo e o robô já rodando, você pode controlar o Camaro
manualmente pelo teclado ou joystick:

```shell
ros2 run camaro_description camaro_teleop.py
```

Esse script usa **pygame** para capturar as teclas/joystick, então é
necessário ter uma janela do pygame em foco para os comandos serem
reconhecidos (não basta digitar direto no terminal).

> 💡 O teleoperador publica no tópico **`/cmd_vel`** (mesmo tópico que o
> bridge do Gazebo consome via remap). O tópico pode ser alterado em
> tempo real pela interface (clique no campo "Tópico" no rodapé).

### 2.3 - Navegação Autônoma 🗺️

Com o mundo rodando (seção 2.1), suba o Nav2 em outro terminal:

```shell
ros2 launch camaro_description nav2.launch.py
```

Ele carrega o mapa pronto do corredor (`maps/corridor_rooms.yaml`), se
localiza com o **AMCL**, liga o filtro do LiDAR e abre o RViz2. Para mandar
o robô andar, use o botão **"2D Goal Pose"** no RViz2.

Para usar outro mapa salvo:

```shell
ros2 launch camaro_description nav2.launch.py map:=/caminho/do/seu_mapa.yaml
```

O perfil do Nav2 acompanha o mundo escolhido, pelo argumento `params_file`:

- `nav2_params_light.yaml` (padrão): mais leve, para o `corridor_rooms_light`.
- `nav2_params_high.yaml`: mais pesado (costmaps e MPPI maiores, mais
  partículas do AMCL), para o `corridor_rooms_high`.

```shell
ros2 launch camaro_description nav2.launch.py params_file:=nav2_params_high.yaml
```

### 2.4 - Criando um Mapa Novo (SLAM)

O `nav2.launch.py` **não** faz mapeamento: ele usa um mapa já pronto. Para
mapear um mundo novo, use o `slam_toolbox` com a configuração do pacote
(`config/slam_params.yaml`, que lê o `/scan_filtered`). Com o Gazebo
rodando e **sem** o `nav2.launch.py` aberto:

```shell
# terminal 1: filtro do LiDAR (gera o /scan_filtered)
ros2 run laser_filters scan_to_scan_filter_chain --ros-args \
    --params-file $(ros2 pkg prefix camaro_description)/share/camaro_description/config/laser_filter.yaml \
    -p use_sim_time:=true

# terminal 2: SLAM
ros2 launch slam_toolbox online_async_launch.py use_sim_time:=true \
    slam_params_file:=$(ros2 pkg prefix camaro_description)/share/camaro_description/config/slam_params.yaml

# terminal 3: dirija o robô pelo mapa todo
ros2 run camaro_description camaro_teleop.py
```

Quando o mapa estiver completo, salve:

```shell
ros2 run nav2_map_server map_saver_cli -f ~/meu_mapa
```

Isso gera `meu_mapa.yaml` + `meu_mapa.pgm`, que você usa com
`nav2.launch.py map:=~/meu_mapa.yaml`.

> ⚠️ Esse fluxo de mapeamento ainda não foi testado do começo ao fim
> nesta versão. Se algo não bater, avise na branch `Desenvolvimento`.

Nota: o Nav2 espera que a localização inicial do robô seja a coordenada
(0, 0) do mapa. Se não for, publique a pose inicial pelo "2D Pose
Estimate" no RViz2, ou mova o robô manualmente por um tempo até ele se
localizar corretamente via AMCL.

### 2.5 - Footprint Dinâmico e Recovery Inteligente 🧠

Duas coisas importantes do Nav2 configuradas no Camaro, especialmente
por causa da direção Ackermann (o robô não gira no próprio eixo):

**Footprint dinâmico:** o footprint (a "silhueta" que o Nav2 usa pra
saber onde o robô pode ou não passar) muda de tamanho/forma dependendo
do contexto — por exemplo, encolhe em corredores apertados ou portas
estreitas, e volta ao tamanho normal em espaços abertos. Isso evita que
o planejador rejeite caminhos válidos só porque o footprint "cheio" não
caberia, mesmo quando o robô conseguiria passar com folga real.
(Implementado pelo nó C++ `dynamic_footprint_node`, que recalcula o
polígono com base no ângulo de esterço.)

**Recovery inteligente:** quando o Camaro fica preso ou o planejador não
encontra caminho (situação comum com Ackermann, já que ele não consegue
girar no lugar como um robô diferencial), em vez de aplicar sempre a
mesma sequência genérica de recovery do Nav2 (girar no lugar, andar para
trás), o comportamento de recovery é adaptado à cinemática Ackermann —
priorizando manobras que o robô realmente consegue executar (marcha à
ré em linha reta, pequenos ajustes de ângulo de esterçamento) antes de
escalar para comportamentos mais agressivos. (Implementado pelo plugin
C++ `camaro_nav/AckermannRecovery`.)

### 2.6 - Filtro do LiDAR (não enxergar o próprio robô) 🔍

O `nav2.launch.py` sobe o nó `laser_filters` (`scan_to_scan_filter_chain`) que
aplica um `LaserScanPolygonFilter` no tópico `/scan` e publica em
`/scan_filtered`.

- **`polygon_frame`:** `lidarA2` (mesmo frame do scan)
- **Polígono:** contorna a silhueta do robô (malha 1.2 m x 0.66 m) com
  "saliências" na região das rodas dianteiras para cobrir o esterço máximo
  (±0.6 rad) — robusto à direção Ackermann
- **`polygon_padding`:** 0.05 m de margem extra ao redor
- **`invert: false`** → remove pontos **dentro** do polígono
- **Efeito:** remove só o q o robô ocupa (a "silhueta") — o restante do scan
  (frente, laterais, entorno próximo) fica intacto
- O **RViz** (`nav2.rviz`) exibe o tópico **`/scan_filtered`** (filtrado) —
  não o `/scan` cru

> ⚠️ Se os pontos do robô voltarem a aparecer no RViz, verifique se o nome
> do nó do filtro está como **`scan_to_scan_filter_chain`** (a chave do YAML
> precisa bater com o nome do nó para os parâmetros serem lidos).

## 3 - Múltiplos Robôs (experimental) 🤖🤖

> ⚠️ **Ideia em desenvolvimento, ainda não validada.** Os launches abaixo
> sobem vários robôs no mesmo mundo, mas o modelo atual do Camaro
> (`camaro.xacro` / `camaro.gazebo`) ainda publica o LiDAR e as câmeras em
> tópicos fixos (`/lidarA2/scan`, `/zed/...`) e não usa `prefix` nos
> links. Ou seja: com 2+ robôs, **os sensores se misturam**. O controle
> (`cmd_vel`) e a odometria por robô dependem de o plugin Ackermann usar
> os tópicos `/model/<nome>/...`. Falta adaptar o modelo para isso.

### 3.1 - Iniciar com vários robôs

```shell
ros2 launch camaro_description multi_gazebo.launch.py robot_names:=camaro_a,camaro_b,camaro_c
```

Abre o Gazebo e spawna um robô para cada nome, espaçados 2 m no eixo Y,
cada um no seu namespace (`/camaro_a/...`, `/camaro_b/...`).

| Argumento | Padrão | O que faz |
|---|---|---|
| `robot_names:=` | `camaro_a,camaro_b,camaro_c` | Nomes separados por vírgula |
| `world:=` | `corridor_rooms` | Mundo da pasta `worlds/` (com ou sem `.sdf`) ou caminho completo |
| `rviz:=` | `true` | Abre o RViz2 (`multi_camaro.rviz`) com uma cor de laser por robô |

Para controlar cada robô, um terminal por robô:

```shell
ros2 run camaro_description camaro_teleop.py --ros-args -r __ns:=/camaro_a
```

### 3.2 - Resetar a posição do robô

Se o robô capotar ou ficar preso, dá pra teleportá-lo sem reiniciar o
Gazebo:

```shell
# robô padrão de volta para (0, 0, 0.1)
ros2 launch camaro_description reset_robot.launch.py

# um robô específico
ros2 launch camaro_description reset_robot.launch.py robot_name:=camaro_a x:=0.0 y:=0.0

# ou pelo script direto
ros2 run camaro_description reset_robot.py --robot camaro_b --x 0.0 --y 2.0
```

> O nome do mundo **dentro** do Gazebo é `default` em todos os mundos do
> pacote (é o padrão do `world:=`/`--world`).

### 3.3 - Colocar o robô de um amigo na simulação 🤝

1. Copie o pacote do robô dele para `camaro-sim/src/` e recompile:
   ```shell
   cd ~/noblecamaro/camaro-sim && colcon build --symlink-install
   source install/setup.bash
   ```
2. Com a simulação rodando, spawne o robô dele informando o pacote e o
   arquivo do modelo:
   ```shell
   ros2 launch camaro_description spawn_robot.launch.py \
       robot_name:=robo_amigo robot_namespace:=robo_amigo \
       urdf_package:=meu_robo_description urdf_file:=urdf/robo.xacro \
       x:=2.0 y:=0.0
   ```
3. Cada robô fica no seu namespace (ex.: `/robo_amigo/cmd_vel`).

### 3.4 - O que falta para funcionar de verdade

- [ ] `camaro.xacro`: aceitar o argumento `prefix` nos nomes de links e juntas
- [ ] `camaro.gazebo`: tópicos de sensores e do plugin Ackermann por robô (`/model/<nome>/...`)
- [ ] Testar 2 robôs juntos com teleop e conferir TF, odometria e LiDAR de cada um

## 4 - Encerrando a Simulação

Para fechar tudo de forma limpa, use `Ctrl+C` em cada terminal (Gazebo,
Nav2/SLAM, teleop) e aguarde o encerramento antes de fechar o terminal,
evitando processos do Gazebo travados em segundo plano.