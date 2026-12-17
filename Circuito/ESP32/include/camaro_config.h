/**
 * @file camaro_config.h
 * @brief Configuração do firmware ESP32 do Smart Camaro — FASE 1: teleoperado
 *
 * Fase 1 (este código): só as 2 pontes H HW-039 (BTS7960), sem sensores.
 *   - Tração: velocidade proporcional ao comando (malha aberta).
 *   - Direção: enquanto o joystick aponta para um lado, o pistão anda para
 *     esse lado; joystick no centro, o pistão para onde está.
 * Fase 2 (depois): encoder + Hall para a direção seguir o ângulo certo.
 *
 * Ligação (ESP32 -> HW-039):
 *   Tração : RPWM=D25  LPWM=D26
 *   Direção: RPWM=D32  LPWM=D33
 *   VIN (5V da USB) -> VCC, R_EN, L_EN das duas pontes
 *   GND             -> GND das duas pontes
 *   R_IS / L_IS     -> soltos
 */

#ifndef CAMARO_CONFIG_H
#define CAMARO_CONFIG_H

//=============================================================================
// GEOMETRIA [m/rad] — igual ao camaro_teleop.py e ao URDF
//=============================================================================
#define WHEELBASE  0.71
#define MAX_STEER  0.6

//=============================================================================
// TRAÇÃO (motor traseiro) — ponte H 1
//=============================================================================
#define TRACTION_RPWM 25
#define TRACTION_LPWM 26

#define INVERT_TRACTION false  // true se "frente" no controle andar de ré

// Velocidade do teleop que vira força máxima (modo "Rápido" manda 2.0 m/s)
#define MAX_LINEAR_VEL 2.0
// Teto de força do motor em %. Comece baixo e aumente depois do 1º teste.
#define TRACTION_PWM_LIMIT 40.0

//=============================================================================
// DIREÇÃO (pistão) — ponte H 2
//=============================================================================
#define STEER_RPWM 32
#define STEER_LPWM 33

#define INVERT_STEERING false  // true se "esquerda" no controle virar para a direita

#define STEER_PWM       70.0   // força do pistão em % enquanto vira
#define STEER_DEADBAND  0.10   // ignora curvas menores que 10% do máximo

//=============================================================================
// MICRO-ROS
//=============================================================================
#define ROS_DOMAIN_ID   0      // igual ao ROS_DOMAIN_ID do notebook (padrão 0)
#define CMD_VEL_TOPIC   "/cmd_vel"
#define CONTROL_PERIOD_MS 20   // 50 Hz
#define CMD_TIMEOUT_MS  500    // sem comando por 0,5 s => para tudo

#endif
