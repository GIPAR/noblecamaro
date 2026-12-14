"""
Coordenadas das salas no mapa (frame 'map'), extraídas diretamente do
mundo `corridor_rooms.sdf` -- não são chute.

  - BASE   : pose do modelo 'home_base' (disco verde de spawn)
  - DOORS  : centro do vão de cada porta (entre os pares doorwall_a/b de
             cada sala), com yaw = direção de quem está atravessando a
             porta indo pra dentro da sala
  - ROOMS  : pose dos modelos 'checkpoint_a/b/c/d' (discos azuis, ponto
             de entrega em frente à pessoa de cada sala), mesmo yaw da
             porta correspondente (pra manter o robô alinhado reto desde
             a porta até o checkpoint)

ATENÇÃO -- o único valor que NÃO veio direto do SDF é o yaw da BASE: o
mundo não define orientação de spawn (isso é definido no
`gazebo.launch.py`/spawner). Deixei 0.0 (olhando pro corredor, +x) como
suposição -- ajuste se o spawn real for diferente.
"""
import math

# distância (m) do ponto de aproximação até a PORTA (não até o checkpoint)
# -- fica dentro do corredor (que tem ~4m de largura, y de -2 a 2), então
# o robô já entra alinhado antes de cruzar o vão da porta.
APPROACH_DISTANCE = 0.8

# (x, y, yaw)
BASE = (-3.4, 0.0, 0.0)  # home_base -- yaw é suposição, ver nota acima

DOORS = {
    "A": (11.0, 2.0, 1.5708),
    "B": (11.0, -2.0, -1.5708),
    "C": (18.0, 2.0, 1.5708),
    "D": (18.0, -2.0, -1.5708),
}

ROOMS = {
    "A": (11.0, 5.6, 1.5708),    # checkpoint_a
    "B": (11.0, -5.6, -1.5708),  # checkpoint_b
    "C": (18.0, 5.6, 1.5708),    # checkpoint_c
    "D": (18.0, -5.6, -1.5708),  # checkpoint_d
}


def approach_point(pose, distance=APPROACH_DISTANCE):
    """Calcula um ponto 'distance' metros ANTES da pose dada (na mesma
    reta do yaw), pra o robô chegar alinhado. Usado com a pose da PORTA,
    não do checkpoint, pra alinhar antes de cruzar o vão."""
    x, y, yaw = pose
    ax = x - distance * math.cos(yaw)
    ay = y - distance * math.sin(yaw)
    return (ax, ay, yaw)

# ─── Distâncias pelo mapa (substitui a tabela nominal) ─────────────────────
# Visita a uma sala = eixo do corredor -> ponto de aproximação -> porta ->
# checkpoint, e volta pelo mesmo caminho. Polilinha: limite inferior do
# caminho real do Ackermann (ignora o raio mínimo de curva).
import itertools


def _leg(key):
    ax, ay, _ = approach_point(DOORS[key])
    return [(ax, 0.0), (ax, ay), DOORS[key][:2], ROOMS[key][:2]]


def tour_length(keys):
    """Comprimento (m) de base -> salas na ordem dada -> base."""
    pts = [BASE[:2]]
    for k in keys:
        leg = _leg(k)
        pts += leg + list(reversed(leg))[1:]
    pts.append(BASE[:2])
    return sum(math.hypot(a[0] - b[0], a[1] - b[1]) for a, b in zip(pts, pts[1:]))


def one_way_distance(key):
    return tour_length([key]) / 2


def best_order(keys):
    """Ordem de visita de menor comprimento (enumeração; no máximo 4! = 24)."""
    keys = list(dict.fromkeys(keys))
    return list(min(itertools.permutations(sorted(keys)), key=lambda p: (round(tour_length(p), 3), p))) if keys else []
