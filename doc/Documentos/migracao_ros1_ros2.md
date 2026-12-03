# Migração do Camaro: ROS1 → ROS2 🔄

Passo a passo de como o Camaro foi migrado do ROS1 (Noetic + Gazebo
Classic) para o ROS2 Jazzy + Gazebo Harmonic: o que mudou em cada arquivo
e por quê, na ordem em que foi feito.

## 1. URDF/XACRO

**Por que começar pelo URDF?** O URDF é a "planta baixa" do robô. Antes de
qualquer coisa o Gazebo precisa saber como o robô é: quantas rodas tem,
onde ficam, qual o tamanho, onde fica o LiDAR. Sem isso não tem simulação.

**O que mudou** (só 3 coisas, o resto ficou igual):

- O plugin que liga o Gazebo ao ROS mudou de nome
- As `<transmission>` sumiram e viraram o bloco `<ros2_control>`
- O sensor do LiDAR mudou de plugin antigo para sensor nativo

## 2. controllers.yaml

**Por que vem logo depois?** Depois de "montar" o robô, o Gazebo precisa
saber como movê-lo. O `controllers.yaml` é o "manual de controle": diz qual
junta recebe comando de posição, qual recebe velocidade, qual o tamanho da
roda etc.

**O que mudou:**

- No ROS1 eram vários arquivos separados; no ROS2 virou um arquivo só
- Algumas opções mudaram de nome
- Ganhou o `joint_state_broadcaster`, que é obrigatório no ROS2

## 3. CMakeLists.txt

**O que é?** O "manual de instalação" do pacote. Ensina o ROS2 onde estão
os arquivos do pacote para ele encontrar na hora de rodar.

**O que mudou:**

- ROS1 usava `catkin`, ROS2 usa `ament_cmake`
- No ROS2 é preciso declarar explicitamente quais pastas instalar

## 4. package.xml

**O que é?** O "RG do pacote". Diz o nome, a versão e de quais outros
pacotes ele precisa para funcionar.

**O que mudou:**

- `format="2"` virou `format="3"`
- `catkin` virou `ament_cmake`
- `<run_depend>` virou `<exec_depend>`

## 5. display.launch.py

**O que é?** O arquivo que sobe o RViz2 para visualizar o robô antes de
simular. Serve para checar se o URDF está correto, se as juntas estão no
lugar certo e se a malha aparece certinha.

**O que mudou:**

- ROS1 usava `.launch` em XML; ROS2 usa `.launch.py` em Python
- `$(find pacote)` virou `get_package_share_directory()`
- `<node pkg=...>` virou `Node(package=...)`
- `<param name=...>` virou `parameters=[...]`

**Resultado:** Camaro apareceu no RViz2 com malha e juntas funcionando ✅

## 6. gazebo.launch.py

**O que é?** O arquivo principal da simulação. Sobe o Gazebo Harmonic,
coloca o robô dentro do mundo e liga os controladores.

**O que mudou:**

- `gazebo_ros/empty_world.launch` virou `gz sim empty.sdf`
- `spawn_model` virou `ros_gz_sim create`
- O caminho das malhas mudou de `package://` para `file://` com caminho absoluto
- A variável `GZ_SIM_RESOURCE_PATH` passou a ser necessária para o Gazebo encontrar as malhas

**Resultado:** Camaro apareceu no Gazebo Harmonic com ROS2 ✅

Para rodar:

```shell
ros2 launch camaro_description display.launch.py
ros2 launch camaro_description gazebo.launch.py
```

## 7. Plugin Ackermann nativo do Gazebo

A nova forma de controlar o Camaro na simulação é totalmente nativa: o
plugin `gz-sim-ackermann-steering-system`. Os "ingredientes" que ele
precisa:

- 🍰 As **4 juntas das rodas**, para saber quais rodas girar
- 🍰 As **2 juntas de direção**, para saber quais rodas virar
- 🍰 **Wheel base**: distância entre o eixo dianteiro e o traseiro (0,71 m)
- 🍰 **Wheel separation**: distância entre a roda esquerda e a direita (0,46 m)
- 🍰 **Wheel radius**: raio da roda real (0,11 m; diâmetro 0,22 m)

O plugin faz o resto sozinho:

- Calcula o ângulo de cada roda dianteira (geometria Ackermann)
- Publica a odometria
- Aceita `/cmd_vel` automaticamente

> **Curiosidade:** as rodas dianteiras viram automaticamente, e a roda de
> dentro da curva vira um pouco mais que a de fora. Esse é o efeito
> Ackermann real, igual num carro.

## 8. Bridge Gazebo ↔ ROS2 (no gazebo.launch.py)

**Por que precisamos?** O Gazebo e o ROS2 falam línguas diferentes. O
Gazebo só entende `/model/steer_bot/cmd_vel` e o ROS2 fala `/cmd_vel`. O
bridge é o tradutor entre os dois.

**O que é o bridge?** Um nó: um programa que fica rodando em segundo plano,
escutando o `/cmd_vel` do ROS2 e repassando para o Gazebo no formato que
ele entende.

**O que é um nó?** Um programa com uma função específica. Como funcionários
numa empresa: cada um faz uma coisa, e o bridge é o funcionário tradutor.

**O que muda no código?** Só mais um `Node()` no `gazebo.launch.py`, igual
aos que já estão lá.

**Resultado:** controlar o Camaro com `ros2 topic pub /cmd_vel` e, depois,
com o teleoperador e o Nav2 ✅
