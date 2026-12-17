#pragma once

#include <rclcpp/rclcpp.hpp>
#include <sensor_msgs/msg/joint_state.hpp>
#include <geometry_msgs/msg/polygon.hpp>
#include <geometry_msgs/msg/point32.hpp>
#include <vector>
#include <string>
#include <cmath>
#include <algorithm>

namespace camaro_nav
{

/**
 * DynamicFootprintNode
 *
 * Subscreve /joint_states, lê o ângulo médio dos steering joints
 * (front_left_wheel_steering_joint e front_right_wheel_steering_joint),
 * recalcula o polígono real que o chassi vai varrer no próximo instante
 * e publica geometry_msgs/msg/Polygon nos tópicos 'footprint' dos costmaps
 * (namespace local_costmap e global_costmap), que é o formato que o
 * nav2_costmap_2d assina para footprint dinâmico (um único polígono).
 *
 * Parâmetros ROS2 (todos com defaults):
 *   wheelbase              (double) = 0.71   — distância entre eixos (m)
 *   half_width             (double) = 0.33   — metade da largura do chassi (m)
 *   half_length_front      (double) = 0.60   — distância do base_link à frente (m)
 *   half_length_rear       (double) = 0.60   — distância do base_link à traseira (m)
 *   rear_axle_offset       (double) = 0.335  — base_link fica esta distância à frente do eixo traseiro (m)
 *   safety_margin          (double) = 0.05   — margem extra em todos os lados (m)
 *   max_steering_angle     (double) = 0.6    — limite do joint de steering (rad)
 *   publish_rate_hz        (double) = 10.0   — frequência de publicação (Hz)
 *   local_footprint_topic  (string) = "/local_costmap/footprint"
 *   global_footprint_topic (string) = "/global_costmap/footprint"  (vazio = não publica)
 */
class DynamicFootprintNode : public rclcpp::Node
{
public:
  explicit DynamicFootprintNode(const rclcpp::NodeOptions & options = rclcpp::NodeOptions());

private:
  // Callbacks
  void jointStateCallback(const sensor_msgs::msg::JointState::SharedPtr msg);
  void timerCallback();

  // Cálculo do polígono
  geometry_msgs::msg::Polygon computeFootprint(double steering_angle);

  // Excedente lateral das quinas externas (frente e traseira) em curva
  struct CornerSwing {
    double front;
    double rear;
  };
  CornerSwing computeCornerSwing(double abs_steering);

  // Subscriptions / Publishers
  rclcpp::Subscription<sensor_msgs::msg::JointState>::SharedPtr joint_state_sub_;
  rclcpp::Publisher<geometry_msgs::msg::Polygon>::SharedPtr local_footprint_pub_;
  rclcpp::Publisher<geometry_msgs::msg::Polygon>::SharedPtr global_footprint_pub_;
  rclcpp::TimerBase::SharedPtr timer_;

  // Estado atual do steering
  double current_steering_angle_{0.0};
  double last_published_angle_{0.0};
  bool has_published_{false};

  static constexpr double kStraightThreshold = 0.01;   // rad
  static constexpr double kRepublishThreshold = 0.03;  // rad

  // Parâmetros do Camaro (lidos do param server)
  double wheelbase_;
  double half_width_;
  double half_length_front_;
  double half_length_rear_;
  double rear_axle_offset_;
  double safety_margin_;
  double max_steering_angle_;
  double publish_rate_hz_;
  std::string local_footprint_topic_;
  std::string global_footprint_topic_;

  // Nomes dos joints de steering no URDF
  const std::string kSteeringJointLeft  = "front_left_wheel_steering_joint";
  const std::string kSteeringJointRight = "front_right_wheel_steering_joint";
};

}  // namespace camaro_nav