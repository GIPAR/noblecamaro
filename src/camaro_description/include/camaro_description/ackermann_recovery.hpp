#pragma once

#include <rclcpp/rclcpp.hpp>
#include <rclcpp_lifecycle/lifecycle_node.hpp>
#include <geometry_msgs/msg/pose2_d.hpp>
#include <geometry_msgs/msg/twist_stamped.hpp>
#include <nav2_behaviors/timed_behavior.hpp>
#include <nav2_msgs/action/back_up.hpp>
#include <cmath>
#include <string>
#include <vector>
#include <algorithm>

namespace camaro_nav
{

/**
 * AckermannRecovery
 *
 * Plugin de recovery behavior pro Nav2 que substitui o BackUp padrão
 * (registrado no behavior_server com a chave "backup", então o nó
 * <BackUp> da BT chama este plugin).
 *
 * Em vez de olhar o LiDAR cru (que fica na FRENTE do carro, a 6 cm do chão,
 * e quase não enxerga atrás por causa das rodas), ele usa o costmap local
 * — que já junta LiDAR + câmera de profundidade e "lembra" o que ficou para
 * trás — junto com o footprint real do robô:
 *
 *  1. Simula, no costmap local, três candidatas com a cinemática Ackermann:
 *       - ré reta
 *       - ré esterçando à esquerda  + avanço esterçando à direita (3 pontos)
 *       - ré esterçando à direita   + avanço esterçando à esquerda (3 pontos)
 *  2. Escolhe a que anda mais e termina mais longe de obstáculos
 *     (ré reta é preferida se couber a distância pedida pela BT).
 *  3. Executa em malha fechada pela odometria (TF odom -> base_link),
 *     checando colisão à frente do movimento a cada ciclo.
 *
 * Parâmetros (behavior_server/ros__parameters/<nome_do_plugin>.*):
 *   wheelbase            = 0.71   (m)
 *   max_steering_angle   = 0.6    (rad, limite físico)
 *   steering_usage       = 0.9    (fração do esterço máx usada na manobra)
 *   backup_speed         = 0.12   (m/s — usado se a BT não mandar speed)
 *   max_speed            = 0.20   (m/s — teto de segurança)
 *   min_useful_dist      = 0.15   (m — abaixo disso a manobra não vale)
 *   simulate_ahead_time  = 1.5    (s — horizonte da checagem em execução)
 *   max_maneuver_time    = 30.0   (s — timeout total)
 */
class AckermannRecovery : public nav2_behaviors::TimedBehavior<nav2_msgs::action::BackUp>
{
public:
  using BackUpAction = nav2_msgs::action::BackUp;
  using BackUpGoal   = BackUpAction::Goal;
  using BackUpResult = BackUpAction::Result;

  AckermannRecovery();
  ~AckermannRecovery() override = default;

  // Interface TimedBehavior
  nav2_behaviors::ResultStatus onRun(const std::shared_ptr<const BackUpGoal> goal) override;
  nav2_behaviors::ResultStatus onCycleUpdate() override;
  void onConfigure() override;

  // Usa o costmap local (via collision checker) para validar as manobras
  nav2_core::CostmapInfoType getResourceInfo() override
  {
    return nav2_core::CostmapInfoType::LOCAL;
  }

private:
  // Um trecho da manobra: sentido (+1 frente / -1 ré), curvatura
  // (1/R, positiva = curva à esquerda) e distância a percorrer (m)
  struct Segment {
    int direction;
    double curvature;
    double distance;
  };

  bool getPose2D(geometry_msgs::msg::Pose2D & pose);

  // Integra a cinemática Ackermann por `distance` metros (sinal pelo sentido)
  static geometry_msgs::msg::Pose2D propagate(
    const geometry_msgs::msg::Pose2D & start, int direction,
    double curvature, double distance);

  // Maior distância livre (até max_dist) andando com (direction, curvature)
  double freeDistance(
    const geometry_msgs::msg::Pose2D & start, int direction,
    double curvature, double max_dist);

  // Custo do costmap na pose (0..254); 255 se fora do mapa/erro
  double poseCost(const geometry_msgs::msg::Pose2D & pose);

  void publishCmd(int direction, double curvature);

  // Plano e estado da manobra
  std::vector<Segment> plan_;
  size_t segment_idx_{0};
  double segment_traveled_{0.0};
  double total_traveled_{0.0};
  double speed_{0.12};
  geometry_msgs::msg::Pose2D last_pose_;
  rclcpp::Time maneuver_start_time_;

  // Parâmetros
  double wheelbase_{0.71};
  double max_steering_angle_{0.6};
  double steering_usage_{0.9};
  double backup_speed_{0.12};
  double max_speed_{0.20};
  double min_useful_dist_{0.15};
  double simulate_ahead_time_{1.5};
  double max_maneuver_time_{30.0};
  double max_curvature_{0.0};
};

}  // namespace camaro_nav
