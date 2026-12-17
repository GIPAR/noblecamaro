// Smart Camaro — ESP32 — FASE 1: teleoperado pelo /cmd_vel (micro-ROS, ROS2 Jazzy)
// Baseado no firmware da Nara. Sem sensores: só as duas pontes H.

#include <Arduino.h>
#include <micro_ros_platformio.h>
#include <rcl/rcl.h>
#include <rclc/rclc.h>
#include <rclc/executor.h>
#include <geometry_msgs/msg/twist.h>
#include <driver/mcpwm.h>
#include "camaro_config.h"

rclc_support_t support;
rcl_allocator_t allocator;
rcl_node_t node;
rclc_executor_t executor;
rcl_subscription_t cmd_vel_sub;
geometry_msgs__msg__Twist cmd_vel_msg;
rcl_timer_t control_timer;

volatile float target_linear = 0.0f;   // m/s
volatile float target_angular = 0.0f;  // rad/s
volatile unsigned long last_cmd_ms = 0;

// Manda um valor de -100..100 % para uma ponte H (unidade MCPWM).
// Positivo = RPWM pulsando, negativo = LPWM pulsando, zero = freio elétrico.
void set_bridge(mcpwm_unit_t unit, float pwm) {
  pwm = constrain(pwm, -100.0f, 100.0f);
  if (pwm > 0) {
    mcpwm_set_signal_low(unit, MCPWM_TIMER_0, MCPWM_GEN_B);
    mcpwm_set_duty(unit, MCPWM_TIMER_0, MCPWM_GEN_A, pwm);
    mcpwm_set_duty_type(unit, MCPWM_TIMER_0, MCPWM_GEN_A, MCPWM_DUTY_MODE_0);
  } else if (pwm < 0) {
    mcpwm_set_signal_low(unit, MCPWM_TIMER_0, MCPWM_GEN_A);
    mcpwm_set_duty(unit, MCPWM_TIMER_0, MCPWM_GEN_B, -pwm);
    mcpwm_set_duty_type(unit, MCPWM_TIMER_0, MCPWM_GEN_B, MCPWM_DUTY_MODE_0);
  } else {
    mcpwm_set_signal_low(unit, MCPWM_TIMER_0, MCPWM_GEN_A);
    mcpwm_set_signal_low(unit, MCPWM_TIMER_0, MCPWM_GEN_B);
  }
}

void stop_all() {
  set_bridge(MCPWM_UNIT_0, 0);
  set_bridge(MCPWM_UNIT_1, 0);
}

void cmd_vel_callback(const void *msgin) {
  const geometry_msgs__msg__Twist *msg = (const geometry_msgs__msg__Twist *)msgin;
  target_linear = msg->linear.x;
  target_angular = msg->angular.z;
  last_cmd_ms = millis();
}

void control_callback(rcl_timer_t *timer, int64_t) {
  if (timer == NULL) return;

  // Segurança: se o teleop parar de mandar comando, para tudo.
  if (millis() - last_cmd_ms > CMD_TIMEOUT_MS) {
    stop_all();
    return;
  }

  float v = target_linear;
  float w = target_angular;

  // Tração: velocidade vira % de força, com teto TRACTION_PWM_LIMIT.
  float traction = (v / MAX_LINEAR_VEL) * TRACTION_PWM_LIMIT;
  traction = constrain(traction, -TRACTION_PWM_LIMIT, TRACTION_PWM_LIMIT);
  if (INVERT_TRACTION) traction = -traction;
  set_bridge(MCPWM_UNIT_0, traction);

  // Direção: converte giro (rad/s) no ângulo das rodas, como um carro.
  // Sem Hall ainda, então só usamos o lado: pistão anda enquanto pedir curva.
  float steer = 0.0f;
  if (fabsf(v) > 0.01f) steer = atanf(w * WHEELBASE / fabsf(v));
  float steer_norm = steer / MAX_STEER;  // -1..1
  float steer_pwm = 0.0f;
  if (steer_norm > STEER_DEADBAND) steer_pwm = STEER_PWM;
  else if (steer_norm < -STEER_DEADBAND) steer_pwm = -STEER_PWM;
  if (INVERT_STEERING) steer_pwm = -steer_pwm;
  set_bridge(MCPWM_UNIT_1, steer_pwm);
}

void setup() {
  // Pontes H: PWM de 20 kHz pelo módulo MCPWM (mesmo jeito da Nara)
  mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM0A, TRACTION_RPWM);
  mcpwm_gpio_init(MCPWM_UNIT_0, MCPWM0B, TRACTION_LPWM);
  mcpwm_gpio_init(MCPWM_UNIT_1, MCPWM0A, STEER_RPWM);
  mcpwm_gpio_init(MCPWM_UNIT_1, MCPWM0B, STEER_LPWM);

  mcpwm_config_t pwm_config = {};
  pwm_config.frequency = 20000;
  pwm_config.cmpr_a = 0;
  pwm_config.cmpr_b = 0;
  pwm_config.counter_mode = MCPWM_UP_COUNTER;
  pwm_config.duty_mode = MCPWM_DUTY_MODE_0;
  mcpwm_init(MCPWM_UNIT_0, MCPWM_TIMER_0, &pwm_config);
  mcpwm_init(MCPWM_UNIT_1, MCPWM_TIMER_0, &pwm_config);
  stop_all();

  // micro-ROS pela USB
  Serial.begin(921600);
  set_microros_serial_transports(Serial);
  delay(500);

  allocator = rcl_get_default_allocator();
  rcl_init_options_t init_options = rcl_get_zero_initialized_init_options();
  rcl_init_options_init(&init_options, allocator);
  rcl_init_options_set_domain_id(&init_options, ROS_DOMAIN_ID);

  // Espera o micro-ROS agent aparecer no computador
  while (rmw_uros_ping_agent(200, 1) != RMW_RET_OK) {
    delay(300);
  }

  rclc_support_init_with_options(&support, 0, NULL, &init_options, &allocator);
  rclc_node_init_default(&node, "camaro_esp32", "", &support);

  rmw_qos_profile_t qos = rmw_qos_profile_sensor_data;
  qos.depth = 1;
  rclc_subscription_init(&cmd_vel_sub, &node,
                         ROSIDL_GET_MSG_TYPE_SUPPORT(geometry_msgs, msg, Twist),
                         CMD_VEL_TOPIC, &qos);

  rclc_timer_init_default2(&control_timer, &support, RCL_MS_TO_NS(CONTROL_PERIOD_MS),
                           control_callback, true);

  rclc_executor_init(&executor, &support.context, 2, &allocator);
  rclc_executor_add_subscription(&executor, &cmd_vel_sub, &cmd_vel_msg,
                                 &cmd_vel_callback, ON_NEW_DATA);
  rclc_executor_add_timer(&executor, &control_timer);

  last_cmd_ms = 0;  // começa parado até chegar o primeiro comando
}

void loop() {
  rclc_executor_spin_some(&executor, RCL_MS_TO_NS(10));
}
